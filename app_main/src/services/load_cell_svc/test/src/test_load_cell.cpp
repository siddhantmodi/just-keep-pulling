/**
 * @file test_load_cell.cpp
 * @brief Unit tests for load_cell_svc::LoadCell with a mocked ADC and real settings storage.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "calibration.hpp"
#include "load_cell.hpp"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <expected>
#include <fw/settings.hpp>
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <hal/mocks/mock_load_cell_adc.hpp>
#include <limits>
#include <system_error>

using ::hal::LoadCellSample;
using ::hal::SampleRate;
using ::hal::mocks::MockLoadCellAdc;
using ::testing::_;
using ::testing::InSequence;
using ::testing::NiceMock;
using ::testing::Return;

namespace
{

// 0.109 g per code: 1 kg = 9174.3 codes.
constexpr double codes_per_kg = 1000.0 / 0.109;

class LoadCellTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        ASSERT_TRUE( fw::settings::init() );
        (void)fw::settings::erase( load_cell_svc::factor_key );
        (void)fw::settings::erase( load_cell_svc::points_key );
        (void)fw::settings::erase( load_cell_svc::rate_key );
        // The mocked ADC reads raw_ with an increasing timestamp.
        ON_CALL( adc_, read( _ ) )
            .WillByDefault(
                [this]( std::chrono::microseconds )
                {
                    timestamp_us_ += 1000;
                    return fw::Result<LoadCellSample>{ LoadCellSample{ .raw = raw_, .timestamp_us = timestamp_us_ } };
                } );
    }

    void TearDown() override
    {
        (void)fw::settings::erase( load_cell_svc::factor_key );
        (void)fw::settings::erase( load_cell_svc::points_key );
        (void)fw::settings::erase( load_cell_svc::rate_key );
    }

    void set_load( double kg, std::int32_t zero = 1000 )
    {
        raw_ = zero + static_cast<std::int32_t>( std::lround( kg * codes_per_kg ) );
    }

    NiceMock<MockLoadCellAdc> adc_;
    load_cell_svc::LoadCell load_cell_{ adc_ };
    std::int32_t raw_{ 0 };
    std::uint64_t timestamp_us_{ 0 };
};

TEST_F( LoadCellTest, InitUsesDefaultFactorWhenNoneSaved )
{
    ASSERT_TRUE( load_cell_.init() );

    EXPECT_FLOAT_EQ( load_cell_.calibration_factor(), calibration::default_factor );
}

TEST_F( LoadCellTest, InitLoadsSavedFactor )
{
    ASSERT_TRUE( fw::settings::save( load_cell_svc::factor_key, 0.2F ) );

    ASSERT_TRUE( load_cell_.init() );

    EXPECT_FLOAT_EQ( load_cell_.calibration_factor(), 0.2F );
}

TEST_F( LoadCellTest, InitIgnoresImplausibleSavedFactor )
{
    ASSERT_TRUE( fw::settings::save( load_cell_svc::factor_key, 5.0F ) );

    ASSERT_TRUE( load_cell_.init() );

    EXPECT_FLOAT_EQ( load_cell_.calibration_factor(), calibration::default_factor );
}

TEST_F( LoadCellTest, InitFailsWhenAdcNotReady )
{
    EXPECT_CALL( adc_, init() ).WillOnce( Return( fw::Result<>{ std::unexpected( std::errc::no_such_device ) } ) );

    EXPECT_EQ( load_cell_.init().error(), std::errc::no_such_device );
}

TEST_F( LoadCellTest, ReadAppliesTareAndFactorAndKeepsTimestampAndCode )
{
    ASSERT_TRUE( load_cell_.init() );
    ASSERT_TRUE( load_cell_.start( SampleRate::sps175 ) );
    set_load( 0.0 );
    ASSERT_TRUE( load_cell_.tare() );
    set_load( 20.0 );

    auto sample = load_cell_.read( std::chrono::milliseconds{ 10 } );

    ASSERT_TRUE( sample );
    EXPECT_NEAR( sample->kg, 20.0F, 0.001F );
    EXPECT_EQ( sample->timestamp_us, timestamp_us_ );
    EXPECT_EQ( sample->raw, raw_ );
}

TEST_F( LoadCellTest, TareWhileStoppedSamplesBrieflyAtTheConfiguredRate )
{
    ASSERT_TRUE( load_cell_.init() );
    ASSERT_TRUE( load_cell_.set_sample_rate( SampleRate::sps1000 ) );
    InSequence sequence;
    EXPECT_CALL( adc_, start( SampleRate::sps1000 ) );
    EXPECT_CALL( adc_, read( _ ) ).Times( 200 ); // 1000 SPS x 200 ms
    EXPECT_CALL( adc_, stop() );

    ASSERT_TRUE( load_cell_.tare() );
}

TEST_F( LoadCellTest, TareWhileSamplingKeepsTheRunningRate )
{
    ASSERT_TRUE( load_cell_.init() );
    ASSERT_TRUE( load_cell_.start( SampleRate::sps1000 ) );
    EXPECT_CALL( adc_, start( _ ) ).Times( 0 );
    EXPECT_CALL( adc_, stop() ).Times( 0 );
    EXPECT_CALL( adc_, read( _ ) ).Times( 200 ); // 1000 SPS x 200 ms

    ASSERT_TRUE( load_cell_.tare() );
}

TEST_F( LoadCellTest, CalibrationSamplesAt90SpsThenRestoresTheRunningRate )
{
    ASSERT_TRUE( load_cell_.init() );
    ASSERT_TRUE( load_cell_.start( SampleRate::sps175 ) );
    InSequence sequence;
    EXPECT_CALL( adc_, start( SampleRate::sps90 ) );
    EXPECT_CALL( adc_, read( _ ) ).Times( 112 ); // 90 SPS x 1.25 s
    EXPECT_CALL( adc_, start( SampleRate::sps175 ) );

    EXPECT_EQ( load_cell_.add_calibration_point( 0.0F ), 1U );
}

TEST_F( LoadCellTest, TwoPointsFitAndSaveTheFactor )
{
    ASSERT_TRUE( load_cell_.init() );
    set_load( 0.0 );
    ASSERT_TRUE( load_cell_.add_calibration_point( 0.0F ) );
    set_load( 20.0 );

    auto points = load_cell_.add_calibration_point( 20.0F );

    ASSERT_TRUE( points );
    EXPECT_EQ( *points, 2U );
    EXPECT_NEAR( load_cell_.calibration_factor(), 0.109F, 1e-5F );
    auto saved = fw::settings::load<float>( load_cell_svc::factor_key );
    ASSERT_TRUE( saved );
    EXPECT_FLOAT_EQ( *saved, load_cell_.calibration_factor() );
}

TEST_F( LoadCellTest, ARepeatedLoadWaitsForAnotherBeforeFitting )
{
    ASSERT_TRUE( load_cell_.init() );
    set_load( 0.0 );
    ASSERT_TRUE( load_cell_.add_calibration_point( 0.0F ) );

    EXPECT_EQ( load_cell_.add_calibration_point( 0.0F ), 2U );
    EXPECT_FLOAT_EQ( load_cell_.calibration_factor(), calibration::default_factor );
    EXPECT_FALSE( fw::settings::load<float>( load_cell_svc::factor_key ) );

    set_load( 20.0 );
    EXPECT_EQ( load_cell_.add_calibration_point( 20.0F ), 3U );
    EXPECT_NEAR( load_cell_.calibration_factor(), 0.109F, 1e-5F );
}

TEST_F( LoadCellTest, AFailedFitDropsTheNewPointAndKeepsTheRest )
{
    ASSERT_TRUE( load_cell_.init() );
    set_load( 0.0 );
    ASSERT_TRUE( load_cell_.add_calibration_point( 0.0F ) );

    // The load changed but the reading did not.
    EXPECT_EQ( load_cell_.add_calibration_point( 20.0F ).error(), std::errc::invalid_argument );

    EXPECT_FLOAT_EQ( load_cell_.calibration_factor(), calibration::default_factor );
    EXPECT_EQ( load_cell_.calibration_points().size(), 1U );
    set_load( 20.0 );
    EXPECT_EQ( load_cell_.add_calibration_point( 20.0F ), 2U );
    EXPECT_NEAR( load_cell_.calibration_factor(), 0.109F, 1e-5F );
}

TEST_F( LoadCellTest, HoldsThePointsInTheOrderAdded )
{
    ASSERT_TRUE( load_cell_.init() );
    set_load( 0.0 );
    ASSERT_TRUE( load_cell_.add_calibration_point( 0.0F ) );
    set_load( 20.0 );
    ASSERT_TRUE( load_cell_.add_calibration_point( 20.0F ) );

    auto const points = load_cell_.calibration_points();
    ASSERT_EQ( points.size(), 2U );
    EXPECT_DOUBLE_EQ( points[0].raw, 1000.0 );
    EXPECT_FLOAT_EQ( points[0].kg, 0.0F );
    EXPECT_NEAR( points[1].raw, 1000.0 + ( 20.0 * codes_per_kg ), 1.0 );
    EXPECT_FLOAT_EQ( points[1].kg, 20.0F );

    ASSERT_TRUE( load_cell_.reset_calibration() );
    EXPECT_TRUE( load_cell_.calibration_points().empty() );
}

TEST_F( LoadCellTest, RemovingAPointRefitsFromTheRest )
{
    ASSERT_TRUE( load_cell_.init() );
    set_load( 0.0 );
    ASSERT_TRUE( load_cell_.add_calibration_point( 0.0F ) );
    set_load( 20.0 );
    ASSERT_TRUE( load_cell_.add_calibration_point( 20.0F ) );
    set_load( 25.0 );
    ASSERT_TRUE( load_cell_.add_calibration_point( 30.0F ) ); // the wrong weight entered
    ASSERT_GT( load_cell_.calibration_factor(), 0.11F );

    EXPECT_EQ( load_cell_.remove_calibration_point( 2 ), 2U );

    EXPECT_NEAR( load_cell_.calibration_factor(), 0.109F, 1e-5F );
    EXPECT_FLOAT_EQ( load_cell_.calibration_points().back().kg, 20.0F );
    auto saved = fw::settings::load<float>( load_cell_svc::factor_key );
    ASSERT_TRUE( saved );
    EXPECT_FLOAT_EQ( *saved, load_cell_.calibration_factor() );
}

TEST_F( LoadCellTest, RemovingAPointKeepsTheOrderOfTheOthers )
{
    ASSERT_TRUE( load_cell_.init() );
    for( float const kg : { 0.0F, 10.0F, 20.0F } ) {
        set_load( kg );
        ASSERT_TRUE( load_cell_.add_calibration_point( kg ) );
    }

    ASSERT_EQ( load_cell_.remove_calibration_point( 0 ), 2U );

    auto const points = load_cell_.calibration_points();
    EXPECT_FLOAT_EQ( points[0].kg, 10.0F );
    EXPECT_FLOAT_EQ( points[1].kg, 20.0F );
}

TEST_F( LoadCellTest, ARemovalLeavingTooFewLoadsKeepsTheFactor )
{
    ASSERT_TRUE( load_cell_.init() );
    set_load( 0.0 );
    ASSERT_TRUE( load_cell_.add_calibration_point( 0.0F ) );
    set_load( 20.0 );
    ASSERT_TRUE( load_cell_.add_calibration_point( 20.0F ) );
    float const factor = load_cell_.calibration_factor();

    EXPECT_EQ( load_cell_.remove_calibration_point( 1 ), 1U );

    EXPECT_FLOAT_EQ( load_cell_.calibration_factor(), factor );
}

TEST_F( LoadCellTest, RemovalRejectsAnIndexPastThePoints )
{
    ASSERT_TRUE( load_cell_.init() );
    set_load( 0.0 );
    ASSERT_TRUE( load_cell_.add_calibration_point( 0.0F ) );

    EXPECT_EQ( load_cell_.remove_calibration_point( 1 ).error(), std::errc::invalid_argument );
    EXPECT_EQ( load_cell_.calibration_points().size(), 1U );
}

TEST_F( LoadCellTest, PointsSurviveARebootAndJoinTheNextFit )
{
    ASSERT_TRUE( load_cell_.init() );
    set_load( 0.0 );
    ASSERT_TRUE( load_cell_.add_calibration_point( 0.0F ) );
    set_load( 20.0 );
    ASSERT_TRUE( load_cell_.add_calibration_point( 20.0F ) );

    load_cell_svc::LoadCell rebooted{ adc_ };
    ASSERT_TRUE( rebooted.init() );

    ASSERT_EQ( rebooted.calibration_points().size(), 2U );
    EXPECT_FLOAT_EQ( rebooted.calibration_points()[1].kg, 20.0F );
    set_load( 40.0 );
    EXPECT_EQ( rebooted.add_calibration_point( 40.0F ), 3U );
}

TEST_F( LoadCellTest, IgnoresUnusableSavedPoints )
{
    load_cell_svc::StoredPoints corrupt{};
    corrupt.count = load_cell_svc::max_calibration_points + 1;
    ASSERT_TRUE( fw::settings::save( load_cell_svc::points_key, corrupt ) );
    ASSERT_TRUE( load_cell_.init() );
    EXPECT_TRUE( load_cell_.calibration_points().empty() );

    load_cell_svc::StoredPoints negative{};
    negative.count = 1;
    negative.points[0] = { .raw = 1000.0, .kg = -5.0F };
    ASSERT_TRUE( fw::settings::save( load_cell_svc::points_key, negative ) );
    ASSERT_TRUE( load_cell_.init() );
    EXPECT_TRUE( load_cell_.calibration_points().empty() );
}

TEST_F( LoadCellTest, RejectsInvalidCalibrationWeights )
{
    ASSERT_TRUE( load_cell_.init() );
    EXPECT_CALL( adc_, read( _ ) ).Times( 0 );

    EXPECT_EQ( load_cell_.add_calibration_point( -1.0F ).error(), std::errc::invalid_argument );
    EXPECT_EQ( load_cell_.add_calibration_point( std::numeric_limits<float>::quiet_NaN() ).error(), std::errc::invalid_argument );
    EXPECT_EQ( load_cell_.add_calibration_point( std::numeric_limits<float>::infinity() ).error(), std::errc::invalid_argument );
}

TEST_F( LoadCellTest, AcceptsAtMostTwentyPoints )
{
    ASSERT_TRUE( load_cell_.init() );
    for( int i = 0; i < 20; ++i ) {
        set_load( i );
        ASSERT_TRUE( load_cell_.add_calibration_point( static_cast<float>( i ) ) ) << "point " << i;
    }

    EXPECT_EQ( load_cell_.add_calibration_point( 25.0F ).error(), std::errc::no_buffer_space );
}

TEST_F( LoadCellTest, ResetCalibrationRestoresDefaultAndErasesSavedFactor )
{
    ASSERT_TRUE( fw::settings::save( load_cell_svc::factor_key, 0.2F ) );
    ASSERT_TRUE( load_cell_.init() );

    ASSERT_TRUE( load_cell_.reset_calibration() );

    EXPECT_FLOAT_EQ( load_cell_.calibration_factor(), calibration::default_factor );
    EXPECT_EQ( fw::settings::load<float>( load_cell_svc::factor_key ).error(), std::errc::no_such_file_or_directory );
}

TEST_F( LoadCellTest, ResetCalibrationErasesTheSavedPoints )
{
    ASSERT_TRUE( load_cell_.init() );
    set_load( 0.0 );
    ASSERT_TRUE( load_cell_.add_calibration_point( 0.0F ) );

    ASSERT_TRUE( load_cell_.reset_calibration() );

    EXPECT_EQ( fw::settings::load<load_cell_svc::StoredPoints>( load_cell_svc::points_key ).error(), std::errc::no_such_file_or_directory );
}

TEST_F( LoadCellTest, AveragingFailureRestoresStoppedState )
{
    ASSERT_TRUE( load_cell_.init() );
    InSequence sequence;
    EXPECT_CALL( adc_, start( _ ) );
    EXPECT_CALL( adc_, read( _ ) ).WillOnce( Return( fw::Result<LoadCellSample>{ std::unexpected( std::errc::io_error ) } ) );
    EXPECT_CALL( adc_, stop() );

    EXPECT_EQ( load_cell_.tare().error(), std::errc::io_error );
}

TEST_F( LoadCellTest, ReadPassesAdcErrorsThrough )
{
    ASSERT_TRUE( load_cell_.init() );
    EXPECT_CALL( adc_, read( _ ) ).WillOnce( Return( fw::Result<LoadCellSample>{ std::unexpected( std::errc::operation_not_permitted ) } ) );

    EXPECT_EQ( load_cell_.read( std::chrono::milliseconds{ 1 } ).error(), std::errc::operation_not_permitted );
}

TEST_F( LoadCellTest, SampleRateDefaultsTo175 )
{
    ASSERT_TRUE( load_cell_.init() );

    EXPECT_EQ( load_cell_.sample_rate(), SampleRate::sps175 );
}

TEST_F( LoadCellTest, SetSampleRateSavesItForLaterBoots )
{
    ASSERT_TRUE( load_cell_.init() );

    ASSERT_TRUE( load_cell_.set_sample_rate( SampleRate::sps1000 ) );

    EXPECT_EQ( load_cell_.sample_rate(), SampleRate::sps1000 );
    load_cell_svc::LoadCell next_boot{ adc_ };
    ASSERT_TRUE( next_boot.init() );
    EXPECT_EQ( next_boot.sample_rate(), SampleRate::sps1000 );
}

TEST_F( LoadCellTest, SavesRateAsSamplesPerSecond )
{
    ASSERT_TRUE( load_cell_.init() );

    ASSERT_TRUE( load_cell_.set_sample_rate( SampleRate::sps330 ) );

    EXPECT_EQ( fw::settings::load<std::uint16_t>( load_cell_svc::rate_key ), 330 );
}

TEST_F( LoadCellTest, InitIgnoresUnsupportedSavedRate )
{
    ASSERT_TRUE( fw::settings::save( load_cell_svc::rate_key, std::uint16_t{ 123 } ) );

    ASSERT_TRUE( load_cell_.init() );

    EXPECT_EQ( load_cell_.sample_rate(), SampleRate::sps175 );
}

} // namespace
