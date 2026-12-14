/**
 * @file measurement.cpp
 * @brief measurement_manager::Measurement implementation.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "measurement.hpp"

#include "calibration.hpp"

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <expected>
#include <span>
#include <system_error>

LOG_MODULE_REGISTER( measurement_manager, CONFIG_APP_MEASUREMENT_MANAGER_LOG_LEVEL );

namespace measurement_manager
{

namespace
{

std::uint32_t period_us( hal::SampleRate rate )
{
    return 1'000'000U / hal::samples_per_second( rate );
}

/** @brief A failure that only means nobody is listening: the client is gone or not subscribed. */
bool no_listener( std::errc error )
{
    return error == std::errc::not_connected;
}

} // namespace

void Measurement::start()
{
    publish_calibration( channels::CalibrationStatus::ok );
}

fw::Result<> Measurement::handle( const Event &event )
{
    switch( event.type ) {
    case Event::Type::command:
        return on_command( event.command );
    case Event::Type::ble:
        return on_ble( event.ble );
    case Event::Type::config_command:
        return on_config_command( event.config_command );
    case Event::Type::tare_request:
        return start_tare();
    case Event::Type::device_mode:
        return on_device_mode( event.device_mode );
    }

    return std::unexpected( std::errc::invalid_argument );
}

fw::Result<> Measurement::on_command( const progressor::Command &command )
{
    using progressor::Opcode;

    switch( command.opcode ) {
    case Opcode::tare:
        return start_tare();
    case Opcode::start_measurement:
        return start_measurement();
    case Opcode::stop_measurement:
        return stop_measurement( true );
    case Opcode::get_app_version:
        return reply( progressor::encode_app_version( app_version ) );
    case Opcode::shutdown:
    {
        // As Crimpdeq: end the session and keep advertising. Power-off is the switch.
        LOG_INF( "shutdown requested, disconnecting" );
        auto stopped = stop_measurement( false );
        auto disconnected = client_.disconnect();
        return stopped ? disconnected : stopped;
    }
    case Opcode::sample_battery:
    {
        // The power manager's latest reading: measuring here would compete with it for the PMIC.
        auto battery = channels::battery.read( channels::lock_timeout );
        if( !battery ) {
            return std::unexpected( battery.error() );
        }

        return reply( progressor::encode_battery_voltage( battery->status.millivolts ) );
    }
    case Opcode::get_progressor_id:
        return reply( progressor::encode_progressor_id( id_ ) );
    case Opcode::add_calibration_point:
        if( auto ret = add_calibration_point( command.kg ); !ret ) {
            return ret;
        }

        return send_calibration();
    case Opcode::get_calibration:
        return send_calibration();
    case Opcode::default_calibration:
        if( auto ret = reset_calibration(); !ret ) {
            return ret;
        }

        return send_calibration();
    case Opcode::remove_calibration_point:
        return remove_calibration_point( command.index );
    case Opcode::set_sample_rate:
        return set_sample_rate( command.samples_per_second );
    case Opcode::get_sample_rate:
        return reply( progressor::encode_sample_rate( hal::samples_per_second( load_cell_.sample_rate() ) ) );
    case Opcode::get_battery_status:
    {
        auto battery = channels::battery.read( channels::lock_timeout );
        if( !battery ) {
            return std::unexpected( battery.error() );
        }

        return reply( progressor::encode_battery_status( battery->percent, battery->status.charging() ) );
    }
    }

    return std::unexpected( std::errc::not_supported );
}

fw::Result<> Measurement::on_ble( const channels::BleState &state )
{
    if( !state.connected && measuring() ) {
        LOG_INF( "client disconnected, measurement stopped" );
        return stop_measurement( false );
    }

    return {};
}

fw::Result<> Measurement::on_device_mode( const channels::DeviceMode &mode )
{
    bool const live = mode.mode == device_model::Mode::normal;
    if( live ) {
        stalled_ = false;
    }

    pacer_.on_live( live );
    return follow_mode();
}

