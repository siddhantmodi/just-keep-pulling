/**
 * @file ui_flow.cpp
 * @brief Which screen shows.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "ui_flow.hpp"

#include <algorithm>

namespace ui_model
{

using device_model::Action;
using device_model::Mode;
using number_format::Unit;

Flow::Flow( FlowTiming timing, BandTiming band ) noexcept
    : timing_{ timing }
    , band_{ band }
{
}

void Flow::after_update() noexcept
{
    after_update_ = true;
}

void Flow::set_unit( Unit unit ) noexcept
{
    unit_ = unit;
}

void Flow::on_mode( Mode mode, std::chrono::milliseconds now ) noexcept
{
    if( mode == mode_ ) {
        return;
    }

    mode_ = mode;
    if( mode == Mode::powering_off ) {
        return; // on_power_off() or on_battery_low() shows it
    }

    switch( screen_ ) {
    case Screen::intro:
        show( after_update_ ? Screen::update_complete : mode_screen(), now );
        return;
    case Screen::update_complete:
    case Screen::update_failed:
    case Screen::update_restarting:
    case Screen::power_off_failed:
        return; // their own deadline, or the end
    default:
        show( mode_screen(), now ); // from gg, battery_low or off: the power-off stopped
        return;
    }
}

void Flow::on_action( Action action, std::chrono::milliseconds now ) noexcept
{
    auto const live = screen_ == Screen::live || screen_ == Screen::unit_splash;
    switch( action ) {
    case Action::toggle_unit:
        if( live ) {
            unit_ = unit_ == Unit::kg ? Unit::lb : Unit::kg;
            show( Screen::unit_splash, now );
        }

        return;
    case Action::hold_started:
        if( live ) {
            show( Screen::power_off_hold, now );
        }

        return;
    case Action::hold_cancelled:
        if( screen_ == Screen::power_off_hold ) {
            show( mode_screen(), now );
        }

        return;
    default:
        return;
    }
}

void Flow::on_power_off( std::chrono::milliseconds now ) noexcept
{
    show( Screen::gg, now );
}

void Flow::on_battery_low( std::chrono::milliseconds now ) noexcept
{
    show( Screen::battery_low, now );
}

void Flow::on_power_off_failed( std::chrono::milliseconds now ) noexcept
{
    show( Screen::power_off_failed, now );
}

void Flow::on_update_finished( bool ok, std::chrono::milliseconds now ) noexcept
{
    if( screen_ == Screen::updating ) {
        show( ok ? Screen::update_restarting : Screen::update_failed, now );
    }
}

void Flow::on_tare_started( std::chrono::milliseconds now ) noexcept
{
    band_.on_tare_started( now );
}

void Flow::on_tare_finished( bool tared, std::chrono::milliseconds now ) noexcept
{
    band_.on_tare_finished( tared, now );
}

void Flow::on_calibration_started( std::chrono::milliseconds now ) noexcept
{
    band_.on_calibration_started( now );
}

void Flow::on_calibration_finished( std::chrono::milliseconds now ) noexcept
{
    band_.on_calibration_finished( now );
}

void Flow::on_auto_off_warning( std::chrono::milliseconds now ) noexcept
{
    band_.on_auto_off_warning( now );
}

void Flow::on_auto_off_cancelled() noexcept
{
    band_.on_auto_off_cancelled();
}

void Flow::on_deadline( std::chrono::milliseconds now ) noexcept
{
    band_.on_deadline( now );
    if( !deadline_ || now < *deadline_ ) {
        return;
    }

    deadline_.reset();
    switch( screen_ ) {
    case Screen::gg:
    case Screen::battery_low:
        show( Screen::off, now );
        return;
    default:
        show( mode_screen(), now );
        return;
    }
}

std::optional<std::chrono::milliseconds> Flow::deadline() const noexcept
{
    auto const band = band_.deadline();
    if( !deadline_ || !band ) {
        return deadline_ ? deadline_ : band;
    }

    return std::min( *deadline_, *band );
}

Screen Flow::screen() const noexcept
{
    return screen_;
}

const Band &Flow::band() const noexcept
{
    return band_;
}

Unit Flow::unit() const noexcept
{
    return unit_;
}

Screen Flow::mode_screen() const noexcept
{
    switch( mode_ ) {
    case Mode::booting:
        return Screen::intro;
    case Mode::charging:
        return Screen::charging;
    case Mode::updating:
        return Screen::updating;
    default:
        return Screen::live;
    }
}

void Flow::show( Screen screen, std::chrono::milliseconds now ) noexcept
{
    screen_ = screen;
    switch( screen ) {
    case Screen::update_complete:
        deadline_ = now + timing_.update_complete;
        return;
    case Screen::unit_splash:
        band_.clear();
        deadline_ = now + timing_.unit_splash;
        return;
    case Screen::charging:
        band_.clear();
        deadline_.reset();
        return;
    case Screen::gg:
        band_.clear();
        deadline_ = now + timing_.gg;
        return;
    case Screen::battery_low:
        band_.clear();
        deadline_ = now + timing_.battery_low;
        return;
    case Screen::update_failed:
        deadline_ = now + timing_.update_failed;
        return;
    case Screen::power_off_failed:
        deadline_ = now + timing_.power_off_failed;
        return;
    default:
        deadline_.reset();
        return;
    }
}

} // namespace ui_model
