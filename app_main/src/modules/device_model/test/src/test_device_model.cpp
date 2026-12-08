/**
 * @file test_device_model.cpp
 * @brief Unit tests for the device's mode and the gestures' actions (UI spec:
 *        Boot, Button gestures, Charging, Firmware update, Auto-off).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "device_model.hpp"

#include <chrono>
#include <gtest/gtest.h>
#include <optional>

using device_model::Action;
using device_model::Device;
using device_model::Mode;
using gesture::Gesture;
using namespace std::chrono_literals;

namespace
{

// The UI spec's load cell settling time, the intro's length.
constexpr device_model::Timing spec_timing{ .settle = 1200ms };

class DeviceModelTest : public ::testing::Test
{
protected:
    Device device_{ spec_timing };
};

class DeviceModelNormalTest : public DeviceModelTest
{
protected:
    void SetUp() override
    {
        device_.start( 0ms );
        ASSERT_EQ( device_.on_deadline( 1200ms ), Action::tare );
        device_.on_tare_started();
        ASSERT_EQ( device_.on_tare_finished( true ), std::nullopt );
        ASSERT_EQ( device_.mode(), Mode::normal );
    }
};

// Boot

TEST_F( DeviceModelTest, StartsBooting )
{
    device_.start( 0ms );

    EXPECT_EQ( device_.mode(), Mode::booting );
    EXPECT_EQ( device_.deadline(), 1200ms );
}

TEST_F( DeviceModelTest, SettlesIntoNormalWithATare )
{
    device_.start( 0ms );

    EXPECT_EQ( device_.on_deadline( 1200ms ), Action::tare );
    EXPECT_EQ( device_.mode(), Mode::normal );
    EXPECT_EQ( device_.deadline(), std::nullopt );
}

TEST_F( DeviceModelTest, SettlesIntoChargingOnUsb )
{
    device_.start( 0ms );
    EXPECT_EQ( device_.on_usb( true ), std::nullopt );
    EXPECT_EQ( device_.mode(), Mode::booting );

    EXPECT_EQ( device_.on_deadline( 1200ms ), std::nullopt );
    EXPECT_EQ( device_.mode(), Mode::charging );
}

TEST_F( DeviceModelTest, GesturesAreIgnoredWhileBooting )
{
    device_.start( 0ms );

    EXPECT_EQ( device_.on_gesture( Gesture::single ), std::nullopt );
    EXPECT_EQ( device_.on_gesture( Gesture::long_started ), std::nullopt );
}

// Gestures

TEST_F( DeviceModelNormalTest, SinglePressTares )
{
    EXPECT_EQ( device_.on_gesture( Gesture::single ), Action::tare );
}

TEST_F( DeviceModelNormalTest, DoublePressTogglesTheUnit )
{
    EXPECT_EQ( device_.on_gesture( Gesture::double_press ), Action::toggle_unit );
}

TEST_F( DeviceModelNormalTest, LongPressStartsTheHold )
{
    EXPECT_EQ( device_.on_gesture( Gesture::long_started ), Action::hold_started );
}

TEST_F( DeviceModelNormalTest, ReleasingCancelsTheHold )
{
    ASSERT_EQ( device_.on_gesture( Gesture::long_started ), Action::hold_started );

    EXPECT_EQ( device_.on_gesture( Gesture::long_cancelled ), Action::hold_cancelled );
}

TEST_F( DeviceModelNormalTest, CompletedLongPressPowersOff )
{
    ASSERT_EQ( device_.on_gesture( Gesture::long_started ), Action::hold_started );

    EXPECT_EQ( device_.on_gesture( Gesture::long_completed ), Action::power_off );
}

TEST_F( DeviceModelNormalTest, GesturesAreIgnoredWhilePoweringOff )
{
    device_.on_powering_off();

    EXPECT_EQ( device_.mode(), Mode::powering_off );
    EXPECT_EQ( device_.on_gesture( Gesture::single ), std::nullopt );
    EXPECT_EQ( device_.on_gesture( Gesture::long_started ), std::nullopt );
}

TEST_F( DeviceModelNormalTest, AStoppedPowerOffGoesBackToNormal )
{
    device_.on_powering_off();
    device_.on_power_on();

    EXPECT_EQ( device_.mode(), Mode::normal );
    EXPECT_EQ( device_.on_gesture( Gesture::single ), Action::tare );
}

TEST_F( DeviceModelNormalTest, AStoppedPowerOffGoesBackToChargingOnUsb )
{
    device_.on_powering_off();
    ASSERT_EQ( device_.on_usb( true ), std::nullopt );
    device_.on_power_on();

    EXPECT_EQ( device_.mode(), Mode::charging );
}

TEST_F( DeviceModelNormalTest, AStoppedAutoOffTakesGesturesAgain )
{
    device_.on_auto_off_warning();
    device_.on_powering_off();
    device_.on_power_on();

    EXPECT_EQ( device_.on_gesture( Gesture::single ), Action::tare );
}

TEST_F( DeviceModelNormalTest, PowerOnOnlyEndsPoweringOff )
{
    device_.on_update_started();
    device_.on_power_on();

    EXPECT_EQ( device_.mode(), Mode::updating );
}

// Ignored gestures

TEST_F( DeviceModelNormalTest, GesturesAreIgnoredWhileCharging )
{
    ASSERT_EQ( device_.on_usb( true ), std::nullopt );

    EXPECT_EQ( device_.on_gesture( Gesture::single ), std::nullopt );
    EXPECT_EQ( device_.on_gesture( Gesture::double_press ), std::nullopt );
    EXPECT_EQ( device_.on_gesture( Gesture::long_started ), std::nullopt );
}

TEST_F( DeviceModelNormalTest, GesturesAreIgnoredWhileCalibrating )
{
    device_.on_calibrating( true );

    EXPECT_EQ( device_.on_gesture( Gesture::single ), std::nullopt );
    EXPECT_EQ( device_.on_gesture( Gesture::double_press ), std::nullopt );
    EXPECT_EQ( device_.on_gesture( Gesture::long_started ), std::nullopt );
}

TEST_F( DeviceModelNormalTest, GesturesAreIgnoredDuringAnUpdate )
{
    device_.on_update_started();

    EXPECT_EQ( device_.on_gesture( Gesture::single ), std::nullopt );
    EXPECT_EQ( device_.on_gesture( Gesture::long_started ), std::nullopt );
}

TEST_F( DeviceModelNormalTest, CompletionOfAnIgnoredLongPressIsIgnored )
{
    device_.on_calibrating( true );
    ASSERT_EQ( device_.on_gesture( Gesture::long_started ), std::nullopt );
    device_.on_calibrating( false );

    EXPECT_EQ( device_.on_gesture( Gesture::long_completed ), std::nullopt );
}

// Gestures during a tare

TEST_F( DeviceModelNormalTest, SinglePressDuringATareIsIgnored )
{
    device_.on_tare_started();

    EXPECT_EQ( device_.on_gesture( Gesture::single ), std::nullopt );
    EXPECT_EQ( device_.on_tare_finished( true ), std::nullopt );
}

TEST_F( DeviceModelNormalTest, DoublePressWaitsForTheTare )
{
    device_.on_tare_started();
    EXPECT_EQ( device_.on_gesture( Gesture::double_press ), std::nullopt );

    EXPECT_EQ( device_.on_tare_finished( true ), Action::toggle_unit );
}

TEST_F( DeviceModelNormalTest, LongPressWaitsForTheTare )
{
    device_.on_tare_started();
    EXPECT_EQ( device_.on_gesture( Gesture::long_started ), std::nullopt );

    EXPECT_EQ( device_.on_tare_finished( true ), Action::hold_started );
    EXPECT_EQ( device_.on_gesture( Gesture::long_completed ), Action::power_off );
}

TEST_F( DeviceModelNormalTest, LongPressReleasedDuringTheTareIsDropped )
{
    device_.on_tare_started();
    ASSERT_EQ( device_.on_gesture( Gesture::long_started ), std::nullopt );
    ASSERT_EQ( device_.on_gesture( Gesture::long_cancelled ), std::nullopt );

    EXPECT_EQ( device_.on_tare_finished( true ), std::nullopt );
}

TEST_F( DeviceModelNormalTest, GesturesActOnceTheTareFinishes )
{
    device_.on_tare_started();
    ASSERT_EQ( device_.on_tare_finished( true ), std::nullopt );

    EXPECT_EQ( device_.on_gesture( Gesture::single ), Action::tare );
}

// The auto-off warning

TEST_F( DeviceModelNormalTest, PressDuringTheWarningIsConsumed )
{
    device_.on_auto_off_warning();

    EXPECT_EQ( device_.on_gesture( Gesture::single ), std::nullopt );
}

TEST_F( DeviceModelNormalTest, LongPressDuringTheWarningIsConsumed )
{
    device_.on_auto_off_warning();
    ASSERT_EQ( device_.on_gesture( Gesture::long_started ), std::nullopt );
    device_.on_power_on();

    EXPECT_EQ( device_.on_gesture( Gesture::long_completed ), std::nullopt );
}

TEST_F( DeviceModelNormalTest, PowerOnEndsTheWarning )
{
    device_.on_auto_off_warning();
    device_.on_power_on();

    EXPECT_EQ( device_.on_gesture( Gesture::single ), Action::tare );
}

// USB

TEST_F( DeviceModelNormalTest, PluggingInCharges )
{
    EXPECT_EQ( device_.on_usb( true ), std::nullopt );
    EXPECT_EQ( device_.mode(), Mode::charging );
}

TEST_F( DeviceModelNormalTest, PluggingInCancelsTheHold )
{
    ASSERT_EQ( device_.on_gesture( Gesture::long_started ), Action::hold_started );

    EXPECT_EQ( device_.on_usb( true ), Action::hold_cancelled );
    EXPECT_EQ( device_.on_gesture( Gesture::long_completed ), std::nullopt );
}

TEST_F( DeviceModelNormalTest, UnpluggingAfterATareKeepsTheZero )
{
    ASSERT_EQ( device_.on_usb( true ), std::nullopt );

    EXPECT_EQ( device_.on_usb( false ), std::nullopt );
    EXPECT_EQ( device_.mode(), Mode::normal );
}

TEST_F( DeviceModelNormalTest, AFailedTareKeepsTheEarlierZero )
{
    device_.on_tare_started();
    ASSERT_EQ( device_.on_tare_finished( false ), std::nullopt );
    ASSERT_EQ( device_.on_usb( true ), std::nullopt );

    EXPECT_EQ( device_.on_usb( false ), std::nullopt );
}

TEST_F( DeviceModelTest, UnpluggingAfterABootOnUsbTares )
{
    device_.start( 0ms );
    ASSERT_EQ( device_.on_usb( true ), std::nullopt );
    ASSERT_EQ( device_.on_deadline( 1200ms ), std::nullopt );

    EXPECT_EQ( device_.on_usb( false ), Action::tare );
    EXPECT_EQ( device_.mode(), Mode::normal );
}

TEST_F( DeviceModelTest, AFailedBootTareLeavesTheUnplugTare )
{
    device_.start( 0ms );
    ASSERT_EQ( device_.on_deadline( 1200ms ), Action::tare );
    device_.on_tare_started();
    ASSERT_EQ( device_.on_tare_finished( false ), std::nullopt );
    ASSERT_EQ( device_.on_usb( true ), std::nullopt );

    EXPECT_EQ( device_.on_usb( false ), Action::tare );
}

TEST_F( DeviceModelTest, ATareWhileChargingKeepsTheZero )
{
    device_.start( 0ms );
    ASSERT_EQ( device_.on_usb( true ), std::nullopt );
    ASSERT_EQ( device_.on_deadline( 1200ms ), std::nullopt );
    device_.on_tare_started();
    ASSERT_EQ( device_.on_tare_finished( true ), std::nullopt );

    EXPECT_EQ( device_.on_usb( false ), std::nullopt );
}

// Firmware update

TEST_F( DeviceModelNormalTest, UpdateWhileCharging )
{
    ASSERT_EQ( device_.on_usb( true ), std::nullopt );
    device_.on_update_started();

    EXPECT_EQ( device_.mode(), Mode::updating );
}

TEST_F( DeviceModelNormalTest, UsbChangesKeepUpdating )
{
    device_.on_update_started();

    EXPECT_EQ( device_.on_usb( true ), std::nullopt );
    EXPECT_EQ( device_.on_usb( false ), std::nullopt );
    EXPECT_EQ( device_.mode(), Mode::updating );
}

TEST_F( DeviceModelNormalTest, FinishedUpdateKeepsUpdatingUntilTheRestart )
{
    device_.on_update_started();
    device_.on_update_finished( true );

    EXPECT_EQ( device_.mode(), Mode::updating );
}

TEST_F( DeviceModelNormalTest, FailedUpdateGoesBackToNormal )
{
    device_.on_update_started();
    device_.on_update_finished( false );

    EXPECT_EQ( device_.mode(), Mode::normal );
}

TEST_F( DeviceModelNormalTest, FailedUpdateGoesBackToChargingOnUsb )
{
    device_.on_update_started();
    ASSERT_EQ( device_.on_usb( true ), std::nullopt );
    device_.on_update_finished( false );

    EXPECT_EQ( device_.mode(), Mode::charging );
}

} // namespace
