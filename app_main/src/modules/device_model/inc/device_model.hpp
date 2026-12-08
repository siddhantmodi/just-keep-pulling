/**
 * @file device_model.hpp
 * @brief The device's mode, and what the button's gestures do (UI spec: Boot,
 *        Button gestures, Charging, Firmware update, Auto-off).
 *
 * Pure, no Zephyr, timed like gesture::Recognizer. Headless: the same with or
 * without a display, which only follows the mode and the actions.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "gesture.hpp"

#include <chrono>
#include <cstdint>
#include <optional>

namespace device_model
{

struct Timing {
    std::chrono::milliseconds settle; // from boot, before the boot tare
};

enum class Mode : std::uint8_t {
    booting,
    normal,
    charging,
    updating,
    powering_off,
};

enum class Action : std::uint8_t {
    tare,
    toggle_unit,
    hold_started,   // a long press, on its way to power off
    hold_cancelled, // released, or USB plugged in
    power_off,
};

class Device
{
public:
    explicit Device( Timing timing ) noexcept;

    void start( std::chrono::milliseconds now ) noexcept;

    [[nodiscard]] std::optional<Action> on_gesture( gesture::Gesture gesture ) noexcept;
    /** @brief Unplugging tares only if no tare has set the zero yet. */
    [[nodiscard]] std::optional<Action> on_usb( bool present ) noexcept;

    void on_tare_started() noexcept;
    /** @return A gesture that waited for the tare. */
    [[nodiscard]] std::optional<Action> on_tare_finished( bool tared ) noexcept;
    void on_calibrating( bool active ) noexcept;
    void on_auto_off_warning() noexcept;

    void on_update_started() noexcept;
    void on_update_finished( bool ok ) noexcept;
    void on_powering_off() noexcept;
    /** @brief No warning, and a failed or stopped power-off goes back to normal, or charging. */
    void on_power_on() noexcept;

    [[nodiscard]] std::optional<Action> on_deadline( std::chrono::milliseconds now ) noexcept;
    [[nodiscard]] std::optional<std::chrono::milliseconds> deadline() const noexcept;

    [[nodiscard]] Mode mode() const noexcept;

private:
    [[nodiscard]] bool accepts_gestures() const noexcept;
    std::optional<Action> act( gesture::Gesture gesture ) noexcept;
    void drop_gestures() noexcept;

    Timing timing_;
    Mode mode_{ Mode::booting };
    std::optional<std::chrono::milliseconds> deadline_;
    bool usb_{ false };
    bool taring_{ false };
    bool zeroed_{ false }; // a tare set the zero
    bool calibrating_{ false };
    bool warning_{ false };
    bool holding_{ false };                   // hold_started was reported
    std::optional<gesture::Gesture> waiting_; // for the tare to finish
};

} // namespace device_model