fw::Result<> Measurement::on_config_command( const channels::ConfigCommand &command )
{
    using Type = channels::ConfigCommand::Type;

    switch( command.type ) {
    case Type::add_calibration_point:
        return add_calibration_point( command.calibration_kg );
    case Type::reset_calibration:
        return reset_calibration();
    case Type::set_sample_rate:
    {
        auto rate = hal::to_sample_rate( command.samples_per_second );
        if( !rate ) {
            return std::unexpected( rate.error() );
        }

        return load_cell_.set_sample_rate( *rate );
    }
    }

    return std::unexpected( std::errc::invalid_argument );
}

fw::Result<> Measurement::add_calibration_point( float kg )
{
    cancel_tare();

    // Tell the client it takes a while, and send the pending samples: the
    // measurement pauses while the point is averaged.
    publish_calibration( channels::CalibrationStatus::measuring );
    send_batch();

    auto points = load_cell_.add_calibration_point( kg );
    if( points ) {
        auto const factor_ug = std::lround( load_cell_.calibration_factor() * 1e6F );
        LOG_INF( "calibration point %u at %ld g; factor %ld.%03ld mg/code", static_cast<unsigned>( *points ), std::lround( kg * 1000.0F ),
                 factor_ug / 1000, factor_ug % 1000 );
        publish_calibration( channels::CalibrationStatus::ok );
        return {};
    }

    LOG_WRN( "calibration point not added: %d", fw::err::to_zephyr( points.error() ) );

    channels::CalibrationStatus status = channels::CalibrationStatus::failed;
    switch( points.error() ) {
    case std::errc::no_buffer_space:
        status = channels::CalibrationStatus::full;
        break;
    case std::errc::result_out_of_range: // an implausible factor
    case std::errc::invalid_argument:    // no line through the points
        status = channels::CalibrationStatus::fit_rejected;
        break;
    default:
        break;
    }

    publish_calibration( status );
    return std::unexpected( points.error() );
}

fw::Result<> Measurement::reset_calibration()
{
    auto ret = load_cell_.reset_calibration();
    if( ret ) {
        LOG_INF( "calibration reset to the default factor" );
    }

    publish_calibration( ret ? channels::CalibrationStatus::ok : channels::CalibrationStatus::failed );
    return ret;
}

fw::Result<> Measurement::remove_calibration_point( std::uint8_t index )
{
    auto remaining = load_cell_.remove_calibration_point( index );
    if( remaining ) {
        auto const factor_ug = std::lround( load_cell_.calibration_factor() * 1e6F );
        LOG_INF( "calibration point %u removed, %u left; factor %ld.%03ld mg/code", static_cast<unsigned>( index ) + 1U,
                 static_cast<unsigned>( *remaining ), factor_ug / 1000, factor_ug % 1000 );
        publish_calibration( channels::CalibrationStatus::ok );
        if( auto sent = send_calibration(); !sent ) {
            return sent;
        }
    } else {
        LOG_WRN( "calibration point %u not removed: %d", static_cast<unsigned>( index ) + 1U, fw::err::to_zephyr( remaining.error() ) );
    }

    auto answered = reply( progressor::encode_calibration_point_removed( remaining.has_value() ) );
    if( !remaining ) {
        return std::unexpected( remaining.error() );
    }

    return answered;
}

fw::Result<> Measurement::send_calibration()
{
    if( auto ret = reply( progressor::encode_calibration_factor( load_cell_.calibration_factor() ) ); !ret ) {
        return ret;
    }

    for( const calibration::Point &point : load_cell_.calibration_points() ) {
        if( auto ret = reply( progressor::encode_calibration_point( static_cast<float>( point.raw ), point.kg ) ); !ret ) {
            return ret;
        }
    }

    return {};
}

fw::Result<> Measurement::set_sample_rate( std::uint16_t samples_per_second )
{
    fw::Result<> result{};
    if( auto rate = hal::to_sample_rate( samples_per_second ); !rate ) {
        LOG_WRN( "unsupported sample rate %u SPS", static_cast<unsigned>( samples_per_second ) );
        result = std::unexpected( rate.error() );
    } else {
        result = load_cell_.set_sample_rate( *rate );
    }

    auto answered = reply( progressor::encode_sample_rate( hal::samples_per_second( load_cell_.sample_rate() ) ) );
    return result ? answered : result;
}

