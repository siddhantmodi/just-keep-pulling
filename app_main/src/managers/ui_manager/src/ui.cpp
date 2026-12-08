/**
 * @file ui.cpp
 * @brief What each event does to the display.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "ui.hpp"

#include "screens.hpp"

#include <algorithm>

namespace ui_manager
{

using ui_model::Screen;

Ui::Ui() noexcept = default;

Ui::~Ui()
{
    if( blink_ != nullptr ) {
        lv_timer_delete( blink_ );
    }
}

void Ui::start()
{
    blink_ = lv_timer_create( on_blink, blink_half_period_ms, this );
    lv_timer_pause( blink_ );
    screens::intro( replace_screen() );
    shown_ = Screen::intro;
}

void Ui::on_mode( device_model::Mode mode, std::chrono::milliseconds now )
{
    flow_.on_mode( mode, now );
    show( now );
}

void Ui::on_action( device_model::Action action, std::chrono::milliseconds now )
{
    flow_.on_action( action, now );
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
        switch( screen ) {
        case Screen::live:
            live_.emplace( replace_screen() );
            live_->set_value( kg_ );
            live_->set_peak( peak_kg_ );
            band_shown_.reset();
            break;
        case Screen::charging:
            charging_.emplace( replace_screen() );
            charging_->set_percent( battery_.charged ? 100 : battery_.percent );
            break;
        default:
            return; // not drawn yet: the last screen stays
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

lv_obj_t *Ui::replace_screen()
{
    lv_obj_t *const previous = lv_screen_active();
    lv_obj_t *const screen = lv_obj_create( nullptr );
    lv_screen_load( screen );
    live_.reset();
    charging_.reset();
    lv_obj_delete( previous );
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

    return nullptr;
}

} // namespace ui_manager
