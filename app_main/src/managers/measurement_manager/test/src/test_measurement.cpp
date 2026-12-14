/**
 * @file test_measurement.cpp
 * @brief Unit tests of measurement_manager::Measurement against a mocked load cell and client.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "calibration.hpp"
#include "measurement.hpp"
#include "mock_client.hpp"
#include "mock_load_cell.hpp"

#include <zephyr/kernel.h>
#include <zephyr/zbus/zbus.h>

#include <array>
#include <bit>
#include <chrono>
#include <cstdint>
#include <expected>
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <hal/battery_charger.hpp>
#include <span>
#include <system_error>
#include <vector>

namespace
{

using channels::TareStatus;
using measurement_manager::Event;
using progressor::Opcode;
using sampling::Mode;
using testing::_;
using testing::ElementsAre;
using testing::NiceMock;
using testing::Return;

constexpr progressor::ProgressorId id{ 0x7E, 0x4E, 0x17, 0x01, 0x1B, 0xD5 };
constexpr std::uint16_t large_mtu = 247;

Event command( Opcode opcode )
{
    return Event::from( progressor::Command{ .opcode = opcode } );
}

Event command( const progressor::Command &command )
{
    return Event::from( command );
}

std::vector<std::uint8_t> bytes_of( const progressor::Packet &packet )
{
    auto const view = packet.bytes();
    return { view.begin(), view.end() };
}

Event add_point( float kg )
{
    return Event::from(
        channels::ConfigCommand{ .type = channels::ConfigCommand::Type::add_calibration_point, .calibration_kg = kg, .samples_per_second = 0 } );
}

Event reset_calibration()
{
    return Event::from(
        channels::ConfigCommand{ .type = channels::ConfigCommand::Type::reset_calibration, .calibration_kg = 0.0F, .samples_per_second = 0 } );
}

Event set_rate( std::uint16_t samples_per_second )
{
    return Event::from( channels::ConfigCommand{
        .type = channels::ConfigCommand::Type::set_sample_rate, .calibration_kg = 0.0F, .samples_per_second = samples_per_second } );
}

channels::CalibrationState calibration_state()
{
    auto state = channels::calibration_state.read( K_NO_WAIT );
    EXPECT_TRUE( state );
    return state.value_or( channels::CalibrationState{} );
}

Event connection( bool connected )
{
    return Event::from( channels::BleState{ .connected = connected } );
}

Event device_mode( device_model::Mode mode )
{
    return Event::from( channels::DeviceMode{ .mode = mode } );
}

std::uint32_t read_u32( const std::vector<std::uint8_t> &bytes, std::size_t at )
{
    std::uint32_t value = 0;
    for( std::size_t i = 0; i < 4; ++i ) {
        value |= static_cast<std::uint32_t>( bytes.at( at + i ) ) << ( 8 * i );
    }

    return value;
}

/** @brief The samples in a weight measurement packet. */
std::vector<progressor::Sample> samples_in( const std::vector<std::uint8_t> &packet )
{
    EXPECT_EQ( packet.at( 0 ), 0x01 );
    EXPECT_EQ( packet.at( 1 ), packet.size() - 2 );
    std::vector<progressor::Sample> samples;
    for( std::size_t at = 2; at + 8 <= packet.size(); at += 8 ) {
        samples.push_back( { .kg = std::bit_cast<float>( read_u32( packet, at ) ), .timestamp_us = read_u32( packet, at + 4 ) } );
    }

    return samples;
}

// What the force channel holds before a test's samples: no reading looks like it.
constexpr channels::Force unread{ .kg = -99.0F, .peak_kg = -99.0F };

channels::Force force()
{
    return channels::force.read( K_NO_WAIT ).value_or( unread );
}

K_MSGQ_DEFINE( published_tares, sizeof( channels::TareState ), 8, alignof( channels::TareState ) );

void on_tare_state( const zbus_channel *chan )
{
    k_msgq_put( &published_tares, zbus_chan_const_msg( chan ), K_NO_WAIT );
}

ZBUS_LISTENER_DEFINE( test_tare_listener, on_tare_state );
ZBUS_CHAN_ADD_OBS( tare_state_chan, test_tare_listener, 0 );

/** @brief The tare states published since the last call. */
std::vector<TareStatus> tares()
{
    std::vector<TareStatus> statuses;
    channels::TareState state{};
    while( k_msgq_get( &published_tares, &state, K_NO_WAIT ) == 0 ) {
        statuses.push_back( state.status );
    }

    return statuses;
}

class MeasurementTest : public testing::Test
{
protected:
    MeasurementTest()
    {
        ON_CALL( load_cell_, sample_rate() ).WillByDefault( Return( hal::SampleRate::sps175 ) );
        ON_CALL( load_cell_, start( _ ) ).WillByDefault( Return( fw::Result<>{} ) );
        ON_CALL( load_cell_, stop() ).WillByDefault( Return( fw::Result<>{} ) );
        ON_CALL( client_, att_mtu() ).WillByDefault( Return( large_mtu ) );
        ON_CALL( client_, set_streaming( _ ) ).WillByDefault( Return( fw::Result<>{} ) );
        ON_CALL( client_, disconnect() ).WillByDefault( Return( fw::Result<>{} ) );
        ON_CALL( client_, send_progressor( _ ) )
            .WillByDefault(
                [this]( std::span<const std::uint8_t> bytes )
                {
                    sent_.emplace_back( bytes.begin(), bytes.end() );
                    return fw::Result<>{};
                } );
        // Samples every period, from an arbitrary boot time.
        ON_CALL( load_cell_, read( _ ) )
            .WillByDefault(
                [this]( std::chrono::microseconds /*timeout*/ )
                {
                    auto const sample = load_cell_svc::ForceSample{ .kg = next_kg_, .timestamp_us = next_us_ };
                    next_kg_ += 1.0F;
                    next_us_ += period_us_;
                    return fw::Result<load_cell_svc::ForceSample>{ sample };
                } );
        static_cast<void>( tares() );
    }

    /** @brief Configure @p rate, which the load cell samples at once started. */
    void use_rate( hal::SampleRate rate )
    {
        ON_CALL( load_cell_, sample_rate() ).WillByDefault( Return( rate ) );
        period_us_ = 1'000'000U / hal::samples_per_second( rate );
    }

    void start_measuring( hal::SampleRate rate = hal::SampleRate::sps175 )
    {
        use_rate( rate );
        ASSERT_TRUE( measurement_.handle( command( Opcode::start_measurement ) ) );
    }

