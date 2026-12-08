/**
 * @file test_ui_flow.cpp
 * @brief Unit tests for which screen shows (UI spec: Screens, Boot, Charging,
 *        Firmware update, Low battery, Auto-off).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "number_format.hpp"
#include "ui_flow.hpp"

#include <chrono>
#include <gtest/gtest.h>
#include <optional>

using device_model::Action;
using device_model::Mode;
using number_format::Unit;
using ui_model::BandText;
using ui_model::Flow;
using ui_model::Screen;
using namespace std::chrono_literals;

namespace
{

// The UI spec's timings.
constexpr ui_model::FlowTiming spec_timing{
    .update_complete = 2500ms, .unit_splash = 800ms, .gg = 500ms, .battery_low = 3s, .update_failed = 3s, .power_off_failed = 3s };
constexpr ui_model::BandTiming spec_band{ .tare = 2000ms,
                                          .hold_still = 500ms,
                                          .zeroed_hold = 1000ms,
                                          .not_steady_hold = 1500ms,
                                          .calibration_point = 1250ms,
                                          .calibration_linger = 200ms,
                                          .auto_off_warning = 10s };

class UiFlowTest : public ::testing::Test
{
protected:
    Flow flow_{ spec_timing, spec_band };
};

class UiFlowLiveTest : public UiFlowTest
{
protected:
    void SetUp() override
    {
        flow_.on_mode( Mode::normal, 1200ms );
        ASSERT_EQ( flow_.screen(), Screen::live );
    }

    static constexpr auto now = 5s;
};

// Boot

TEST_F( UiFlowTest, StartsOnTheIntro )
{
    EXPECT_EQ( flow_.screen(), Screen::intro );
    EXPECT_EQ( flow_.deadline(), std::nullopt );
}

TEST_F( UiFlowTest, IntroEndsWhenTheDeviceIsReady )
{
    flow_.on_mode( Mode::booting, 0ms );
    EXPECT_EQ( flow_.screen(), Screen::intro );

    flow_.on_mode( Mode::normal, 1200ms );
    EXPECT_EQ( flow_.screen(), Screen::live );
}

TEST_F( UiFlowTest, IntroLeadsToCharging )
{
    flow_.on_mode( Mode::charging, 1200ms );

    EXPECT_EQ( flow_.screen(), Screen::charging );
}

TEST_F( UiFlowTest, UpdateCompleteFollowsTheIntroAfterAnUpdate )
{
    flow_.after_update();
    flow_.on_mode( Mode::normal, 1200ms );
    EXPECT_EQ( flow_.screen(), Screen::update_complete );
    EXPECT_EQ( flow_.deadline(), 3700ms );

    flow_.on_deadline( 3700ms );
    EXPECT_EQ( flow_.screen(), Screen::live );
}

TEST_F( UiFlowTest, ModeChangesDuringUpdateCompleteApplyAfterIt )
{
    flow_.after_update();
    flow_.on_mode( Mode::normal, 1200ms );
    flow_.on_mode( Mode::charging, 2000ms );
    EXPECT_EQ( flow_.screen(), Screen::update_complete );

    flow_.on_deadline( 3700ms );
    EXPECT_EQ( flow_.screen(), Screen::charging );
}

// Actions

TEST_F( UiFlowLiveTest, UnitToggleShowsTheSplash )
{
    flow_.on_action( Action::toggle_unit, now );
    EXPECT_EQ( flow_.screen(), Screen::unit_splash );
    EXPECT_EQ( flow_.deadline(), now + 800ms );

    flow_.on_deadline( now + 800ms );
    EXPECT_EQ( flow_.screen(), Screen::live );
}

TEST_F( UiFlowTest, StartsInKilograms )
{
    EXPECT_EQ( flow_.unit(), Unit::kg );
}

TEST_F( UiFlowLiveTest, UnitToggleSwitchesTheUnit )
{
    flow_.on_action( Action::toggle_unit, now );
    EXPECT_EQ( flow_.unit(), Unit::lb );

    flow_.on_deadline( now + 800ms );
    flow_.on_action( Action::toggle_unit, now + 2s );
    EXPECT_EQ( flow_.unit(), Unit::kg );
}

TEST_F( UiFlowLiveTest, ASecondToggleDuringTheSplashSwitchesBack )
{
    flow_.on_action( Action::toggle_unit, now );
    flow_.on_action( Action::toggle_unit, now + 500ms );

    EXPECT_EQ( flow_.unit(), Unit::kg );
    EXPECT_EQ( flow_.screen(), Screen::unit_splash );
    EXPECT_EQ( flow_.deadline(), now + 1300ms );
}

TEST_F( UiFlowTest, TheUnitStaysOffTheLiveScreen )
{
    flow_.on_mode( Mode::charging, 1200ms );
    flow_.on_action( Action::toggle_unit, 5s );

    EXPECT_EQ( flow_.unit(), Unit::kg );
    EXPECT_EQ( flow_.screen(), Screen::charging );
}

TEST_F( UiFlowLiveTest, TheUnitStaysDuringTheHold )
{
    flow_.on_action( Action::hold_started, now );
    flow_.on_action( Action::toggle_unit, now + 100ms );

    EXPECT_EQ( flow_.unit(), Unit::kg );
    EXPECT_EQ( flow_.screen(), Screen::power_off_hold );
}

TEST_F( UiFlowLiveTest, TheSavedUnitShowsNoSplash )
{
    flow_.set_unit( Unit::lb );

    EXPECT_EQ( flow_.unit(), Unit::lb );
    EXPECT_EQ( flow_.screen(), Screen::live );
    EXPECT_EQ( flow_.deadline(), std::nullopt );
}

TEST_F( UiFlowLiveTest, UnitSplashDropsTheBand )
{
    flow_.on_tare_started( now );
    flow_.on_tare_finished( true, now + 250ms );

    flow_.on_action( Action::toggle_unit, now + 500ms );
    EXPECT_EQ( flow_.band().view(), std::nullopt );
}

TEST_F( UiFlowLiveTest, HoldShowsThePowerOffScreen )
{
    flow_.on_action( Action::hold_started, now );

    EXPECT_EQ( flow_.screen(), Screen::power_off_hold );
}

TEST_F( UiFlowLiveTest, CancelledHoldGoesBack )
{
    flow_.on_action( Action::hold_started, now );
    flow_.on_action( Action::hold_cancelled, now + 1s );

    EXPECT_EQ( flow_.screen(), Screen::live );
}

TEST_F( UiFlowLiveTest, TareAndPowerOffRequestsChangeNoScreen )
{
    flow_.on_action( Action::tare, now );
    flow_.on_action( Action::power_off, now );

    EXPECT_EQ( flow_.screen(), Screen::live );
}

// Power off

TEST_F( UiFlowLiveTest, PowerOffSaysGgThenWhite )
{
    flow_.on_power_off( now );
    EXPECT_EQ( flow_.screen(), Screen::gg );
    EXPECT_EQ( flow_.deadline(), now + 500ms );

    flow_.on_deadline( now + 500ms );
    EXPECT_EQ( flow_.screen(), Screen::off );
    EXPECT_EQ( flow_.deadline(), std::nullopt );
}

TEST_F( UiFlowLiveTest, LowBatteryShowsForThreeSecondsThenWhite )
{
    flow_.on_battery_low( now );
    EXPECT_EQ( flow_.screen(), Screen::battery_low );
    EXPECT_EQ( flow_.deadline(), now + 3s );

    flow_.on_deadline( now + 3s );
    EXPECT_EQ( flow_.screen(), Screen::off );
}

TEST_F( UiFlowLiveTest, PoweringOffDropsTheWarning )
{
    flow_.on_auto_off_warning( now );
    flow_.on_power_off( now + 10s );

    EXPECT_EQ( flow_.band().view(), std::nullopt );
}

TEST_F( UiFlowLiveTest, AStoppedPowerOffGoesBackToTheModeScreen )
{
    flow_.on_battery_low( now );
    flow_.on_mode( Mode::powering_off, now );
    EXPECT_EQ( flow_.screen(), Screen::battery_low );

    flow_.on_mode( Mode::charging, now + 1s ); // USB came
    EXPECT_EQ( flow_.screen(), Screen::charging );
}

TEST_F( UiFlowLiveTest, AFailedPowerOffSaysSoForThreeSecondsThenGoesLive )
{
    flow_.on_power_off( now );
    flow_.on_mode( Mode::powering_off, now );
    flow_.on_deadline( now + 500ms );
    flow_.on_power_off_failed( now + 2s );
    EXPECT_EQ( flow_.screen(), Screen::power_off_failed );

    flow_.on_mode( Mode::normal, now + 2s );
    EXPECT_EQ( flow_.screen(), Screen::power_off_failed );
    EXPECT_EQ( flow_.deadline(), now + 5s );

    flow_.on_deadline( now + 5s );
    EXPECT_EQ( flow_.screen(), Screen::live );
}

// Mode changes

TEST_F( UiFlowLiveTest, ChargingDropsTheBand )
{
    flow_.on_tare_started( now );
    flow_.on_mode( Mode::charging, now + 100ms );

    EXPECT_EQ( flow_.screen(), Screen::charging );
    EXPECT_EQ( flow_.band().view(), std::nullopt );
}

TEST_F( UiFlowLiveTest, ChargingReplacesTheHoldScreen )
{
    flow_.on_action( Action::hold_started, now );
    flow_.on_mode( Mode::charging, now + 500ms );

    EXPECT_EQ( flow_.screen(), Screen::charging );
}

TEST_F( UiFlowLiveTest, UnpluggedGoesLive )
{
    flow_.on_mode( Mode::charging, now );
    flow_.on_mode( Mode::normal, now + 1s );

    EXPECT_EQ( flow_.screen(), Screen::live );
}

TEST_F( UiFlowLiveTest, UpdatingShowsFromCharging )
{
    flow_.on_mode( Mode::charging, now );
    flow_.on_mode( Mode::updating, now + 1s );

    EXPECT_EQ( flow_.screen(), Screen::updating );
}

// Firmware update

TEST_F( UiFlowLiveTest, FinishedUpdateRestarts )
{
    flow_.on_mode( Mode::updating, now );
    flow_.on_update_finished( true, now + 10s );

    EXPECT_EQ( flow_.screen(), Screen::update_restarting );
    EXPECT_EQ( flow_.deadline(), std::nullopt );
}

TEST_F( UiFlowLiveTest, FailedUpdateShowsForThreeSeconds )
{
    flow_.on_mode( Mode::updating, now );
    flow_.on_update_finished( false, now + 10s );
    flow_.on_mode( Mode::normal, now + 10s );
    EXPECT_EQ( flow_.screen(), Screen::update_failed );
    EXPECT_EQ( flow_.deadline(), now + 13s );

    flow_.on_deadline( now + 13s );
    EXPECT_EQ( flow_.screen(), Screen::live );
}

TEST_F( UiFlowLiveTest, FailedUpdateGoesBackToCharging )
{
    flow_.on_mode( Mode::updating, now );
    flow_.on_update_finished( false, now + 10s );
    flow_.on_mode( Mode::charging, now + 10s );

    flow_.on_deadline( now + 13s );
    EXPECT_EQ( flow_.screen(), Screen::charging );
}

// The band

TEST_F( UiFlowLiveTest, DeadlineIncludesTheBands )
{
    flow_.on_tare_started( now );
    EXPECT_EQ( flow_.deadline(), now + 500ms );

    flow_.on_deadline( now + 500ms );

    const auto view = flow_.band().view();
    ASSERT_NE( view, std::nullopt );
    EXPECT_EQ( view->text, BandText::hold_still );
}

} // namespace