void Measurement::publish_calibration( channels::CalibrationStatus status ) const
{
    channels::CalibrationState const state{ .status = status,
                                            .points = static_cast<std::uint8_t>( load_cell_.calibration_points().size() ),
                                            .factor_g_per_code = load_cell_.calibration_factor() };
    if( auto ret = channels::calibration_state.publish( state, channels::lock_timeout ); !ret ) {
        LOG_ERR( "calibration state publish failed: %d", fw::err::to_zephyr( ret.error() ) );
    }
}

fw::Result<> Measurement::start_measurement()
{
    if( measuring() ) {
        // A new measurement on a new timeline, as Crimpdeq: the old one's pending samples are dropped.
        batch_size_ = 0;
        origin_us_.reset();
        stats_ = {};
        return {};
    }

    hal::SampleRate const rate = load_cell_.sample_rate();
    if( rate_ != rate ) {
        if( auto ret = start_load_cell( rate ); !ret ) {
            return ret;
        }
    }

    stalled_ = false;
    measuring_ = true;
    mode_ = sampling::Mode::full;
    origin_us_.reset();
    last_pull_us_.reset();
    batch_size_ = 0;
    stats_ = {};
    publish_state();
    LOG_INF( "measuring at %u SPS, %u samples per notification", hal::samples_per_second( rate ), static_cast<unsigned>( batch_capacity() ) );

    if( auto ret = client_.set_streaming( true ); !ret && !no_listener( ret.error() ) ) {
        LOG_WRN( "streaming connection parameters not requested: %d", fw::err::to_zephyr( ret.error() ) );
    }

    return {};
}

fw::Result<> Measurement::stop_measurement( bool send_pending )
{
    if( !measuring() ) {
        return {};
    }

    if( send_pending ) {
        send_batch();
    }

    batch_size_ = 0;
    measuring_ = false;
    publish_state();

    auto stopped = follow_mode();
    log_stats();
    if( auto ret = client_.set_streaming( false ); !ret && !no_listener( ret.error() ) ) {
        LOG_WRN( "idle connection parameters not requested: %d", fw::err::to_zephyr( ret.error() ) );
    }

    return stopped;
}

fw::Result<> Measurement::start_load_cell( hal::SampleRate rate )
{
    if( auto ret = load_cell_.start( rate ); !ret ) {
        LOG_ERR( "load cell start failed: %d", fw::err::to_zephyr( ret.error() ) );
        return ret;
    }

    rate_ = rate;
    read_failures_ = 0;
    return {};
}

fw::Result<> Measurement::follow_mode()
{
    mode_ = stalled_ ? sampling::Mode::off : pacer_.mode( measuring_ || tare_.searching(), tracker_.peak() > 0.0F, latest_ );
    if( mode_ == sampling::Mode::full ) {
        return rate_ ? fw::Result<>{} : start_load_cell( load_cell_.sample_rate() );
    }

    if( !rate_ ) {
        return {};
    }

    rate_.reset();
    return load_cell_.stop();
}

fw::Result<> Measurement::sample()
{
    if( mode_ == sampling::Mode::off ) {
        return std::unexpected( std::errc::operation_not_permitted );
    }

    bool const idle = mode_ == sampling::Mode::idle;
    auto sample = idle ? read_once() : read_next();
    if( !sample ) {
        on_read_failure( sample.error() );
        return std::unexpected( sample.error() );
    }

    read_failures_ = 0;
    latest_ = std::chrono::microseconds{ sample->timestamp_us };
    if( measuring_ ) {
        stream( *sample, *rate_ );
    }

    track( *sample, idle );
    pacer_.on_reading( sample->kg, latest_ );
    if( auto const result = tare_.on_sample( sample->kg, sample->raw, latest_ ) ) {
        finish_tare( *result );
    } else if( auto followed = follow_mode(); !followed ) {
        LOG_ERR( "load cell not switched: %d", fw::err::to_zephyr( followed.error() ) );
    }

    return {};
}

fw::Result<load_cell_svc::ForceSample> Measurement::read_next()
{
    hal::SampleRate const rate = rate_.value_or( load_cell_.sample_rate() );
    if( !rate_ ) {
        if( auto started = start_load_cell( rate ); !started ) {
            return std::unexpected( started.error() );
        }
    }

    return load_cell_.read( hal::read_timeout( rate ) );
}

