/**
 * @file gesture.cpp
 * @brief Turns the button's presses and releases into gestures.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "gesture.hpp"

namespace gesture
{

Recognizer::Recognizer( Timing timing ) noexcept
    : timing_{ timing }
{
}

std::optional<Gesture> Recognizer::on_press( std::chrono::milliseconds now ) noexcept
{
    switch( state_ ) {
    case State::idle:
        state_ = State::first_down;
        pressed_at_ = now;
        return std::nullopt;
    case State::first_up:
        state_ = State::waiting_for_release;
        return Gesture::double_press;
    default:
        return std::nullopt;
    }
}

std::optional<Gesture> Recognizer::on_release( std::chrono::milliseconds now ) noexcept
{
    switch( state_ ) {
    case State::first_down:
        if( now - pressed_at_ < timing_.double_press_window ) {
            state_ = State::first_up;
            return std::nullopt;
        }

        state_ = State::idle;
        return Gesture::single;
    case State::long_down:
        state_ = State::idle;
        return Gesture::long_cancelled;
    case State::waiting_for_release:
        state_ = State::idle;
        return std::nullopt;
    default:
        return std::nullopt;
    }
}

std::optional<Gesture> Recognizer::on_deadline( std::chrono::milliseconds now ) noexcept
{
    if( auto const due = deadline(); !due || now < *due ) {
        return std::nullopt;
    }

    switch( state_ ) {
    case State::first_down:
        state_ = State::long_down;
        return Gesture::long_started;
    case State::first_up:
        state_ = State::idle;
        return Gesture::single;
    case State::long_down:
        state_ = State::waiting_for_release;
        return Gesture::long_completed;
    default:
        return std::nullopt;
    }
}

std::optional<std::chrono::milliseconds> Recognizer::deadline() const noexcept
{
    switch( state_ ) {
    case State::first_down:
        return pressed_at_ + timing_.long_press_start;
    case State::first_up:
        return pressed_at_ + timing_.double_press_window;
    case State::long_down:
        return pressed_at_ + timing_.long_press_complete;
    default:
        return std::nullopt;
    }
}

} // namespace gesture
