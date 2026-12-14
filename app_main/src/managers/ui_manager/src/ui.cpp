/**
 * @file ui.cpp
 * @brief What each event does to the display.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "ui.hpp"

#include "screens.hpp"

#include <zephyr/logging/log.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <fw/error.hpp>
#include <fw/settings.hpp>

LOG_MODULE_REGISTER( ui_manager, CONFIG_APP_UI_MANAGER_LOG_LEVEL );

namespace ui_manager
{

using number_format::Unit;
using ui_model::Screen;

Ui::Ui( const char *version ) noexcept
    : version_{ version }
{
}

Ui::~Ui()
{
    if( blink_ != nullptr ) {
        lv_timer_delete( blink_ );
    }
}

void Ui::start( bool after_update )
{
    if( after_update ) {
        flow_.after_update();
    }

    if( auto const lb = fw::settings::load<std::uint8_t>( unit_key ); lb && *lb == 1 ) {
        flow_.set_unit( Unit::lb );
    }

    blink_ = lv_timer_create( on_blink, blink_half_period_ms, this );
    lv_timer_pause( blink_ );
    screens::intro( replace_screen( LV_SCREEN_LOAD_ANIM_NONE ), version_ );
    shown_ = Screen::intro;
}

void Ui::on_mode( device_model::Mode mode, std::chrono::milliseconds now )
{
    flow_.on_mode( mode, now );
    show( now );
}

void Ui::on_action( device_model::Action action, std::chrono::milliseconds now )
{
    auto const unit = flow_.unit();
    flow_.on_action( action, now );
    if( flow_.unit() != unit ) {
        save_unit();
        if( splash_ ) {
            splash_->set_unit( flow_.unit() );
        }
    }

    show( now );
}

void Ui::on_ble( bool connected )
{
    connected_ = connected;
    show_status();
}

void Ui::on_battery( Battery battery )
{
    battery_ = battery;
    if( charging_ ) {
        charging_->set_percent( battery.charged ? 100 : battery.percent );
    }

    show_status();
}

void Ui::on_calibrating( bool measuring, std::chrono::milliseconds now )
{
    if( measuring == calibrating_ ) {
        return;
    }

    calibrating_ = measuring;
    if( measuring ) {
        flow_.on_calibration_started( now );
    } else {
        flow_.on_calibration_finished( now );
    }

    show( now );
}

void Ui::on_tare_started( std::chrono::milliseconds now )
{
    flow_.on_tare_started( now );
    show( now );
}

void Ui::on_tare_finished( bool tared, std::chrono::milliseconds now )
{
    flow_.on_tare_finished( tared, now );
    show( now );
}

void Ui::on_auto_off_warning( std::chrono::milliseconds now )
{
    flow_.on_auto_off_warning( now );
    show( now );
}

void Ui::on_auto_off_cancelled( std::chrono::milliseconds now )
{
    flow_.on_auto_off_cancelled();
    show( now );
}

void Ui::on_power_off( std::chrono::milliseconds now )
{
    flow_.on_power_off( now );
    show( now );
}

void Ui::on_battery_low( std::chrono::milliseconds now )
{
    flow_.on_battery_low( now );
    show( now );
}

void Ui::on_power_off_failed( std::chrono::milliseconds now )
{
    flow_.on_power_off_failed( now );
    show( now );
}

void Ui::on_update_progress( std::uint8_t percent )
{
    update_percent_ = percent;
    if( updating_ ) {
        updating_->set_percent( percent );
    }
}

void Ui::on_update_finished( bool ok, std::chrono::milliseconds now )
{
    update_percent_ = 0;
    flow_.on_update_finished( ok, now );
    show( now );
}

void Ui::on_force( float kg, float peak_kg )
{
    auto const shown_peak_kg = peak_kg_;
    kg_ = kg;
    peak_kg_ = peak_kg;
    if( !live_ ) {
        return;
    }

    live_->set_value( kg );
    if( peak_kg < shown_peak_kg ) {
        live_->count_peak_to( peak_kg );
    } else if( peak_kg > shown_peak_kg ) {
        live_->set_peak( peak_kg );
    }
}

void Ui::on_deadline( std::chrono::milliseconds now )
{
    if( auto const due = flow_.deadline(); due && now >= *due ) {
        flow_.on_deadline( now );
        show( now );
    }
}

std::optional<std::chrono::milliseconds> Ui::deadline() const noexcept
{
    return flow_.deadline();
}

void Ui::on_blink( lv_timer_t *timer )
{
    auto *const ui = static_cast<Ui *>( lv_timer_get_user_data( timer ) );
    ui->blink_on_ = !ui->blink_on_;
    if( auto *const bar = ui->status_bar() ) {
        bar->blink( ui->blink_on_ );
    }
}

void Ui::show( std::chrono::milliseconds now )
{
    auto const screen = flow_.screen();
    if( screen != shown_ ) {
        // The unit splash pushes in, then back out to the live screen.
        auto const push = screen == Screen::unit_splash || ( screen == Screen::live && shown_ == Screen::unit_splash );
        auto const anim = push ? LV_SCREEN_LOAD_ANIM_MOVE_LEFT : LV_SCREEN_LOAD_ANIM_NONE;
        switch( screen ) {
        case Screen::intro:
            screens::intro( replace_screen( anim ), version_ );
            break;
        case Screen::update_complete:
        {
            std::array<char, 40> firmware{};
            std::snprintf( firmware.data(), firmware.size(), "firmware v%s", version_ );
            message_.emplace( replace_screen( anim ), "update complete", firmware.data() );
            break;
        }
        case Screen::live:
            live_.emplace( replace_screen( anim ) );
            live_->set_unit( flow_.unit() );
            live_->set_value( kg_ );
            live_->set_peak( peak_kg_ );
            band_shown_.reset();
            break;
        case Screen::charging:
            charging_.emplace( replace_screen( anim ) );
            charging_->set_percent( battery_.charged ? 100 : battery_.percent );
            break;
        case Screen::unit_splash:
            splash_.emplace( replace_screen( anim ), flow_.unit() );
            break;
        case Screen::power_off_hold:
            screens::power_off_hold( replace_screen( anim ), hold_fill );
            break;
        case Screen::gg:
            screens::gg( replace_screen( anim ) );
            break;
        case Screen::off:
            screens::off( replace_screen( anim ) );
            break;
        case Screen::battery_low:
            screens::battery_low( replace_screen( anim ) );
            break;
        case Screen::power_off_failed:
            message_.emplace( replace_screen( anim ), "power off failed", "hold 10 s to reset" );
            break;
        case Screen::updating:
            updating_.emplace( replace_screen( anim ) );
            updating_->set_percent( update_percent_ );
            break;
        case Screen::update_restarting:
            message_.emplace( replace_screen( anim ), "restarting", "one moment" );
            break;
        case Screen::update_failed:
            message_.emplace( replace_screen( anim ), "update failed", "still old firmware" );
            break;
        }

        shown_ = screen;
        show_status();
    }

    show_band( now );
}

void Ui::show_band( std::chrono::milliseconds now )
{
    auto const view = flow_.band().view();
    if( !live_ || view == band_shown_ ) {
        return;
    }

    if( !view ) {
        live_->slide_band_out();
        band_shown_.reset();
        return;
    }

    if( !band_shown_ ) {
        live_->slide_band_in( view->text );
    } else if( view->text != band_shown_->text ) {
        live_->set_band_text( view->text );
    }

    if( !band_shown_ || view->bar != band_shown_->bar ) {
        if( auto const bar = view->bar ) {
            auto const to = bar->motion == ui_model::BandBar::Motion::grows ? 1.0F : 0.0F;
            auto const left = std::max( bar->started_at + bar->length - now, std::chrono::milliseconds{ 0 } );
            live_->run_band_bar( ui_model::bar_fraction( *bar, now ), to, left );
        } else {
            live_->set_band_bar( std::nullopt );
        }
    }

    band_shown_ = view;
}

void Ui::show_status()
{
    auto const status = ui_model::status(
        { .connected = connected_, .percent = battery_.percent, .external_power = battery_.external_power, .charged = battery_.charged } );
    auto const blinks = status.bluetooth_blinks || status.battery_blinks;
    if( blinks ) {
        lv_timer_resume( blink_ );
    } else {
        lv_timer_pause( blink_ );
        blink_on_ = true;
    }

    if( auto *const bar = status_bar() ) {
        bar->set( status );
        bar->blink( blink_on_ );
    }
}

void Ui::save_unit() const
{
    std::uint8_t const lb = flow_.unit() == Unit::lb ? 1 : 0;
    if( auto ret = fw::settings::save( unit_key, lb ); !ret ) {
        LOG_ERR( "unit save failed: %d", fw::err::to_zephyr( ret.error() ) );
    }
}

lv_obj_t *Ui::replace_screen( lv_screen_load_anim_t anim )
{
    lv_obj_t *const screen = lv_obj_create( nullptr );
    // LVGL deletes the previous screen once it's out, or at once if a push is cut short.
    lv_screen_load_anim( screen, anim, anim == LV_SCREEN_LOAD_ANIM_NONE ? 0 : unit_push_ms, 0, true );
    live_.reset();
    charging_.reset();
    splash_.reset();
    message_.reset();
    updating_.reset();
    return screen;
}

StatusBar *Ui::status_bar() noexcept
{
    if( live_ ) {
        return &live_->status();
    }

    if( charging_ ) {
        return &charging_->status();
    }

    if( message_ ) {
        return &message_->status();
    }

    if( updating_ ) {
        return &updating_->status();
    }

    return nullptr;
}

} // namespace ui_manager