    /** @brief Read @p kg (ADC code @p raw) from now on, still one period apart. */
    void hold( float kg, std::int32_t raw = 0 )
    {
        ON_CALL( load_cell_, read( _ ) )
            .WillByDefault(
                [this, kg, raw]( std::chrono::microseconds /*timeout*/ )
                {
                    auto const sample = load_cell_svc::ForceSample{ .kg = kg, .timestamp_us = next_us_, .raw = raw };
                    next_us_ += period_us_;
                    return fw::Result<load_cell_svc::ForceSample>{ sample };
                } );
    }

    /** @brief Read @p kg and 100 g more in turn: never steady enough to tare. */
    void wobble( float kg )
    {
        ON_CALL( load_cell_, read( _ ) )
            .WillByDefault(
                [this, kg, high = false]( std::chrono::microseconds /*timeout*/ ) mutable
                {
                    auto const sample = load_cell_svc::ForceSample{ .kg = high ? kg + 0.1F : kg, .timestamp_us = next_us_ };
                    high = !high;
                    next_us_ += period_us_;
                    return fw::Result<load_cell_svc::ForceSample>{ sample };
                } );
    }

    void go_live()
    {
        ASSERT_TRUE( measurement_.handle( device_mode( device_model::Mode::normal ) ) );
    }

    /** @brief Idle readings at 0, then @p kg: a change if far enough. */
    void move_to( float kg )
    {
        hold( 0.0F );
        sample( 1 );
        hold( kg );
        sample( 1 );
    }

    void sample( unsigned count )
    {
        for( unsigned i = 0; i < count; ++i ) {
            ASSERT_TRUE( measurement_.sample() );
        }
    }