fw::Result<load_cell_svc::ForceSample> Measurement::read_once()
{
    hal::SampleRate const rate = load_cell_.sample_rate();
    if( auto started = load_cell_.start( rate ); !started ) {
        return std::unexpected( started.error() );
    }

    auto sample = load_cell_.read( hal::read_timeout( rate ) );
    if( auto stopped = load_cell_.stop(); !stopped ) {
        LOG_ERR( "load cell stop failed: %d", fw::err::to_zephyr( stopped.error() ) );
    }

    return sample;
}

void Measurement::on_read_failure( std::errc error )
{
    LOG_ERR( "load cell read failed: %d", fw::err::to_zephyr( error ) );
    if( ++read_failures_ < max_read_failures ) {
        return;
    }

    LOG_ERR( "load cell not responding, sampling stopped" );
    stalled_ = true;
    cancel_tare();
    auto stopped = stop_measurement( true );
    if( stopped ) {
        stopped = follow_mode();
    }

    if( !stopped ) {
        LOG_ERR( "load cell stop failed: %d", fw::err::to_zephyr( stopped.error() ) );
    }
}

void Measurement::stream( const load_cell_svc::ForceSample &sample, hal::SampleRate rate )
{
    stats_.add( sample );
    if( !origin_us_ ) {
        origin_us_ = sample.timestamp_us - period_us( rate );
    }

    if( batch_size_ == 0 ) {
        // Sized per batch: the client may exchange a larger MTU after the measurement started.
        batch_capacity_ = batch_capacity();
    }

    // The protocol's timestamps are 32-bit: they wrap after 71 minutes, as on a Progressor.
    batch_[batch_size_++] = { .kg = sample.kg, .timestamp_us = static_cast<std::uint32_t>( sample.timestamp_us - *origin_us_ ) };
    if( batch_size_ >= batch_capacity_ ) {
        send_batch();
    }
}

fw::Result<> Measurement::start_tare()
{
    if( tare_.searching() ) {
        return {};
    }

    stalled_ = false;
    tare_.start();
    publish_tare( channels::TareStatus::running );
    auto started = follow_mode();
    if( !started ) {
        cancel_tare();
    }

    return started;
}

void Measurement::finish_tare( const tare::Result &result )
{
    if( result.steady ) {
        load_cell_.set_zero( result.zero );
        tracker_.on_tare();
        pacer_.on_tare( latest_ );
    } else {
        LOG_INF( "not tared" );
    }

    publish_tare( result.steady ? channels::TareStatus::tared : channels::TareStatus::failed );
    if( result.steady ) {
        publish_force( 0.0F );
    }

    if( auto stopped = follow_mode(); !stopped ) {
        LOG_ERR( "load cell stop failed: %d", fw::err::to_zephyr( stopped.error() ) );
    }
}

void Measurement::cancel_tare()
{
    if( !tare_.searching() ) {
        return;
    }

    tare_.cancel();
    finish_tare( { .steady = false, .zero = 0 } );
}

void Measurement::publish_tare( channels::TareStatus status ) const
{
    if( auto ret = channels::tare_state.publish( { .status = status }, channels::lock_timeout ); !ret ) {
        LOG_ERR( "tare state publish failed: %d", fw::err::to_zephyr( ret.error() ) );
    }
}

void Measurement::send_batch()
{
    if( batch_size_ == 0 ) {
        return;
    }

    // Cannot fail: the batch holds 1 to max_samples_per_packet samples.
    auto packet = progressor::encode_weight_measurements( std::span{ batch_ }.first( batch_size_ ) );
    batch_size_ = 0;
    auto sent = packet ? client_.send_progressor( packet->bytes() ) : std::unexpected( packet.error() );
    if( sent || no_listener( sent.error() ) ) {
        return;
    }

    if( sent.error() == std::errc::no_buffer_space ) {
        // Keep the newest samples flowing rather than stall sampling.
        if( dropped_batches_++ % 100 == 0 ) {
            LOG_WRN( "link too slow, %u batches dropped", static_cast<unsigned>( dropped_batches_ ) );
        }

        return;
    }

    LOG_ERR( "samples not sent: %d", fw::err::to_zephyr( sent.error() ) );
}

