/**
 * @file test_screens.cpp
 * @brief The screens against their golden renders in screens/, checked by eye against ui/screens.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "live_screen.hpp"
#include "screens.hpp"
#include "screenshot.hpp"
#include "ui_status.hpp"
#include "unit_splash_screen.hpp"
#include "updating_screen.hpp"

#include <chrono>
#include <cstdint>
#include <gtest/gtest.h>
#include <optional>

using number_format::Unit;
using namespace std::chrono_literals;
using ui_model::BandText;

namespace
{

using Screens = Screenshot;

class LiveScreens : public Screenshot
{
protected:
    void SetUp() override
    {
        Screenshot::SetUp();
        live_.emplace( screen() );
        status( true, 72 );
    }

    void status( bool connected, std::uint8_t percent )
    {
        live_->status().set( ui_model::status( { .connected = connected, .percent = percent, .external_power = false, .charged = false } ) );
    }

    std::optional<ui_manager::LiveScreen> live_;
};

TEST_F( Screens, Intro )
{
    ui_manager::screens::intro( screen(), "1.4.0" );
    EXPECT_TRUE( matches( "01_intro" ) );
}

TEST_F( Screens, PowerOffHold )
{
    ui_manager::screens::power_off_hold( screen(), 2s );
    advance( 1200ms );
    EXPECT_TRUE( matches( "11_power_off_hold" ) );
}

TEST_F( Screens, Gg )
{
    ui_manager::screens::gg( screen() );
    EXPECT_TRUE( matches( "12_gg" ) );
}

TEST_F( Screens, Off )
{
    ui_manager::screens::off( screen() );
    EXPECT_TRUE( matches( "13_off" ) );
}

TEST_F( Screens, BatteryLow )
{
    ui_manager::screens::battery_low( screen() );
    EXPECT_TRUE( matches( "14_battery_low" ) );
}

TEST_F( Screens, UnitSplash )
{
    ui_manager::UnitSplashScreen const splash{ screen(), Unit::lb };
    EXPECT_TRUE( matches( "unit_change_lb" ) );
}

TEST_F( Screens, Updating )
{
    ui_manager::UpdatingScreen updating{ screen() };
    updating.status().set( ui_model::status( { .connected = true, .percent = 72, .external_power = false, .charged = false } ) );
    updating.set_percent( 42 );
    EXPECT_TRUE( matches( "19_updating" ) );
}

TEST_F( Screens, UpdatingWhileCharging )
{
    ui_manager::UpdatingScreen updating{ screen() };
    updating.status().set( ui_model::status( { .connected = true, .percent = 72, .external_power = true, .charged = false } ) );
    updating.set_percent( 81 );
    EXPECT_TRUE( matches( "20_updating_charging" ) );
}

TEST_F( LiveScreens, Live )
{
    live_->set_value( 42.3F );
    live_->set_peak( 58.6F );
    EXPECT_TRUE( matches( "02_live" ) );
}

TEST_F( LiveScreens, PoundsWithBluetoothBlinkingOff )
{
    status( false, 100 );
    live_->status().blink( false );
    live_->set_unit( Unit::lb );
    live_->set_value( 150.0F );
    live_->set_peak( 150.0F );
    EXPECT_TRUE( matches( "03_live_lb_bt_blink" ) );
}

TEST_F( LiveScreens, Taring )
{
    live_->set_value( 0.4F );
    live_->show_band( BandText::taring );
    live_->set_band_bar( 0.85F );
    EXPECT_TRUE( matches( "04_taring" ) );
}

TEST_F( LiveScreens, TaringHoldStill )
{
    live_->set_value( 3.8F );
    live_->show_band( BandText::hold_still );
    live_->set_band_bar( 0.45F );
    EXPECT_TRUE( matches( "05_taring_hold_still" ) );
}

TEST_F( LiveScreens, Tared )
{
    live_->show_band( BandText::zeroed );
    EXPECT_TRUE( matches( "06_tared" ) );
}

TEST_F( LiveScreens, TareNotSteady )
{
    live_->set_value( 4.6F );
    live_->show_band( BandText::not_steady );
    EXPECT_TRUE( matches( "07_tare_not_steady" ) );
}

TEST_F( LiveScreens, Calibrating )
{
    live_->set_value( 20.1F );
    live_->show_band( BandText::calibrating );
    live_->set_band_bar( 0.55F );
    EXPECT_TRUE( matches( "08_calibrating" ) );
}

TEST_F( LiveScreens, AutoOffWarning )
{
    live_->show_band( BandText::turning_off );
    live_->set_band_bar( 0.4F );
    EXPECT_TRUE( matches( "10_auto_off_warning" ) );
}

TEST_F( LiveScreens, OverRange )
{
    live_->set_value( 150.1F );
    live_->set_peak( 150.0F );
    EXPECT_TRUE( matches( "15_over_range" ) );
}

TEST_F( LiveScreens, NegativeDrift )
{
    live_->set_value( -0.3F );
    EXPECT_TRUE( matches( "16_negative_drift" ) );
}

TEST_F( LiveScreens, HiddenBandShowsThePeak )
{
    live_->set_value( 42.3F );
    live_->set_peak( 58.6F );
    live_->show_band( BandText::taring );
    live_->set_band_bar( 0.85F );
    live_->hide_band();
    EXPECT_TRUE( matches( "02_live" ) );
}

} // namespace
