/**
 * @file test_ui_status.cpp
 * @brief Unit tests for the status bar's icons (UI spec: Status icons).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "ui_status.hpp"

#include <cstdint>
#include <gtest/gtest.h>

using ui_model::status;
using ui_model::StatusInput;

namespace
{

constexpr StatusInput on_battery{ .connected = true, .percent = 50, .external_power = false, .charged = false };

std::uint8_t level( std::uint8_t percent )
{
    auto input = on_battery;
    input.percent = percent;
    return status( input ).battery_level;
}

TEST( UiStatusTest, BluetoothIsSolidWhileConnected )
{
    EXPECT_FALSE( status( on_battery ).bluetooth_blinks );
}

TEST( UiStatusTest, BluetoothBlinksWhileAdvertising )
{
    auto input = on_battery;
    input.connected = false;
    EXPECT_TRUE( status( input ).bluetooth_blinks );
}

TEST( UiStatusTest, BatteryLevelIsSixteenthsRounded )
{
    EXPECT_EQ( level( 0 ), 0 );
    EXPECT_EQ( level( 34 ), 5 );
    EXPECT_EQ( level( 35 ), 6 );
    EXPECT_EQ( level( 50 ), 8 );
    EXPECT_EQ( level( 96 ), 15 );
    EXPECT_EQ( level( 97 ), 16 );
    EXPECT_EQ( level( 100 ), 16 );
}

TEST( UiStatusTest, AnyChargeShowsAtLeastOneSixteenth )
{
    EXPECT_EQ( level( 1 ), 1 );
    EXPECT_EQ( level( 3 ), 1 );
}

TEST( UiStatusTest, BatteryBlinksAtTenPercentOrBelow )
{
    auto input = on_battery;
    input.percent = 11;
    EXPECT_FALSE( status( input ).battery_blinks );

    input.percent = 10;
    EXPECT_TRUE( status( input ).battery_blinks );
}

TEST( UiStatusTest, BatteryDoesNotBlinkOnUsb )
{
    auto input = on_battery;
    input.percent = 5;
    input.external_power = true;
    EXPECT_FALSE( status( input ).battery_blinks );
}

TEST( UiStatusTest, BoltShowsOnUsb )
{
    EXPECT_FALSE( status( on_battery ).bolt );

    auto input = on_battery;
    input.external_power = true;
    EXPECT_TRUE( status( input ).bolt );
}

TEST( UiStatusTest, ChargedShowsAFullBattery )
{
    auto input = on_battery;
    input.percent = 94;
    input.external_power = true;
    input.charged = true;
    EXPECT_EQ( status( input ).battery_level, 16 );
}

} // namespace
