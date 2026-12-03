/**
 * @file gesture.hpp
 * @brief Turns the button's presses and releases into gestures (UI spec: Button gestures).
 *
 * Pure, no Zephyr: the caller passes the time of each event, and calls
 * on_deadline() once deadline() has passed, before any later press or release.
 * Each call reports at most one gesture.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

namespace gesture
{

enum class Gesture : std::uint8_t {
    single,         // released before long_press_start, no second press within the window
    double_press,   // a second press within the window of the first: reported on that press
    long_started,   // held for long_press_start
    long_cancelled, // released after long_started, before long_press_complete
    long_completed, // held for long_press_complete
};

/** @brief All measured from the first press. */
struct Timing {
    std::chrono::milliseconds double_press_window; // a second press inside it is a double press
    std::chrono::milliseconds long_press_start;
    std::chrono::milliseconds long_press_complete;
};

class Recognizer
{
public:
    explicit Recognizer( Timing timing ) noexcept;

    [[nodiscard]] std::optional<Gesture> on_press( std::chrono::milliseconds now ) noexcept;
    [[nodiscard]] std::optional<Gesture> on_release( std::chrono::milliseconds now ) noexcept;
    [[nodiscard]] std::optional<Gesture> on_deadline( std::chrono::milliseconds now ) noexcept;

    /** @brief When on_deadline() is due, or nothing while no gesture is waiting on time. */
    [[nodiscard]] std::optional<std::chrono::milliseconds> deadline() const noexcept;

private:
    enum class State : std::uint8_t {
        idle,
        first_down,          // pressed: a single, a double or a long press
        first_up,            // released inside the window: a single unless pressed again
        long_down,           // long_started reported
        waiting_for_release, // the gesture is reported: the release means nothing
    };

    Timing timing_;
    State state_{ State::idle };
    std::chrono::milliseconds pressed_at_{};
};

} // namespace gesture
