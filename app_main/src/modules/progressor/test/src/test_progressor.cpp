/**
 * @file test_progressor.cpp
 * @brief Unit tests for the Tindeq Progressor protocol encoding and decoding.
 *
 * Expected bytes are worked out by hand from the spec: little-endian, a code
 * byte, a length byte, then the payload.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "progressor.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <limits>
#include <span>
#include <string>
#include <system_error>
#include <vector>

using progressor::Opcode;

namespace
{

std::vector<std::uint8_t> bytes_of( const progressor::Packet &packet )
{
    auto const view = packet.bytes();
    return { view.begin(), view.end() };
}

// --- decode_command -------------------------------------------------------

TEST( DecodeCommandTest, DecodesEachCommandWithoutPayload )
{
    constexpr std::array opcodes{ Opcode::tare,
                                  Opcode::start_measurement,
                                  Opcode::stop_measurement,
                                  Opcode::get_app_version,
                                  Opcode::shutdown,
                                  Opcode::sample_battery,
                                  Opcode::get_progressor_id,
                                  Opcode::get_calibration,
                                  Opcode::default_calibration,
                                  Opcode::get_sample_rate,
                                  Opcode::get_battery_status };
    for( Opcode const opcode : opcodes ) {
        std::array<std::uint8_t, 1> const write{ static_cast<std::uint8_t>( opcode ) };

        auto command = progressor::decode_command( write );

        ASSERT_TRUE( command ) << "opcode " << static_cast<int>( opcode );
        EXPECT_EQ( command->opcode, opcode );
    }
}

TEST( DecodeCommandTest, AcceptsZeroLengthByteAndIgnoresTrailingBytes )
{
    std::array<std::uint8_t, 2> const with_length{ 0x65, 0x00 };
    std::array<std::uint8_t, 4> const with_trailing{ 0x66, 0x00, 0xAA, 0xBB };

    EXPECT_EQ( progressor::decode_command( with_length )->opcode, Opcode::start_measurement );
    EXPECT_EQ( progressor::decode_command( with_trailing )->opcode, Opcode::stop_measurement );
}

TEST( DecodeCommandTest, TakesTheValueWithOrWithoutALengthByte )
{
    // 20.5 kg is 0x41A40000.
    std::array<std::uint8_t, 5> const point_direct{ 0x69, 0x00, 0x00, 0xA4, 0x41 };
    std::array<std::uint8_t, 6> const point_with_length{ 0x69, 0x04, 0x00, 0x00, 0xA4, 0x41 };
    std::array<std::uint8_t, 3> const rate_direct{ 0x75, 0xE8, 0x03 };
    std::array<std::uint8_t, 4> const rate_with_length{ 0x75, 0x02, 0xE8, 0x03 };
    std::array<std::uint8_t, 2> const removal_direct{ 0x78, 0x02 };
    std::array<std::uint8_t, 3> const removal_with_length{ 0x78, 0x01, 0x02 };

    for( auto const write : { std::span<const std::uint8_t>{ point_direct }, std::span<const std::uint8_t>{ point_with_length } } ) {
        auto command = progressor::decode_command( write );
        ASSERT_TRUE( command );
        EXPECT_EQ( command->opcode, Opcode::add_calibration_point );
        EXPECT_FLOAT_EQ( command->kg, 20.5F );
    }
    for( auto const write : { std::span<const std::uint8_t>{ rate_direct }, std::span<const std::uint8_t>{ rate_with_length } } ) {
        auto command = progressor::decode_command( write );
        ASSERT_TRUE( command );
        EXPECT_EQ( command->opcode, Opcode::set_sample_rate );
        EXPECT_EQ( command->samples_per_second, 1000U );
    }
    for( auto const write : { std::span<const std::uint8_t>{ removal_direct }, std::span<const std::uint8_t>{ removal_with_length } } ) {
        auto command = progressor::decode_command( write );
        ASSERT_TRUE( command );
        EXPECT_EQ( command->opcode, Opcode::remove_calibration_point );
        EXPECT_EQ( command->index, 2U );
    }
}

TEST( DecodeCommandTest, RejectsAValueOfTheWrongSize )
{
    std::array<std::uint8_t, 1> const point_missing{ 0x69 };
    std::array<std::uint8_t, 4> const point_short{ 0x69, 0x00, 0xA4, 0x41 };
    std::array<std::uint8_t, 6> const point_wrong_length{ 0x69, 0x05, 0x00, 0x00, 0xA4, 0x41 };
    std::array<std::uint8_t, 2> const rate_short{ 0x75, 0xE8 };
    std::array<std::uint8_t, 1> const removal_missing{ 0x78 };

    for( auto const write : { std::span<const std::uint8_t>{ point_missing }, std::span<const std::uint8_t>{ point_short },
                              std::span<const std::uint8_t>{ point_wrong_length }, std::span<const std::uint8_t>{ rate_short },
                              std::span<const std::uint8_t>{ removal_missing } } ) {
        EXPECT_EQ( progressor::decode_command( write ).error(), std::errc::invalid_argument ) << "opcode " << static_cast<int>( write[0] );
    }
}

TEST( DecodeCommandTest, RejectsEmptyWrite )
{
    EXPECT_EQ( progressor::decode_command( std::span<const std::uint8_t>{} ).error(), std::errc::invalid_argument );
}

TEST( DecodeCommandTest, ReportsUnknownOpcodesAsNotSupported )
{
    // 0x67/0x68 are the undocumented peak-RFD commands; 0x6A and 0x71 other Progressor
    // calibration commands; 0x79-0x7B Crimpdeq's calibration models; 0x00 is not a command at all.
    for( std::uint8_t const opcode : { 0x00, 0x67, 0x68, 0x6A, 0x71, 0x73, 0x79, 0x7A, 0x7B, 0xFF } ) {
        std::array<std::uint8_t, 1> const write{ opcode };

        EXPECT_EQ( progressor::decode_command( write ).error(), std::errc::not_supported ) << "opcode " << static_cast<int>( opcode );
    }
}

// --- encoders ---------------------------------------------------------------

TEST( EncodeTest, BatteryVoltage )
{
    // 3700 mV = 0x00000E74
    EXPECT_EQ( bytes_of( progressor::encode_battery_voltage( 3700 ) ), ( std::vector<std::uint8_t>{ 0x00, 0x04, 0x74, 0x0E, 0x00, 0x00 } ) );
}

TEST( EncodeTest, AppVersionIsAscii )
{
    EXPECT_EQ( bytes_of( progressor::encode_app_version( "2.0.4" ) ), ( std::vector<std::uint8_t>{ 0x00, 0x05, '2', '.', '0', '.', '4' } ) );
}

TEST( EncodeTest, AppVersionIsTruncatedToLargestPayload )
{
    std::string const long_version( 300, 'x' );

    auto const packet = progressor::encode_app_version( long_version );

    EXPECT_EQ( packet.size, progressor::max_packet_size );
    EXPECT_EQ( packet.data[1], progressor::max_packet_size - progressor::header_size );
}

TEST( EncodeTest, ProgressorIdIsLeastSignificantByteFirst )
{
    progressor::ProgressorId const id{ 0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC };

    EXPECT_EQ( bytes_of( progressor::encode_progressor_id( id ) ), ( std::vector<std::uint8_t>{ 0x00, 0x06, 0xBC, 0x9A, 0x78, 0x56, 0x34, 0x12 } ) );
}

TEST( EncodeTest, WeightMeasurementIsFloatThenTimestampPerSample )
{
    // 1.5 kg = 0x3FC00000, 1000 us = 0x000003E8; -2 kg = 0xC0000000, 2000 us = 0x000007D0
    std::array<progressor::Sample, 2> const samples{ { { .kg = 1.5F, .timestamp_us = 1000 }, { .kg = -2.0F, .timestamp_us = 2000 } } };

    auto packet = progressor::encode_weight_measurements( samples );

    ASSERT_TRUE( packet );
    EXPECT_EQ( bytes_of( *packet ), ( std::vector<std::uint8_t>{ 0x01, 0x10, 0x00, 0x00, 0xC0, 0x3F, 0xE8, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0xC0,
                                                                 0xD0, 0x07, 0x00, 0x00 } ) );
}

TEST( EncodeTest, WeightMeasurementTakesUpToThirtySamples )
{
    std::array<progressor::Sample, progressor::max_samples_per_packet + 1> samples{};

    auto full = progressor::encode_weight_measurements( std::span{ samples }.first( progressor::max_samples_per_packet ) );
    auto too_many = progressor::encode_weight_measurements( samples );
    auto none = progressor::encode_weight_measurements( std::span<const progressor::Sample>{} );

    ASSERT_TRUE( full );
    EXPECT_EQ( full->size, progressor::max_packet_size );
    EXPECT_EQ( too_many.error(), std::errc::invalid_argument );
    EXPECT_EQ( none.error(), std::errc::invalid_argument );
}

TEST( EncodeTest, LowPowerWarningHasNoPayload )
{
    EXPECT_EQ( bytes_of( progressor::encode_low_power_warning() ), ( std::vector<std::uint8_t>{ 0x04, 0x00 } ) );
}

TEST( EncodeTest, CalibrationFactorIsAFloat )
{
    // 0.109 is 0x3DDF3B64.
    EXPECT_EQ( bytes_of( progressor::encode_calibration_factor( 0.109F ) ), ( std::vector<std::uint8_t>{ 0x05, 0x04, 0x64, 0x3B, 0xDF, 0x3D } ) );
}

TEST( EncodeTest, CalibrationPointIsRawThenKg )
{
    // 1000.0 is 0x447A0000, 20.5 is 0x41A40000.
    EXPECT_EQ( bytes_of( progressor::encode_calibration_point( 1000.0F, 20.5F ) ),
               ( std::vector<std::uint8_t>{ 0x06, 0x08, 0x00, 0x00, 0x7A, 0x44, 0x00, 0x00, 0xA4, 0x41 } ) );
}

TEST( EncodeTest, SampleRateIsU16 )
{
    EXPECT_EQ( bytes_of( progressor::encode_sample_rate( 1000 ) ), ( std::vector<std::uint8_t>{ 0x07, 0x02, 0xE8, 0x03 } ) );
}

TEST( EncodeTest, BatteryStatusIsPercentThenCharging )
{
    EXPECT_EQ( bytes_of( progressor::encode_battery_status( 87, true ) ), ( std::vector<std::uint8_t>{ 0x08, 0x02, 87, 0x01 } ) );
    EXPECT_EQ( bytes_of( progressor::encode_battery_status( 5, false ) ), ( std::vector<std::uint8_t>{ 0x08, 0x02, 5, 0x00 } ) );
}

TEST( EncodeTest, CalibrationPointRemovedIsABool )
{
    EXPECT_EQ( bytes_of( progressor::encode_calibration_point_removed( true ) ), ( std::vector<std::uint8_t>{ 0x09, 0x01, 0x01 } ) );
    EXPECT_EQ( bytes_of( progressor::encode_calibration_point_removed( false ) ), ( std::vector<std::uint8_t>{ 0x09, 0x01, 0x00 } ) );
}

// --- samples_per_packet -----------------------------------------------------

TEST( SamplesPerPacketTest, FitsNegotiatedMtu )
{
    EXPECT_EQ( progressor::samples_per_packet( 23 ), 2U );   // default ATT MTU: (23 - 5) / 8
    EXPECT_EQ( progressor::samples_per_packet( 185 ), 22U ); // common iOS MTU
    EXPECT_EQ( progressor::samples_per_packet( 247 ), 30U );
    EXPECT_EQ( progressor::samples_per_packet( 517 ), 30U ); // capped
    EXPECT_EQ( progressor::samples_per_packet( 0 ), 1U );
    EXPECT_EQ( progressor::samples_per_packet( 12 ), 1U );
}

static_assert( progressor::samples_per_packet( 247 ) * progressor::sample_size + progressor::header_size + 3 <= 247,
               "a full packet fits the largest MTU" );

} // namespace