void Measurement::track( const load_cell_svc::ForceSample &sample, bool idle )
{
    static_cast<void>( tracker_.on_sample( sample.kg, std::chrono::microseconds{ sample.timestamp_us } ) );
    report_pull( sample );
    report_force( sample, idle );
}

void Measurement::report_pull( const load_cell_svc::ForceSample &sample )
{
    constexpr auto interval_us = std::chrono::duration_cast<std::chrono::microseconds>( pull_report_interval ).count();
    if( !tracker_.pulling() || ( last_pull_us_ && sample.timestamp_us - *last_pull_us_ < static_cast<std::uint64_t>( interval_us ) ) ) {
        return;
    }

    last_pull_us_ = sample.timestamp_us;
    if( auto ret = channels::pull.publish( { .kg = sample.kg }, channels::lock_timeout ); !ret ) {
        LOG_ERR( "pull publish failed: %d", fw::err::to_zephyr( ret.error() ) );
    }
}

void Measurement::report_force( const load_cell_svc::ForceSample &sample, bool idle )
{
    if( idle ) {
        publish_force( sample.kg );
        return;
    }

    constexpr auto interval_us = std::chrono::duration_cast<std::chrono::microseconds>( display_interval ).count();
    display_sum_kg_ += sample.kg;
    ++display_count_;
    if( !display_since_us_ ) {
        display_since_us_ = sample.timestamp_us;
    }

    if( sample.timestamp_us - *display_since_us_ >= static_cast<std::uint64_t>( interval_us ) ) {
        publish_force( display_sum_kg_ / static_cast<float>( display_count_ ) );
    }
}

void Measurement::publish_force( float kg )
{
    display_sum_kg_ = 0.0F;
    display_count_ = 0;
    display_since_us_.reset();
    if( auto ret = channels::force.publish( { .kg = kg, .peak_kg = tracker_.peak() }, channels::lock_timeout ); !ret ) {
        LOG_ERR( "force publish failed: %d", fw::err::to_zephyr( ret.error() ) );
    }
}

void Measurement::log_stats() const
{
    // One decimal in fixed point: the logs have no float formatting.
    auto const tenths = []( double value ) { return std::lround( value * 10.0 ); };
    auto const sps = tenths( stats_.samples_per_second() );
    LOG_INF( "measurement stopped: %u samples at %ld.%ld SPS, longest gap %u us, %u lost; %u batches dropped so far",
             static_cast<unsigned>( stats_.count() ), sps / 10, sps % 10, static_cast<unsigned>( stats_.max_gap_us() ),
             static_cast<unsigned>( load_cell_.lost_samples() ), static_cast<unsigned>( dropped_batches_ ) );
    if( stats_.count() == 0 ) {
        return;
    }

    auto const sd = tenths( stats_.sd_raw() );
    LOG_INF( "raw codes: mean %ld, sd %ld.%ld, min %d, max %d; mean %ld g", std::lround( stats_.mean_raw() ), sd / 10, sd % 10,
             static_cast<int>( stats_.min_raw() ), static_cast<int>( stats_.max_raw() ), std::lround( stats_.mean_kg() * 1000.0 ) );
}

void Measurement::publish_state() const
{
    if( auto ret = channels::measurement_state.publish( { .measuring = measuring() }, channels::lock_timeout ); !ret ) {
        LOG_ERR( "measurement state publish failed: %d", fw::err::to_zephyr( ret.error() ) );
    }
}

fw::Result<> Measurement::reply( const progressor::Packet &packet )
{
    std::int64_t const deadline = k_uptime_get() + reply_timeout.count();
    while( true ) {
        auto sent = client_.send_progressor( packet.bytes() );
        if( sent || sent.error() != std::errc::no_buffer_space || k_uptime_get() >= deadline ) {
            return sent;
        }

        k_sleep( K_MSEC( reply_retry_interval.count() ) );
    }
}

std::size_t Measurement::batch_capacity() const
{
    std::size_t const per_packet = progressor::samples_per_packet( client_.att_mtu() );
    if( !rate_ ) {
        return per_packet;
    }

    auto const in_max_duration = static_cast<std::size_t>( hal::samples_per_second( *rate_ ) ) * max_batch_duration.count() / 1000;
    return std::clamp<std::size_t>( in_max_duration, 1, per_packet );
}

} // namespace measurement_manager