    NiceMock<load_cell_svc::MockLoadCell> load_cell_;
    NiceMock<ble_svc::MockClient> client_;
    measurement_manager::Measurement measurement_{ load_cell_, client_, id };
    std::vector<std::vector<std::uint8_t>> sent_;
    std::array<calibration::Point, 2> points_{ calibration::Point{ .raw = 1000.0, .kg = 0.0F }, calibration::Point{ .raw = 184'486.0, .kg = 20.0F } };
    float next_kg_{ 0.0F };
    std::uint64_t next_us_{ 12'345'678 };
    std::uint32_t period_us_{ 5714 };
};

TEST_F( MeasurementTest, StartLeavesTheLoadCellAlone )
{
    EXPECT_CALL( load_cell_, start( _ ) ).Times( 0 );
    EXPECT_CALL( load_cell_, set_zero( _ ) ).Times( 0 );
    measurement_.start();
    EXPECT_EQ( measurement_.mode(), Mode::off );
}

TEST_F( MeasurementTest, StartMeasurementSamplesAtTheConfiguredRateAndAsksForStreaming )
{
    ON_CALL( load_cell_, sample_rate() ).WillByDefault( Return( hal::SampleRate::sps600 ) );
    EXPECT_CALL( load_cell_, start( hal::SampleRate::sps600 ) ).WillOnce( Return( fw::Result<>{} ) );
    EXPECT_CALL( client_, set_streaming( true ) );

    EXPECT_TRUE( measurement_.handle( command( Opcode::start_measurement ) ) );
    EXPECT_TRUE( measurement_.measuring() );
}

TEST_F( MeasurementTest, StartMeasurementFailsWhenTheLoadCellDoes )
{
    EXPECT_CALL( load_cell_, start( _ ) ).WillOnce( Return( std::unexpected( std::errc::io_error ) ) );
    EXPECT_CALL( client_, set_streaming( _ ) ).Times( 0 );

    EXPECT_EQ( measurement_.handle( command( Opcode::start_measurement ) ), std::unexpected( std::errc::io_error ) );
    EXPECT_FALSE( measurement_.measuring() );
}

TEST_F( MeasurementTest, SampleFailsWhenNotSampling )
{
    EXPECT_CALL( load_cell_, read( _ ) ).Times( 0 );
    EXPECT_EQ( measurement_.sample(), std::unexpected( std::errc::operation_not_permitted ) );
}

TEST_F( MeasurementTest, BatchesUpTo50MillisecondsOfSamples )
{
    start_measuring( hal::SampleRate::sps175 ); // 8 samples in 50 ms

    sample( 7 );
    EXPECT_TRUE( sent_.empty() );
    sample( 1 );

    ASSERT_EQ( sent_.size(), 1U );
    auto const samples = samples_in( sent_[0] );
    ASSERT_EQ( samples.size(), 8U );
    EXPECT_FLOAT_EQ( samples[0].kg, 0.0F );
    EXPECT_FLOAT_EQ( samples[7].kg, 7.0F );
}

TEST_F( MeasurementTest, TimestampsCountFromOnePeriodBeforeTheFirstSample )
{
    start_measuring( hal::SampleRate::sps175 );
    sample( 8 );

    auto const samples = samples_in( sent_.at( 0 ) );
    for( std::size_t i = 0; i < samples.size(); ++i ) {
        EXPECT_EQ( samples[i].timestamp_us, ( i + 1 ) * 5714 );
    }
}

TEST_F( MeasurementTest, BatchesAtMostWhatOneNotificationCarries )
{
    ON_CALL( client_, att_mtu() ).WillByDefault( Return( 23 ) ); // 2 samples
    start_measuring( hal::SampleRate::sps1000 );

    sample( 6 );

    ASSERT_EQ( sent_.size(), 3U );
    EXPECT_EQ( samples_in( sent_[0] ).size(), 2U );
}

TEST_F( MeasurementTest, SendsThirtySamplesPerNotificationAt1000Sps )
{
    start_measuring( hal::SampleRate::sps1000 );

    sample( 30 );

    ASSERT_EQ( sent_.size(), 1U );
    EXPECT_EQ( samples_in( sent_[0] ).size(), 30U );
}

TEST_F( MeasurementTest, SendsEverySampleAtLowRates )
{
    start_measuring( hal::SampleRate::sps20 ); // one sample per 50 ms

    sample( 3 );

    EXPECT_EQ( sent_.size(), 3U );
}

TEST_F( MeasurementTest, UsesALargerMtuOnceExchanged )
{
    ON_CALL( client_, att_mtu() ).WillByDefault( Return( 23 ) );
    start_measuring( hal::SampleRate::sps1000 );
    sample( 2 );
    ON_CALL( client_, att_mtu() ).WillByDefault( Return( large_mtu ) );

    sample( 30 );

    ASSERT_EQ( sent_.size(), 2U );
    EXPECT_EQ( samples_in( sent_[1] ).size(), 30U );
}

TEST_F( MeasurementTest, StopSendsThePendingSamplesAndStopsTheLoadCell )
{
    start_measuring();
    sample( 3 );
    EXPECT_CALL( load_cell_, stop() ).WillOnce( Return( fw::Result<>{} ) );
    EXPECT_CALL( client_, set_streaming( false ) );

    EXPECT_TRUE( measurement_.handle( command( Opcode::stop_measurement ) ) );

    ASSERT_EQ( sent_.size(), 1U );
    EXPECT_EQ( samples_in( sent_[0] ).size(), 3U );
    EXPECT_FALSE( measurement_.measuring() );
}

TEST_F( MeasurementTest, PublishesWhenAMeasurementStartsAndStops )
{
    start_measuring();
    auto state = channels::measurement_state.read( K_NO_WAIT );
    ASSERT_TRUE( state );
    EXPECT_TRUE( state->measuring );

    ASSERT_TRUE( measurement_.handle( command( Opcode::stop_measurement ) ) );
    state = channels::measurement_state.read( K_NO_WAIT );
    ASSERT_TRUE( state );
    EXPECT_FALSE( state->measuring );
}

TEST_F( MeasurementTest, StopWhenNotMeasuringDoesNothing )
{
    EXPECT_CALL( load_cell_, stop() ).Times( 0 );
    EXPECT_TRUE( measurement_.handle( command( Opcode::stop_measurement ) ) );
    EXPECT_TRUE( sent_.empty() );
}

TEST_F( MeasurementTest, StartWhileMeasuringStartsANewTimeline )
{
    start_measuring();
    sample( 3 );
    EXPECT_CALL( load_cell_, start( _ ) ).Times( 0 );

    ASSERT_TRUE( measurement_.handle( command( Opcode::start_measurement ) ) );
    sample( 8 );

    ASSERT_EQ( sent_.size(), 1U );
    auto const samples = samples_in( sent_[0] );
    EXPECT_FLOAT_EQ( samples[0].kg, 3.0F ); // the first three were dropped
    EXPECT_EQ( samples[0].timestamp_us, 5714U );
}

TEST_F( MeasurementTest, ReportsAPullAtMostEveryTenSeconds )
{
    start_measuring( hal::SampleRate::sps20 );
    ASSERT_TRUE( channels::pull.publish( { .kg = 0.0F }, K_NO_WAIT ) );
    next_kg_ = 25.0F;
    auto const pulled = [] { return channels::pull.read( K_NO_WAIT ).value_or( channels::Pull{} ).kg; };

    sample( 1 );
    EXPECT_FLOAT_EQ( pulled(), 25.0F );

    ASSERT_TRUE( channels::pull.publish( { .kg = 0.0F }, K_NO_WAIT ) );
    sample( 199 ); // 9.95 s later
    EXPECT_FLOAT_EQ( pulled(), 0.0F );
    sample( 1 ); // 10 s
    EXPECT_NE( pulled(), 0.0F );
}

TEST_F( MeasurementTest, PushingIsNotAPull )
{
    start_measuring();
    ASSERT_TRUE( channels::pull.publish( { .kg = 0.0F }, K_NO_WAIT ) );
    hold( -25.0F );

    sample( 3 );

    EXPECT_FLOAT_EQ( channels::pull.read( K_NO_WAIT ).value_or( channels::Pull{ .kg = 99.0F } ).kg, 0.0F );
}

TEST_F( MeasurementTest, PublishesTheMeanForceEveryTenthOfASecond )
{
    start_measuring( hal::SampleRate::sps20 );
    ASSERT_TRUE( channels::force.publish( unread, K_NO_WAIT ) );

    sample( 2 ); // 0 and 1 kg, 50 ms apart
    EXPECT_FLOAT_EQ( force().kg, unread.kg );

    sample( 1 ); // 2 kg, 100 ms after the first
    EXPECT_FLOAT_EQ( force().kg, 1.0F );
    EXPECT_FLOAT_EQ( force().peak_kg, 0.0F );
}

TEST_F( MeasurementTest, ForceCarriesThePeakOfThePull )
{
    start_measuring( hal::SampleRate::sps20 );
    hold( 30.0F );
    sample( 3 );
    hold( 0.0F );
    sample( 3 );

    EXPECT_FLOAT_EQ( force().kg, 0.0F );
    EXPECT_FLOAT_EQ( force().peak_kg, 30.0F );
}

TEST_F( MeasurementTest, ALightLoadIsNotAPull )
{
    start_measuring();
    ASSERT_TRUE( channels::pull.publish( { .kg = 0.0F }, K_NO_WAIT ) );
    ON_CALL( load_cell_, read( _ ) ).WillByDefault( Return( fw::Result<load_cell_svc::ForceSample>{ { .kg = 1.9F, .timestamp_us = 1 } } ) );

    sample( 3 );

    EXPECT_FLOAT_EQ( channels::pull.read( K_NO_WAIT ).value_or( channels::Pull{ .kg = 99.0F } ).kg, 0.0F );
}

TEST_F( MeasurementTest, StartPublishesTheCalibration )
{
    ON_CALL( load_cell_, calibration_factor() ).WillByDefault( Return( 0.109F ) );
    measurement_.start();

    auto const state = calibration_state();
    EXPECT_EQ( state.status, channels::CalibrationStatus::ok );
    EXPECT_EQ( state.points, 0 );
    EXPECT_FLOAT_EQ( state.factor_g_per_code, 0.109F );
}

TEST_F( MeasurementTest, AddsACalibrationPointAndPublishesTheResult )
{
    ON_CALL( load_cell_, calibration_factor() ).WillByDefault( Return( 0.12F ) );
    ON_CALL( load_cell_, calibration_points() ).WillByDefault( Return( std::span<const calibration::Point>{ points_ } ) );
    EXPECT_CALL( load_cell_, add_calibration_point( 20.5F ) ).WillOnce( Return( fw::Result<std::size_t>{ 2 } ) );

    EXPECT_TRUE( measurement_.handle( add_point( 20.5F ) ) );

    auto const state = calibration_state();
    EXPECT_EQ( state.status, channels::CalibrationStatus::ok );
    EXPECT_EQ( state.points, 2 );
    EXPECT_FLOAT_EQ( state.factor_g_per_code, 0.12F );
    EXPECT_TRUE( sent_.empty() ); // nothing on the Progressor service
}

TEST_F( MeasurementTest, PublishesMeasuringWhileAveragingAPoint )
{
    EXPECT_CALL( load_cell_, add_calibration_point( _ ) )
        .WillOnce(
            []
            {
                EXPECT_EQ( calibration_state().status, channels::CalibrationStatus::measuring );
                return fw::Result<std::size_t>{ 1 };
            } );
    EXPECT_TRUE( measurement_.handle( add_point( 5.0F ) ) );
}

TEST_F( MeasurementTest, ReportsAFullCalibration )
{
    EXPECT_CALL( load_cell_, add_calibration_point( _ ) ).WillOnce( Return( std::unexpected( std::errc::no_buffer_space ) ) );
    EXPECT_EQ( measurement_.handle( add_point( 1.0F ) ), std::unexpected( std::errc::no_buffer_space ) );
    EXPECT_EQ( calibration_state().status, channels::CalibrationStatus::full );
}

TEST_F( MeasurementTest, ReportsARejectedFit )
{
    EXPECT_CALL( load_cell_, add_calibration_point( _ ) )
        .WillOnce( Return( fw::Result<std::size_t>{ 1 } ) )
        .WillOnce( Return( std::unexpected( std::errc::result_out_of_range ) ) );
    ASSERT_TRUE( measurement_.handle( add_point( 0.0F ) ) );

    EXPECT_FALSE( measurement_.handle( add_point( 1.0F ) ) );

    auto const state = calibration_state();
    EXPECT_EQ( state.status, channels::CalibrationStatus::fit_rejected );
    EXPECT_EQ( state.points, 0 );
}

TEST_F( MeasurementTest, ReportsAFailedPoint )
{
    EXPECT_CALL( load_cell_, add_calibration_point( _ ) ).WillOnce( Return( std::unexpected( std::errc::timed_out ) ) );
    EXPECT_FALSE( measurement_.handle( add_point( 1.0F ) ) );
    EXPECT_EQ( calibration_state().status, channels::CalibrationStatus::failed );
}

TEST_F( MeasurementTest, ResetsTheCalibration )
{
    EXPECT_CALL( load_cell_, add_calibration_point( _ ) ).WillOnce( Return( fw::Result<std::size_t>{ 3 } ) );
    ASSERT_TRUE( measurement_.handle( add_point( 1.0F ) ) );
    EXPECT_CALL( load_cell_, reset_calibration() ).WillOnce( Return( fw::Result<>{} ) );
    ON_CALL( load_cell_, calibration_factor() ).WillByDefault( Return( 0.109F ) );

    EXPECT_TRUE( measurement_.handle( reset_calibration() ) );

    auto const state = calibration_state();
    EXPECT_EQ( state.status, channels::CalibrationStatus::ok );
    EXPECT_EQ( state.points, 0 );
    EXPECT_FLOAT_EQ( state.factor_g_per_code, 0.109F );
}

TEST_F( MeasurementTest, SetsTheSampleRate )
{
    EXPECT_CALL( load_cell_, set_sample_rate( hal::SampleRate::sps600 ) ).WillOnce( Return( fw::Result<>{} ) );
    EXPECT_TRUE( measurement_.handle( set_rate( 600 ) ) );
}

TEST_F( MeasurementTest, RejectsAnUnsupportedSampleRate )
{
    EXPECT_CALL( load_cell_, set_sample_rate( _ ) ).Times( 0 );
    EXPECT_EQ( measurement_.handle( set_rate( 100 ) ), std::unexpected( std::errc::not_supported ) );
}

TEST_F( MeasurementTest, AnswersTheAppVersion )
{
    ASSERT_TRUE( measurement_.handle( command( Opcode::get_app_version ) ) );
    ASSERT_EQ( sent_.size(), 1U );
    EXPECT_EQ( sent_[0], ( std::vector<std::uint8_t>{ 0x00, 5, '1', '.', '2', '.', '3' } ) );
}

TEST_F( MeasurementTest, AnswersTheProgressorIdLeastSignificantByteFirst )
{
    ASSERT_TRUE( measurement_.handle( command( Opcode::get_progressor_id ) ) );
    ASSERT_EQ( sent_.size(), 1U );
    EXPECT_EQ( sent_[0], ( std::vector<std::uint8_t>{ 0x00, 6, 0xD5, 0x1B, 0x01, 0x17, 0x4E, 0x7E } ) );
}

TEST_F( MeasurementTest, AnswersTheLatestBatteryReading )
{
    ASSERT_TRUE( channels::battery.publish( { .status = { .millivolts = 3812 }, .percent = 50 }, K_NO_WAIT ) );

    ASSERT_TRUE( measurement_.handle( command( Opcode::sample_battery ) ) );
    ASSERT_EQ( sent_.size(), 1U );
    EXPECT_EQ( sent_[0], ( std::vector<std::uint8_t>{ 0x00, 4, 0xE4, 0x0E, 0x00, 0x00 } ) ); // 3812 mV
}

TEST_F( MeasurementTest, ShutdownStopsMeasuringAndDisconnects )
{
    start_measuring();
    sample( 2 );
    EXPECT_CALL( load_cell_, stop() ).WillOnce( Return( fw::Result<>{} ) );
    EXPECT_CALL( client_, disconnect() ).WillOnce( Return( fw::Result<>{} ) );

    EXPECT_TRUE( measurement_.handle( command( Opcode::shutdown ) ) );
    EXPECT_FALSE( measurement_.measuring() );
    EXPECT_TRUE( sent_.empty() );
}

TEST_F( MeasurementTest, ShutdownDisconnectsEvenIfTheLoadCellFailsToStop )
{
    start_measuring();
    EXPECT_CALL( load_cell_, stop() ).WillOnce( Return( std::unexpected( std::errc::io_error ) ) );
    EXPECT_CALL( client_, disconnect() ).WillOnce( Return( fw::Result<>{} ) );

    EXPECT_EQ( measurement_.handle( command( Opcode::shutdown ) ), std::unexpected( std::errc::io_error ) );
    EXPECT_FALSE( measurement_.measuring() );
}

TEST_F( MeasurementTest, DisconnectionStopsMeasuringWithoutSending )
{
    start_measuring();
    sample( 2 );
    EXPECT_CALL( load_cell_, stop() ).WillOnce( Return( fw::Result<>{} ) );

    EXPECT_TRUE( measurement_.handle( connection( false ) ) );
    EXPECT_FALSE( measurement_.measuring() );
    EXPECT_TRUE( sent_.empty() );
}

TEST_F( MeasurementTest, ConnectionChangesNothing )
{
    EXPECT_CALL( load_cell_, start( _ ) ).Times( 0 );
    EXPECT_TRUE( measurement_.handle( connection( true ) ) );
    EXPECT_FALSE( measurement_.measuring() );
}

TEST_F( MeasurementTest, DropsBatchesTheLinkHasNoRoomForAndKeepsMeasuring )
{
    start_measuring( hal::SampleRate::sps20 );
    EXPECT_CALL( client_, send_progressor( _ ) )
        .WillOnce( Return( std::unexpected( std::errc::no_buffer_space ) ) )
        .WillRepeatedly( Return( fw::Result<>{} ) );

    sample( 3 );

    EXPECT_EQ( measurement_.dropped_batches(), 1U );
    EXPECT_TRUE( measurement_.measuring() );
}

TEST_F( MeasurementTest, KeepsMeasuringWhenTheClientIsNotSubscribed )
{
    start_measuring( hal::SampleRate::sps20 );
    ON_CALL( client_, send_progressor( _ ) ).WillByDefault( Return( std::unexpected( std::errc::not_connected ) ) );

    sample( 3 );

    EXPECT_EQ( measurement_.dropped_batches(), 0U );
    EXPECT_TRUE( measurement_.measuring() );
}

TEST_F( MeasurementTest, AFailedReadIsRetried )
{
    start_measuring();
    EXPECT_CALL( load_cell_, read( _ ) )
        .WillOnce( Return( std::unexpected( std::errc::resource_unavailable_try_again ) ) )
        .WillOnce( Return( fw::Result<load_cell_svc::ForceSample>{ { .kg = 1.0F, .timestamp_us = 1'000'000 } } ) );

    EXPECT_EQ( measurement_.sample(), std::unexpected( std::errc::resource_unavailable_try_again ) );
    EXPECT_TRUE( measurement_.sample() );
    EXPECT_TRUE( measurement_.measuring() );
}

TEST_F( MeasurementTest, RepeatedFailedReadsStopTheMeasurement )
{
    start_measuring();
    ON_CALL( load_cell_, read( _ ) ).WillByDefault( Return( std::unexpected( std::errc::resource_unavailable_try_again ) ) );
    EXPECT_CALL( load_cell_, stop() ).WillOnce( Return( fw::Result<>{} ) );

    for( unsigned i = 0; i < measurement_manager::max_read_failures; ++i ) {
        EXPECT_FALSE( measurement_.sample() );
    }

    EXPECT_FALSE( measurement_.measuring() );
}

TEST_F( MeasurementTest, ReadsWaitAtLeastTwoSamplePeriods )
{
    start_measuring( hal::SampleRate::sps20 );
    EXPECT_CALL( load_cell_, read( testing::Ge( std::chrono::microseconds{ 100'000 } ) ) );
    (void)measurement_.sample();
}

// --- Tares -------------------------------------------------------------------

TEST_F( MeasurementTest, ATareSamplesUntilTheReadingHoldsSteadyThenZeroesThere )
{
    use_rate( hal::SampleRate::sps20 );
    hold( 0.5F, 1234 );
    EXPECT_CALL( load_cell_, start( hal::SampleRate::sps20 ) );

    ASSERT_TRUE( measurement_.handle( command( Opcode::tare ) ) );
    EXPECT_THAT( tares(), ElementsAre( TareStatus::running ) );
    EXPECT_EQ( measurement_.mode(), Mode::full );
    EXPECT_FALSE( measurement_.measuring() );

    sample( 4 ); // 150 ms steady
    EXPECT_TRUE( tares().empty() );

    testing::InSequence const in_order;
    EXPECT_CALL( load_cell_, set_zero( 1234 ) );
    EXPECT_CALL( load_cell_, stop() );
    sample( 1 ); // 200 ms
    EXPECT_THAT( tares(), ElementsAre( TareStatus::tared ) );
    EXPECT_EQ( measurement_.mode(), Mode::off );
}

TEST_F( MeasurementTest, TheDeviceAsksForTaresToo )
{
    ASSERT_TRUE( measurement_.handle( Event::tare_request() ) );
    EXPECT_THAT( tares(), ElementsAre( TareStatus::running ) );
}

TEST_F( MeasurementTest, ATareShowsTheForceWhileItWaits )
{
    use_rate( hal::SampleRate::sps20 );
    ASSERT_TRUE( channels::force.publish( unread, K_NO_WAIT ) );
    wobble( 4.6F );
    ASSERT_TRUE( measurement_.handle( command( Opcode::tare ) ) );

    sample( 3 ); // 100 ms
    EXPECT_NEAR( force().kg, 4.633F, 0.001F );
}

TEST_F( MeasurementTest, ATareZeroesTheForceAndThePeak )
{
    start_measuring( hal::SampleRate::sps20 );
    hold( 30.0F );
    sample( 3 );
    ASSERT_TRUE( measurement_.handle( command( Opcode::tare ) ) );

    sample( 5 );

    EXPECT_THAT( tares(), ElementsAre( TareStatus::running, TareStatus::tared ) );
    EXPECT_FLOAT_EQ( force().kg, 0.0F );
    EXPECT_FLOAT_EQ( force().peak_kg, 0.0F );
}

TEST_F( MeasurementTest, NoSteadyReadingInTwoSecondsKeepsTheZeroAndThePeak )
{
    start_measuring( hal::SampleRate::sps20 );
    hold( 30.0F );
    sample( 3 );
    wobble( 0.0F );
    EXPECT_CALL( load_cell_, set_zero( _ ) ).Times( 0 );
    EXPECT_CALL( load_cell_, stop() ).Times( 0 );
    ASSERT_TRUE( measurement_.handle( command( Opcode::tare ) ) );

    sample( 40 ); // 1.95 s
    EXPECT_THAT( tares(), ElementsAre( TareStatus::running ) );
    sample( 1 ); // 2 s

    EXPECT_THAT( tares(), ElementsAre( TareStatus::failed ) );
    EXPECT_FLOAT_EQ( force().peak_kg, 30.0F );
    EXPECT_TRUE( measurement_.measuring() );
}

TEST_F( MeasurementTest, ATareDuringATareIsIgnored )
{
    EXPECT_CALL( load_cell_, start( _ ) ).Times( 1 );

    ASSERT_TRUE( measurement_.handle( command( Opcode::tare ) ) );
    ASSERT_TRUE( measurement_.handle( Event::tare_request() ) );

    EXPECT_THAT( tares(), ElementsAre( TareStatus::running ) );
}

TEST_F( MeasurementTest, ATareWhileMeasuringKeepsTheLoadCellRunning )
{
    start_measuring( hal::SampleRate::sps20 );
    hold( 0.0F );
    EXPECT_CALL( load_cell_, start( _ ) ).Times( 0 );
    EXPECT_CALL( load_cell_, stop() ).Times( 0 );

    ASSERT_TRUE( measurement_.handle( command( Opcode::tare ) ) );
    sample( 5 );

    EXPECT_THAT( tares(), ElementsAre( TareStatus::running, TareStatus::tared ) );
    EXPECT_TRUE( measurement_.measuring() );
}

TEST_F( MeasurementTest, AMeasurementStartedDuringATareOutlastsIt )
{
    use_rate( hal::SampleRate::sps20 );
    hold( 0.0F );
    EXPECT_CALL( load_cell_, start( _ ) ).Times( 1 );
    EXPECT_CALL( load_cell_, stop() ).Times( 0 );
    ASSERT_TRUE( measurement_.handle( command( Opcode::tare ) ) );

    ASSERT_TRUE( measurement_.handle( command( Opcode::start_measurement ) ) );
    sample( 5 );

    EXPECT_THAT( tares(), ElementsAre( TareStatus::running, TareStatus::tared ) );
    EXPECT_EQ( measurement_.mode(), Mode::full );
}

TEST_F( MeasurementTest, AnAppDisconnectingDuringATareStillCompletesIt )
{
    start_measuring( hal::SampleRate::sps20 );
    hold( 0.0F, 42 );
    ASSERT_TRUE( measurement_.handle( command( Opcode::tare ) ) );
    sample( 2 );
    EXPECT_CALL( load_cell_, stop() ).Times( 0 );

    ASSERT_TRUE( measurement_.handle( connection( false ) ) );
    EXPECT_FALSE( measurement_.measuring() );
    EXPECT_EQ( measurement_.mode(), Mode::full );

    testing::Mock::VerifyAndClearExpectations( &load_cell_ );
    testing::InSequence const in_order;
    EXPECT_CALL( load_cell_, set_zero( 42 ) );
    EXPECT_CALL( load_cell_, stop() );
    sample( 3 );
    EXPECT_THAT( tares(), ElementsAre( TareStatus::running, TareStatus::tared ) );
    EXPECT_EQ( measurement_.mode(), Mode::off );
}

TEST_F( MeasurementTest, ACalibrationPointCancelsATare )
{
    use_rate( hal::SampleRate::sps20 );
    ASSERT_TRUE( measurement_.handle( command( Opcode::tare ) ) );
    testing::InSequence const in_order;
    EXPECT_CALL( load_cell_, stop() );
    EXPECT_CALL( load_cell_, add_calibration_point( 5.0F ) ).WillOnce( Return( fw::Result<std::size_t>{ 1 } ) );

    EXPECT_TRUE( measurement_.handle( add_point( 5.0F ) ) );

    EXPECT_THAT( tares(), ElementsAre( TareStatus::running, TareStatus::failed ) );
    EXPECT_EQ( measurement_.mode(), Mode::off );
}

TEST_F( MeasurementTest, ATareFailsWhenTheLoadCellDoesNotStart )
{
    EXPECT_CALL( load_cell_, start( _ ) ).WillOnce( Return( std::unexpected( std::errc::io_error ) ) );

    EXPECT_EQ( measurement_.handle( command( Opcode::tare ) ), std::unexpected( std::errc::io_error ) );

    EXPECT_THAT( tares(), ElementsAre( TareStatus::running, TareStatus::failed ) );
    EXPECT_EQ( measurement_.mode(), Mode::off );
}

TEST_F( MeasurementTest, RepeatedFailedReadsFailATare )
{
    ASSERT_TRUE( measurement_.handle( command( Opcode::tare ) ) );
    ON_CALL( load_cell_, read( _ ) ).WillByDefault( Return( std::unexpected( std::errc::resource_unavailable_try_again ) ) );
    EXPECT_CALL( load_cell_, stop() );

    for( unsigned i = 0; i < measurement_manager::max_read_failures; ++i ) {
        EXPECT_FALSE( measurement_.sample() );
    }

    EXPECT_THAT( tares(), ElementsAre( TareStatus::running, TareStatus::failed ) );
    EXPECT_EQ( measurement_.mode(), Mode::off );
}

// --- Sampling for the live screen -----------------------------------------

TEST_F( MeasurementTest, OffUntilTheLiveScreenIsUp )
{
    EXPECT_EQ( measurement_.mode(), Mode::off );

    go_live();
    EXPECT_EQ( measurement_.mode(), Mode::idle );
}

TEST_F( MeasurementTest, AnIdleReadingStartsTheLoadCellReadsOnceAndStopsIt )
{
    use_rate( hal::SampleRate::sps90 );
    go_live();
    testing::InSequence const in_order;
    EXPECT_CALL( load_cell_, start( hal::SampleRate::sps90 ) );
    EXPECT_CALL( load_cell_, read( hal::read_timeout( hal::SampleRate::sps90 ) ) );
    EXPECT_CALL( load_cell_, stop() );

    EXPECT_TRUE( measurement_.sample() );
    EXPECT_EQ( measurement_.mode(), Mode::idle );
}

TEST_F( MeasurementTest, TheLiveScreenShowsEachIdleReadingAsItIs )
{
    go_live();
    ASSERT_TRUE( channels::force.publish( unread, K_NO_WAIT ) );
    hold( 0.25F );

    sample( 1 );
    EXPECT_FLOAT_EQ( force().kg, 0.25F );
}

TEST_F( MeasurementTest, AMoveOfMoreThan300GramsSamplesAtFullRate )
{
    go_live();
    EXPECT_CALL( load_cell_, start( _ ) ).Times( 3 ); // two idle readings, then for good
    EXPECT_CALL( load_cell_, stop() ).Times( 2 );

    move_to( 0.5F );
    EXPECT_EQ( measurement_.mode(), Mode::full );
    sample( 3 );
}

TEST_F( MeasurementTest, AMoveOf300GramsStaysIdle )
{
    go_live();

    move_to( 0.3F );
    EXPECT_EQ( measurement_.mode(), Mode::idle );
}

TEST_F( MeasurementTest, BackToIdleAfterTenQuietSeconds )
{
    use_rate( hal::SampleRate::sps20 );
    go_live();
    move_to( 0.5F );

    sample( 199 ); // 9.95 s later
    EXPECT_EQ( measurement_.mode(), Mode::full );

    EXPECT_CALL( load_cell_, stop() );
    sample( 1 ); // 10 s
    EXPECT_EQ( measurement_.mode(), Mode::idle );
}

TEST_F( MeasurementTest, APullStaysAtFullRateUntilTenSecondsAfterLettingGo )
{
    use_rate( hal::SampleRate::sps20 );
    go_live();
    move_to( 30.0F );
    sample( 400 ); // 20 s steady
    EXPECT_EQ( measurement_.mode(), Mode::full );

    hold( 0.0F );
    sample( 200 ); // 9.95 s after letting go; the peak reset 5.3 s after
    EXPECT_EQ( measurement_.mode(), Mode::full );

    sample( 1 );
    EXPECT_EQ( measurement_.mode(), Mode::idle );
}

TEST_F( MeasurementTest, ATareKeepsFullRateAfterIt )
{
    use_rate( hal::SampleRate::sps20 );
    go_live();
    hold( 0.0F );
    EXPECT_CALL( load_cell_, start( _ ) );
    EXPECT_CALL( load_cell_, stop() ).Times( 0 );

    ASSERT_TRUE( measurement_.handle( command( Opcode::tare ) ) );
    sample( 5 );

    EXPECT_THAT( tares(), ElementsAre( TareStatus::running, TareStatus::tared ) );
    EXPECT_EQ( measurement_.mode(), Mode::full );
}

TEST_F( MeasurementTest, NothingSamplesWhileCharging )
{
    go_live();
    move_to( 0.5F );
    EXPECT_CALL( load_cell_, stop() );

    ASSERT_TRUE( measurement_.handle( device_mode( device_model::Mode::charging ) ) );

    EXPECT_EQ( measurement_.mode(), Mode::off );
    EXPECT_EQ( measurement_.sample(), std::unexpected( std::errc::operation_not_permitted ) );
}

TEST_F( MeasurementTest, AFullRateThatCouldNotStartIsTriedAtTheNextSample )
{
    go_live();
    hold( 0.0F );
    sample( 1 );
    hold( 0.5F );
    EXPECT_CALL( load_cell_, start( _ ) )
        .WillOnce( Return( fw::Result<>{} ) ) // the idle reading
        .WillOnce( Return( std::unexpected( std::errc::io_error ) ) )
        .WillOnce( Return( fw::Result<>{} ) );

    EXPECT_TRUE( measurement_.sample() );
    EXPECT_EQ( measurement_.mode(), Mode::full );
    EXPECT_TRUE( measurement_.sample() );
}

TEST_F( MeasurementTest, RepeatedFailedIdleReadingsStopThemUntilTheLiveScreenComesBack )
{
    go_live();
    ON_CALL( load_cell_, read( _ ) ).WillByDefault( Return( std::unexpected( std::errc::resource_unavailable_try_again ) ) );

    for( unsigned i = 0; i < measurement_manager::max_read_failures; ++i ) {
        EXPECT_FALSE( measurement_.sample() );
    }

    EXPECT_EQ( measurement_.mode(), Mode::off );
    ASSERT_TRUE( measurement_.handle( device_mode( device_model::Mode::charging ) ) );
    ASSERT_TRUE( measurement_.handle( device_mode( device_model::Mode::normal ) ) );
    EXPECT_EQ( measurement_.mode(), Mode::idle );
}

TEST_F( MeasurementTest, ATareTriesTheLoadCellAgainAfterFailedReads )
{
    go_live();
    ON_CALL( load_cell_, read( _ ) ).WillByDefault( Return( std::unexpected( std::errc::resource_unavailable_try_again ) ) );
    for( unsigned i = 0; i < measurement_manager::max_read_failures; ++i ) {
        EXPECT_FALSE( measurement_.sample() );
    }

    ASSERT_TRUE( measurement_.handle( command( Opcode::tare ) ) );
    EXPECT_EQ( measurement_.mode(), Mode::full );
}

// --- Crimpdeq's commands --------------------------------------------------

TEST_F( MeasurementTest, CrimpdeqAddPointMeasuresItThenSendsTheCalibration )
{
    ON_CALL( load_cell_, calibration_factor() ).WillByDefault( Return( 0.109F ) );
    ON_CALL( load_cell_, calibration_points() ).WillByDefault( Return( std::span<const calibration::Point>{ points_ } ) );
    EXPECT_CALL( load_cell_, add_calibration_point( 20.0F ) ).WillOnce( Return( fw::Result<std::size_t>{ 2 } ) );

    EXPECT_TRUE( measurement_.handle( command( { .opcode = Opcode::add_calibration_point, .kg = 20.0F } ) ) );

    EXPECT_EQ( sent_, ( std::vector<std::vector<std::uint8_t>>{ bytes_of( progressor::encode_calibration_factor( 0.109F ) ),
                                                                bytes_of( progressor::encode_calibration_point( 1000.0F, 0.0F ) ),
                                                                bytes_of( progressor::encode_calibration_point( 184'486.0F, 20.0F ) ) } ) );
    EXPECT_EQ( calibration_state().points, 2 ); // the JustKeepPulling service follows too
}

TEST_F( MeasurementTest, CrimpdeqAddPointSendsNothingWhenItFails )
{
    EXPECT_CALL( load_cell_, add_calibration_point( _ ) ).WillOnce( Return( std::unexpected( std::errc::result_out_of_range ) ) );

    EXPECT_FALSE( measurement_.handle( command( { .opcode = Opcode::add_calibration_point, .kg = 20.0F } ) ) );

    EXPECT_TRUE( sent_.empty() );
}

TEST_F( MeasurementTest, GetCalibrationSendsTheFactorThenEachPoint )
{
    ON_CALL( load_cell_, calibration_factor() ).WillByDefault( Return( 0.12F ) );

    ASSERT_TRUE( measurement_.handle( command( Opcode::get_calibration ) ) );
    EXPECT_EQ( sent_, ( std::vector<std::vector<std::uint8_t>>{ bytes_of( progressor::encode_calibration_factor( 0.12F ) ) } ) );

    sent_.clear();
    ON_CALL( load_cell_, calibration_points() ).WillByDefault( Return( std::span<const calibration::Point>{ points_ } ) );
    ASSERT_TRUE( measurement_.handle( command( Opcode::get_calibration ) ) );
    EXPECT_EQ( sent_.size(), 3U );
}

TEST_F( MeasurementTest, DefaultCalibrationResetsAndSendsTheDefault )
{
    ON_CALL( load_cell_, calibration_factor() ).WillByDefault( Return( 0.109F ) );
    EXPECT_CALL( load_cell_, reset_calibration() ).WillOnce( Return( fw::Result<>{} ) );

    EXPECT_TRUE( measurement_.handle( command( Opcode::default_calibration ) ) );

    EXPECT_EQ( sent_, ( std::vector<std::vector<std::uint8_t>>{ bytes_of( progressor::encode_calibration_factor( 0.109F ) ) } ) );
    EXPECT_EQ( calibration_state().status, channels::CalibrationStatus::ok );
}

TEST_F( MeasurementTest, RemovingAPointSendsTheNewCalibrationThenThatItWasRemoved )
{
    ON_CALL( load_cell_, calibration_factor() ).WillByDefault( Return( 0.109F ) );
    std::span<const calibration::Point> const left{ points_.data(), 1 };
    ON_CALL( load_cell_, calibration_points() ).WillByDefault( Return( left ) );
    EXPECT_CALL( load_cell_, remove_calibration_point( 1U ) ).WillOnce( Return( fw::Result<std::size_t>{ 1 } ) );

    EXPECT_TRUE( measurement_.handle( command( { .opcode = Opcode::remove_calibration_point, .index = 1 } ) ) );

    EXPECT_EQ( sent_, ( std::vector<std::vector<std::uint8_t>>{ bytes_of( progressor::encode_calibration_factor( 0.109F ) ),
                                                                bytes_of( progressor::encode_calibration_point( 1000.0F, 0.0F ) ),
                                                                bytes_of( progressor::encode_calibration_point_removed( true ) ) } ) );
    EXPECT_EQ( calibration_state().points, 1 );
}

TEST_F( MeasurementTest, AFailedRemovalAnswersThatNothingWasRemoved )
{
    EXPECT_CALL( load_cell_, remove_calibration_point( 7U ) ).WillOnce( Return( std::unexpected( std::errc::invalid_argument ) ) );

    EXPECT_EQ( measurement_.handle( command( { .opcode = Opcode::remove_calibration_point, .index = 7 } ) ),
               std::unexpected( std::errc::invalid_argument ) );

    EXPECT_EQ( sent_, ( std::vector<std::vector<std::uint8_t>>{ bytes_of( progressor::encode_calibration_point_removed( false ) ) } ) );
}

TEST_F( MeasurementTest, SetSampleRateSavesItAndRepliesWithTheRate )
{
    EXPECT_CALL( load_cell_, set_sample_rate( hal::SampleRate::sps1000 ) )
        .WillOnce(
            [this]( hal::SampleRate rate )
            {
                ON_CALL( load_cell_, sample_rate() ).WillByDefault( Return( rate ) );
                return fw::Result<>{};
            } );

    EXPECT_TRUE( measurement_.handle( command( { .opcode = Opcode::set_sample_rate, .samples_per_second = 1000 } ) ) );

    EXPECT_EQ( sent_, ( std::vector<std::vector<std::uint8_t>>{ bytes_of( progressor::encode_sample_rate( 1000 ) ) } ) );
}

TEST_F( MeasurementTest, AnUnsupportedSampleRateKeepsTheRateAndRepliesWithIt )
{
    EXPECT_CALL( load_cell_, set_sample_rate( _ ) ).Times( 0 );

    EXPECT_EQ( measurement_.handle( command( { .opcode = Opcode::set_sample_rate, .samples_per_second = 100 } ) ),
               std::unexpected( std::errc::not_supported ) );

    EXPECT_EQ( sent_, ( std::vector<std::vector<std::uint8_t>>{ bytes_of( progressor::encode_sample_rate( 175 ) ) } ) );
}

TEST_F( MeasurementTest, GetSampleRateRepliesWithTheConfiguredRate )
{
    ON_CALL( load_cell_, sample_rate() ).WillByDefault( Return( hal::SampleRate::sps330 ) );

    EXPECT_TRUE( measurement_.handle( command( Opcode::get_sample_rate ) ) );

    EXPECT_EQ( sent_, ( std::vector<std::vector<std::uint8_t>>{ bytes_of( progressor::encode_sample_rate( 330 ) ) } ) );
}

TEST_F( MeasurementTest, GetBatteryStatusRepliesWithTheChargeAndWhetherCharging )
{
    hal::BatteryStatus status{};
    status.charge = hal::ChargeState::constant_current;
    ASSERT_TRUE( channels::battery.publish( { .status = status, .percent = 87 }, K_NO_WAIT ) );

    EXPECT_TRUE( measurement_.handle( command( Opcode::get_battery_status ) ) );

    EXPECT_EQ( sent_, ( std::vector<std::vector<std::uint8_t>>{ bytes_of( progressor::encode_battery_status( 87, true ) ) } ) );
}

TEST_F( MeasurementTest, RepliesWaitForRoomInTheNotificationQueue )
{
    EXPECT_CALL( client_, send_progressor( _ ) )
        .WillOnce( Return( std::unexpected( std::errc::no_buffer_space ) ) )
        .WillOnce( Return( std::unexpected( std::errc::no_buffer_space ) ) )
        .WillOnce( Return( fw::Result<>{} ) );

    EXPECT_TRUE( measurement_.handle( command( Opcode::get_app_version ) ) );
}

TEST_F( MeasurementTest, AReplyGivesUpWhenTheQueueStaysFull )
{
    ON_CALL( client_, send_progressor( _ ) ).WillByDefault( Return( std::unexpected( std::errc::no_buffer_space ) ) );
    std::int64_t const start = k_uptime_get();

    EXPECT_EQ( measurement_.handle( command( Opcode::get_app_version ) ), std::unexpected( std::errc::no_buffer_space ) );

    EXPECT_GE( k_uptime_get() - start, measurement_manager::reply_timeout.count() );
}

} // namespace
