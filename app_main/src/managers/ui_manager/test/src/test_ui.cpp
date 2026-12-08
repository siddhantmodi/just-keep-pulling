/**
 * @file test_ui.cpp
 * @brief What events do to the display, against the golden renders in screens/.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "device_model.hpp"
#include "screenshot.hpp"
#include "ui.hpp"

#include <chrono>
#include <gtest/gtest.h>

using device_model::Action;
using device_model::Mode;
using ui_manager::Battery;
using namespace std::chrono_literals;

namespace
{

constexpr Battery on_battery{ .percent = 72, .external_power = false, .charged = false };

class UiTest : public Screenshot
{
protected:
    void SetUp() override
    {
        Screenshot::SetUp();
        ui_.start();
    }

    void go_live()
    {
        ui_.on_ble( true );
        ui_.on_battery( on_battery );
        ui_.on_mode( Mode::normal, now() );
        ui_.on_force( 42.3F, 58.6F );
    }

    /** @brief Move the clock on, and give the UI its deadline as the thread would. */
    void pass( std::chrono::milliseconds by )
    {
        advance( by );
        ui_.on_deadline( now() );
        advance( 0ms );
    }

    ui_manager::Ui ui_;
};

TEST_F( UiTest, StartsOnTheIntro )
{
    EXPECT_TRUE( matches( "01_intro" ) );
}

TEST_F( UiTest, IntroStaysWhileBooting )
{
    ui_.on_mode( Mode::booting, now() );
    EXPECT_TRUE( matches( "01_intro" ) );
}

TEST_F( UiTest, LiveShowsTheForceAndStatus )
{
    go_live();
    EXPECT_TRUE( matches( "02_live" ) );
}

TEST_F( UiTest, ChargingShowsTheCharge )
{
    ui_.on_ble( true );
    ui_.on_battery( { .percent = 73, .external_power = true, .charged = false } );
    ui_.on_mode( Mode::charging, now() );
    EXPECT_TRUE( matches( "17_charging" ) );
}

TEST_F( UiTest, ChargedShowsAHundred )
{
    ui_.on_ble( true );
    ui_.on_mode( Mode::charging, now() );
    ui_.on_battery( { .percent = 94, .external_power = true, .charged = true } );
    EXPECT_TRUE( matches( "18_charged" ) );
}

TEST_F( UiTest, UnpluggingGoesLive )
{
    ui_.on_battery( { .percent = 72, .external_power = true, .charged = false } );
    ui_.on_mode( Mode::charging, now() );
    ui_.on_battery( on_battery );
    ui_.on_mode( Mode::normal, now() );
    ui_.on_ble( true );
    ui_.on_force( 42.3F, 58.6F );
    EXPECT_TRUE( matches( "02_live" ) );
}

TEST_F( UiTest, CalibrationSlidesTheBandInWithAGrowingBar )
{
    go_live();
    ui_.on_force( 20.1F, 0.0F );
    ui_.on_calibrating( true, now() );
    pass( 690ms );
    EXPECT_TRUE( matches( "08_calibrating" ) );
}

TEST_F( UiTest, BandSlidesOutAfterTheLastPoint )
{
    go_live();
    ui_.on_calibrating( true, now() );
    pass( 1250ms );
    ui_.on_calibrating( false, now() );
    pass( 200ms );
    pass( 200ms );
    EXPECT_TRUE( matches( "02_live" ) );
}

TEST_F( UiTest, BluetoothBlinksWhileAdvertising )
{
    go_live();
    ui_.on_ble( false );
    pass( 500ms );
    EXPECT_TRUE( matches( "live_bt_blink_off" ) );

    pass( 500ms );
    EXPECT_TRUE( matches( "02_live" ) );
}

TEST_F( UiTest, ScreensNotDrawnYetLeaveTheLastOne )
{
    go_live();
    ui_.on_action( Action::hold_started, now() );
    EXPECT_TRUE( matches( "02_live" ) );
}

} // namespace
