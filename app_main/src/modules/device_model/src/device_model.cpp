/**
 * @file device_model.cpp
 * @brief The device's mode, and what the button's gestures do.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "device_model.hpp"

namespace device_model
{

using gesture::Gesture;

Device::Device( Timing timing ) noexcept
    : timing_{ timing }
{
}

void Device::start( std::chrono::milliseconds now ) noexcept
{
    mode_ = Mode::booting;
    deadline_ = now + timing_.settle;
}

std::optional<Action> Device::on_gesture( Gesture gesture ) noexcept
{
    if( gesture == Gesture::long_cancelled || gesture == Gesture::long_completed ) {
        if( waiting_ == Gesture::long_started ) {
            if( gesture == Gesture::long_completed ) {
                waiting_ = gesture;
            } else {
                waiting_.reset();
            }

            return std::nullopt;
        }

        if( !holding_ ) {
            return std::nullopt;
        }

        holding_ = false;
        return gesture == Gesture::long_completed ? Action::power_off : Action::hold_cancelled;
    }

    if( !accepts_gestures() ) {
        return std::nullopt;
    }

    if( taring_ ) {
        if( gesture != Gesture::single ) {
            waiting_ = gesture;
        }

        return std::nullopt;
    }

    return act( gesture );
}

std::optional<Action> Device::on_usb( bool present ) noexcept
{
    usb_ = present;
    if( mode_ == Mode::normal && present ) {
        mode_ = Mode::charging;
        auto const held = holding_;
        drop_gestures();
        return held ? std::optional{ Action::hold_cancelled } : std::nullopt;
    }

    if( mode_ == Mode::charging && !present ) {
        mode_ = Mode::normal;
        return zeroed_ ? std::nullopt : std::optional{ Action::tare };
    }

    return std::nullopt;
}

void Device::on_tare_started() noexcept
{
    taring_ = true;
}

std::optional<Action> Device::on_tare_finished( bool tared ) noexcept
{
    taring_ = false;
    zeroed_ = zeroed_ || tared;
    auto const waiting = waiting_;
    waiting_.reset();
    if( !waiting ) {
        return std::nullopt;
    }

    if( *waiting == Gesture::long_completed ) {
        return Action::power_off;
    }

    return accepts_gestures() ? act( *waiting ) : std::nullopt;
}

void Device::on_calibrating( bool active ) noexcept
{
    calibrating_ = active;
}

void Device::on_auto_off_warning() noexcept
{
    warning_ = true;
}

void Device::on_update_started() noexcept
{
    mode_ = Mode::updating;
    drop_gestures();
}

void Device::on_update_finished( bool ok ) noexcept
{
    if( !ok && mode_ == Mode::updating ) {
        mode_ = usb_ ? Mode::charging : Mode::normal;
    }
}

void Device::on_powering_off() noexcept
{
    mode_ = Mode::powering_off;
    warning_ = false;
    drop_gestures();
}

void Device::on_power_on() noexcept
{
    warning_ = false;
    if( mode_ == Mode::powering_off ) {
        mode_ = usb_ ? Mode::charging : Mode::normal;
    }
}

std::optional<Action> Device::on_deadline( std::chrono::milliseconds now ) noexcept
{
    if( !deadline_ || now < *deadline_ ) {
        return std::nullopt;
    }

    deadline_.reset();
    if( mode_ != Mode::booting ) {
        return std::nullopt;
    }

    if( usb_ ) {
        mode_ = Mode::charging;
        return std::nullopt;
    }

    mode_ = Mode::normal;
    return Action::tare;
}

std::optional<std::chrono::milliseconds> Device::deadline() const noexcept
{
    return deadline_;
}

Mode Device::mode() const noexcept
{
    return mode_;
}

bool Device::accepts_gestures() const noexcept
{
    return mode_ == Mode::normal && !calibrating_ && !warning_;
}

std::optional<Action> Device::act( Gesture gesture ) noexcept
{
    switch( gesture ) {
    case Gesture::single:
        return Action::tare;
    case Gesture::double_press:
        return Action::toggle_unit;
    case Gesture::long_started:
        holding_ = true;
        return Action::hold_started;
    default:
        return std::nullopt;
    }
}

void Device::drop_gestures() noexcept
{
    holding_ = false;
    waiting_.reset();
}

} // namespace device_model
