/**
 * @file load_cell.cpp
 * @brief load_cell_svc::LoadCell implementation.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "load_cell.hpp"

#include <zephyr/logging/log.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <expected>
#include <fw/settings.hpp>
#include <iterator>
#include <system_error>

LOG_MODULE_REGISTER( load_cell_svc, CONFIG_APP_LOAD_CELL_SVC_LOG_LEVEL );

namespace load_cell_svc
{

fw::Result<> LoadCell::init()
{
    if( auto ret = adc_.init(); !ret ) {
        LOG_ERR( "ADC not ready: %d", fw::err::to_zephyr( ret.error() ) );
        return ret;
    }

    auto stored = fw::settings::load<float>( factor_key );
    if( !stored ) {
        if( stored.error() != std::errc::no_such_file_or_directory ) {
            LOG_WRN( "calibration factor unreadable (%d), using the default", fw::err::to_zephyr( stored.error() ) );
        }

        factor_ = calibration::default_factor;
    } else if( !calibration::is_plausible( *stored ) ) {
        LOG_WRN( "saved calibration factor implausible, using the default" );
        factor_ = calibration::default_factor;
    } else {
        factor_ = *stored;
    }

    load_points();

    // Saved as samples per second, so the stored value does not depend on the enum.
    auto saved_rate = fw::settings::load<std::uint16_t>( rate_key );
    auto rate = saved_rate ? hal::to_sample_rate( *saved_rate ) : std::unexpected( saved_rate.error() );
    if( rate ) {
        configured_rate_ = *rate;
    } else {
        if( rate.error() != std::errc::no_such_file_or_directory ) {
            LOG_WRN( "saved sample rate unusable, using %u SPS", hal::samples_per_second( default_rate ) );
        }

        configured_rate_ = default_rate;
    }

    return {};
}

hal::SampleRate LoadCell::sample_rate() const
{
    return configured_rate_;
}

fw::Result<> LoadCell::set_sample_rate( hal::SampleRate rate )
{
    if( auto ret = fw::settings::save( rate_key, hal::samples_per_second( rate ) ); !ret ) {
        return ret;
    }

    configured_rate_ = rate;
    LOG_INF( "sample rate set to %u SPS", hal::samples_per_second( rate ) );
    return {};
}

fw::Result<> LoadCell::start( hal::SampleRate rate )
{
    if( auto ret = adc_.start( rate ); !ret ) {
        return ret;
    }

    running_rate_ = rate;
    return {};
}

fw::Result<ForceSample> LoadCell::read( std::chrono::microseconds timeout )
{
    auto sample = adc_.read( timeout );
    if( !sample ) {
        return std::unexpected( sample.error() );
    }

    return ForceSample{ .kg = calibration::to_kg( sample->raw, tare_, factor_ ), .timestamp_us = sample->timestamp_us, .raw = sample->raw };
}

fw::Result<> LoadCell::stop()
{
    running_rate_.reset();
    return adc_.stop();
}

std::uint32_t LoadCell::lost_samples() const
{
    return adc_.lost_samples();
}

fw::Result<double> LoadCell::average_raw( hal::SampleRate rate, std::chrono::milliseconds duration )
{
    std::optional<hal::SampleRate> const previous_rate = running_rate_;
    if( previous_rate != rate ) {
        if( auto ret = adc_.start( rate ); !ret ) {
            return std::unexpected( ret.error() );
        }
    }

    auto const count = std::max<std::int64_t>( 1, ( std::int64_t{ hal::samples_per_second( rate ) } * duration.count() ) / 1000 );
    auto const timeout = hal::read_timeout( rate );
    std::int64_t sum = 0;
    fw::Result<> result{};
    for( std::int64_t i = 0; i < count && result; ++i ) {
        auto sample = adc_.read( timeout );
        if( sample ) {
            sum += sample->raw;
        } else {
            result = std::unexpected( sample.error() );
        }
    }

    // Restore the previous sampling: stopped, or running at its own rate.
    fw::Result<> restored{};
    if( !previous_rate ) {
        restored = adc_.stop();
    } else if( *previous_rate != rate ) {
        restored = adc_.start( *previous_rate );
    }

    if( !result ) {
        return std::unexpected( result.error() );
    }

    if( !restored ) {
        running_rate_.reset();
        return std::unexpected( restored.error() );
    }

    return static_cast<double>( sum ) / static_cast<double>( count );
}

fw::Result<> LoadCell::tare()
{
    auto average = average_raw( running_rate_.value_or( configured_rate_.load() ), tare_duration );
    if( !average ) {
        LOG_ERR( "tare failed: %d", fw::err::to_zephyr( average.error() ) );
        return std::unexpected( average.error() );
    }

    tare_ = static_cast<std::int32_t>( std::lround( *average ) );
    LOG_INF( "tared at %d", tare_ );
    return {};
}

fw::Result<std::size_t> LoadCell::add_calibration_point( float kg )
{
    if( !std::isfinite( kg ) || kg < 0.0F ) {
        return std::unexpected( std::errc::invalid_argument );
    }

    if( point_count_ == points_.size() ) {
        return std::unexpected( std::errc::no_buffer_space );
    }

    auto average = average_raw( calibration_rate, calibration_duration );
    if( !average ) {
        LOG_ERR( "calibration point failed: %d", fw::err::to_zephyr( average.error() ) );
        return std::unexpected( average.error() );
    }

    points_[point_count_] = calibration::Point{ .raw = *average, .kg = kg };
    auto const points = std::span{ points_ }.first( point_count_ + 1 );
    LOG_INF( "calibration point %u: %d codes at %d g", static_cast<unsigned>( points.size() ), static_cast<int>( *average ),
             static_cast<int>( kg * 1000.0F ) );
    // A slope needs two different loads: until then, keep the points (e.g. 0 kg measured twice).
    if( calibration::has_two_loads( points ) ) {
        auto factor = calibration::fit_factor( points );
        if( !factor ) {
            LOG_ERR( "calibration fit failed (%d), point dropped", fw::err::to_zephyr( factor.error() ) );
            return std::unexpected( factor.error() );
        }

        if( auto ret = fw::settings::save( factor_key, *factor ); !ret ) {
            LOG_ERR( "calibration factor not saved, point dropped: %d", fw::err::to_zephyr( ret.error() ) );
            return std::unexpected( ret.error() );
        }

        factor_ = *factor;
    }

    ++point_count_;
    save_points();
    return point_count_;
}

fw::Result<std::size_t> LoadCell::remove_calibration_point( std::size_t index )
{
    if( index >= point_count_ ) {
        return std::unexpected( std::errc::invalid_argument );
    }

    std::array<calibration::Point, max_calibration_points> rest{};
    std::ranges::copy( std::span{ points_ }.first( index ), rest.begin() );
    std::ranges::copy( std::span{ points_ }.subspan( index + 1, point_count_ - index - 1 ),
                       std::next( rest.begin(), static_cast<std::ptrdiff_t>( index ) ) );
    auto const remaining = std::span{ rest }.first( point_count_ - 1 );

    if( calibration::has_two_loads( remaining ) ) {
        if( auto factor = calibration::fit_factor( remaining ); factor ) {
            if( auto ret = fw::settings::save( factor_key, *factor ); !ret ) {
                LOG_ERR( "calibration factor not saved, point kept: %d", fw::err::to_zephyr( ret.error() ) );
                return std::unexpected( ret.error() );
            }

            factor_ = *factor;
        } else {
            LOG_WRN( "the other points do not fit (%d), factor kept", fw::err::to_zephyr( factor.error() ) );
        }
    }

    points_ = rest;
    --point_count_;
    save_points();
    return point_count_;
}

fw::Result<> LoadCell::reset_calibration()
{
    if( auto ret = fw::settings::erase( factor_key ); !ret ) {
        return ret;
    }

    point_count_ = 0;
    factor_ = calibration::default_factor;
    if( auto ret = fw::settings::erase( points_key ); !ret ) {
        LOG_WRN( "calibration points not erased: %d", fw::err::to_zephyr( ret.error() ) );
    }

    return {};
}

std::span<const calibration::Point> LoadCell::calibration_points() const
{
    return std::span{ points_ }.first( point_count_ );
}

void LoadCell::load_points()
{
    point_count_ = 0;
    auto stored = fw::settings::load<StoredPoints>( points_key );
    if( !stored ) {
        if( stored.error() != std::errc::no_such_file_or_directory ) {
            LOG_WRN( "calibration points unreadable (%d), starting without", fw::err::to_zephyr( stored.error() ) );
        }

        return;
    }

    auto const usable = []( const calibration::Point &point ) { return std::isfinite( point.raw ) && std::isfinite( point.kg ) && point.kg >= 0.0F; };
    if( stored->count > max_calibration_points || !std::ranges::all_of( std::span{ stored->points }.first( stored->count ), usable ) ) {
        LOG_WRN( "saved calibration points unusable, starting without" );
        return;
    }
    points_ = stored->points;
    point_count_ = stored->count;
}

void LoadCell::save_points() const
{
    StoredPoints const stored{ .count = static_cast<std::uint8_t>( point_count_ ), .points = points_ };
    if( auto ret = fw::settings::save( points_key, stored ); !ret ) {
        LOG_WRN( "calibration points not saved: %d", fw::err::to_zephyr( ret.error() ) );
    }
}

float LoadCell::calibration_factor() const
{
    return factor_;
}

} // namespace load_cell_svc
