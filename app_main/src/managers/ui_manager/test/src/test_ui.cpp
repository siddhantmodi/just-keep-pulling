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
#include <fw/settings.hpp>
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
        ASSERT_TRUE( fw::settings::init() );
        (void)fw::settings::erase( ui_manager::unit_key );
        Screenshot::SetUp();
        ui_.start( after_update_ );
    }

    void go_live( float kg = 42.3F, float peak_kg = 58.6F )
    {
        ui_.on_ble( true );
        ui_.on_battery( on_battery );
        ui_.on_mode( Mode::normal, now() );
        ui_.on_force( kg, peak_kg );
    }

    /** @brief Move the clock on, and give the UI its deadline as the thread would. */
    void pass( std::chrono::milliseconds by )
    {
        advance( by );
        ui_.on_deadline( now() );
        advance( 0ms );
    }

    bool after_update_{ false };
    ui_manager::Ui ui_{ "1.4.0" };
};

class UiAfterUpdateTest : public UiTest
{
protected:
    UiAfterUpdateTest()
    {
        after_update_ = true;
    }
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

TEST_F( UiTest, ATareSlidesTheBandInWithAShrinkingBar )
{
    go_live( 0.4F, 0.0F );
    ui_.on_tare_started( now() );
    pass( 300ms );
    EXPECT_TRUE( matches( "04_taring" ) );
}

TEST_F( UiTest, ALongTareAsksToHoldStill )
{
    go_live( 3.8F, 0.0F );
    ui_.on_tare_started( now() );
    pass( 500ms );
    pass( 600ms );
    EXPECT_TRUE( matches( "05_taring_hold_still" ) );
}

TEST_F( UiTest, ASteadyTareSaysZeroed )
{
    go_live();
    ui_.on_tare_started( now() );
    pass( 250ms );
    ui_.on_tare_finished( true, now() );
    ui_.on_force( 0.0F, 0.0F );
    advance( 0ms );
    EXPECT_TRUE( matches( "06_tared" ) );
}

TEST_F( UiTest, NoSteadyReadingSaysNotSteady )
{
    go_live( 4.6F, 0.0F );
    ui_.on_tare_started( now() );
    pass( 500ms );
    pass( 1500ms );
    ui_.on_tare_finished( false, now() );
    advance( 0ms );
    EXPECT_TRUE( matches( "07_tare_not_steady" ) );
}

TEST_F( UiTest, TheBandSlidesOutAfterZeroed )
{
    go_live();
    ui_.on_tare_started( now() );
    pass( 250ms );
    ui_.on_tare_finished( true, now() );
    pass( 1000ms );
    pass( 200ms );
    EXPECT_TRUE( matches( "02_live" ) );
}

TEST_F( UiTest, ThePeakCountsDownWhenItResets )
{
    go_live();
    ui_.on_force( 42.3F, 0.0F );
    advance( 250ms );
    EXPECT_TRUE( matches( "peak_counting_down" ) );

    advance( 250ms );
    EXPECT_TRUE( matches( "peak_reset" ) );
}

TEST_F( UiTest, ReadingsDuringTheCountdownLeaveIt )
{
    go_live();
    ui_.on_force( 42.3F, 0.0F );
    advance( 100ms );
    ui_.on_force( 42.3F, 0.0F );
    advance( 150ms );
    EXPECT_TRUE( matches( "peak_counting_down" ) );
}

TEST_F( UiTest, ANewPullStopsTheCountdown )
{
    go_live();
    ui_.on_force( 42.3F, 0.0F );
    advance( 250ms );
    ui_.on_force( 42.3F, 58.6F );
    advance( 250ms );
    EXPECT_TRUE( matches( "02_live" ) );
}

TEST_F( UiTest, ADoublePressPushesTheUnitSplash )
{
    go_live();
    ui_.on_action( Action::toggle_unit, now() );
    pass( 200ms );
    EXPECT_TRUE( matches( "unit_change_lb" ) );
}

TEST_F( UiTest, TheLiveScreenComesBackInTheNewUnit )
{
    go_live( 1.0F, 0.0F );
    ui_.on_action( Action::toggle_unit, now() );
    pass( 500ms );
    ui_.on_force( 42.3F, 58.6F );
    pass( 300ms );
    pass( 200ms );
    EXPECT_TRUE( matches( "live_lb" ) );
}

TEST_F( UiTest, ASecondDoublePressDuringTheSplashSwitchesBack )
{
    go_live();
    ui_.on_action( Action::toggle_unit, now() );
    pass( 500ms );
    ui_.on_action( Action::toggle_unit, now() );
    advance( 0ms );
    EXPECT_TRUE( matches( "unit_change_kg" ) );

    pass( 800ms );
    pass( 200ms );
    EXPECT_TRUE( matches( "02_live" ) );
}

TEST_F( UiTest, TheUnitSurvivesARestart )
{
    go_live();
    ui_.on_action( Action::toggle_unit, now() );
    pass( 200ms );

    ui_manager::Ui restarted{ "1.4.0" };
    restarted.start( false );
    restarted.on_ble( true );
    restarted.on_battery( on_battery );
    restarted.on_mode( Mode::normal, now() );
    restarted.on_force( 42.3F, 58.6F );
    EXPECT_TRUE( matches( "live_lb" ) );
}

TEST_F( UiTest, PluggingInDuringThePushShowsCharging )
{
    go_live();
    ui_.on_action( Action::toggle_unit, now() );
    pass( 100ms );
    ui_.on_battery( { .percent = 73, .external_power = true, .charged = false } );
    ui_.on_mode( Mode::charging, now() );
    advance( 0ms );
    EXPECT_TRUE( matches( "17_charging" ) );
}

TEST_F( UiTest, PluggingInAsThePushStartsShowsCharging )
{
    go_live();
    ui_.on_action( Action::toggle_unit, now() );
    ui_.on_battery( { .percent = 73, .external_power = true, .charged = false } );
    ui_.on_mode( Mode::charging, now() );
    advance( 0ms );
    EXPECT_TRUE( matches( "17_charging" ) );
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

TEST_F( UiTest, TheWarningSlidesTheBandInWithAShrinkingBar )
{
    go_live( 0.0F, 0.0F );
    ui_.on_auto_off_warning( now() );
    pass( 6s );
    EXPECT_TRUE( matches( "10_auto_off_warning" ) );
}

TEST_F( UiTest, ActivitySlidesTheWarningOut )
{
    go_live();
    ui_.on_auto_off_warning( now() );
    pass( 2s );
    ui_.on_auto_off_cancelled( now() );
    pass( 500ms );
    EXPECT_TRUE( matches( "02_live" ) );
}

TEST_F( UiTest, HoldingFillsTheBar )
{
    go_live();
    ui_.on_action( Action::hold_started, now() );
    pass( 1200ms );
    EXPECT_TRUE( matches( "11_power_off_hold" ) );
}

TEST_F( UiTest, ReleasingGoesBackLive )
{
    go_live();
    ui_.on_action( Action::hold_started, now() );
    pass( 500ms );
    ui_.on_action( Action::hold_cancelled, now() );
    EXPECT_TRUE( matches( "02_live" ) );
}

TEST_F( UiTest, PoweringOffSaysGgThenGoesWhite )
{
    go_live();
    ui_.on_power_off( now() );
    ui_.on_mode( Mode::powering_off, now() );
    EXPECT_TRUE( matches( "12_gg" ) );

    pass( 500ms );
    EXPECT_TRUE( matches( "13_off" ) );
}

TEST_F( UiTest, ALowBatterySaysChargeMeThenGoesWhite )
{
    go_live();
    ui_.on_battery_low( now() );
    ui_.on_mode( Mode::powering_off, now() );
    EXPECT_TRUE( matches( "14_battery_low" ) );

    pass( 3s );
    EXPECT_TRUE( matches( "13_off" ) );
}

TEST_F( UiTest, AFailedPowerOffSaysSoThenGoesLive )
{
    go_live();
    ui_.on_power_off( now() );
    ui_.on_mode( Mode::powering_off, now() );
    pass( 500ms );
    pass( 1500ms );
    ui_.on_power_off_failed( now() );
    ui_.on_mode( Mode::normal, now() );
    EXPECT_TRUE( matches( "power_off_failed" ) );

    pass( 3s );
    EXPECT_TRUE( matches( "02_live" ) );
}

TEST_F( UiTest, UsbDuringChargeMeShowsCharging )
{
    go_live();
    ui_.on_battery_low( now() );
    ui_.on_mode( Mode::powering_off, now() );
    pass( 1s );
    ui_.on_battery( { .percent = 73, .external_power = true, .charged = false } );
    ui_.on_auto_off_cancelled( now() );
    ui_.on_mode( Mode::charging, now() );
    EXPECT_TRUE( matches( "17_charging" ) );
}

// Firmware update

TEST_F( UiTest, AnUpdateShowsItsProgress )
{
    go_live();
    ui_.on_mode( Mode::updating, now() );
    ui_.on_update_progress( 42 );
    EXPECT_TRUE( matches( "19_updating" ) );
}

TEST_F( UiTest, ProgressBeforeTheModeShowsOnceItChanges )
{
    go_live();
    ui_.on_update_progress( 42 );
    ui_.on_mode( Mode::updating, now() );
    EXPECT_TRUE( matches( "19_updating" ) );
}

TEST_F( UiTest, AFinishedUploadSaysRestarting )
{
    go_live();
    ui_.on_mode( Mode::updating, now() );
    ui_.on_update_progress( 100 );
    ui_.on_update_finished( true, now() );
    EXPECT_TRUE( matches( "21_update_restarting" ) );
}

TEST_F( UiTest, AFailedUpdateSaysSoThenGoesBack )
{
    go_live();
    ui_.on_mode( Mode::updating, now() );
    ui_.on_update_progress( 42 );
    ui_.on_update_finished( false, now() );
    ui_.on_mode( Mode::normal, now() );
    EXPECT_TRUE( matches( "23_update_failed" ) );

    pass( 3s );
    EXPECT_TRUE( matches( "02_live" ) );
}

TEST_F( UiAfterUpdateTest, UpdateCompleteFollowsTheIntro )
{
    go_live();
    EXPECT_TRUE( matches( "22_update_complete" ) );

    pass( 2s );
    EXPECT_TRUE( matches( "02_live" ) );
}

} // namespace
