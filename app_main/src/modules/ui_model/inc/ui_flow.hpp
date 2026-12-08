/**
 * @file ui_flow.hpp
 * @brief Which screen shows (UI spec: Screens, Boot, Charging, Firmware update,
 *        Low battery, Auto-off).
 *
 * Pure, no Zephyr, timed like gesture::Recognizer. Follows the device's mode
 * and actions; decides nothing for the device. Owns the band, which the live
 * screen draws.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "device_model.hpp"
#include "number_format.hpp"
#include "ui_band.hpp"

#include <chrono>
#include <cstdint>
#include <optional>

namespace ui_model
{

struct FlowTiming {
    std::chrono::milliseconds update_complete;
    std::chrono::milliseconds unit_splash; // pushed in and held
    std::chrono::milliseconds gg;
    std::chrono::milliseconds battery_low;
    std::chrono::milliseconds update_failed;
    std::chrono::milliseconds power_off_failed;
};

enum class Screen : std::uint8_t {
    intro,
    update_complete,
    live,
    charging,
    unit_splash,
    power_off_hold,
    gg,
    off,
    battery_low,
    updating,
    update_restarting,
    update_failed,
    power_off_failed,
};

class Flow
{
public:
    Flow( FlowTiming timing, BandTiming band ) noexcept;

    /** @brief After the intro, show update_complete. */
    void after_update() noexcept;

    /** @brief The unit saved from before: no splash. */
    void set_unit( number_format::Unit unit ) noexcept;

    void on_mode( device_model::Mode mode, std::chrono::milliseconds now ) noexcept;
    void on_action( device_model::Action action, std::chrono::milliseconds now ) noexcept;

    /** @brief The power manager is about to enter ship mode: by the button or auto-off. */
    void on_power_off( std::chrono::milliseconds now ) noexcept;
    void on_battery_low( std::chrono::milliseconds now ) noexcept;
    /** @brief Still on after all: say so, then the mode's screen. */
    void on_power_off_failed( std::chrono::milliseconds now ) noexcept;
    void on_update_finished( bool ok, std::chrono::milliseconds now ) noexcept;

    void on_tare_started( std::chrono::milliseconds now ) noexcept;
    void on_tare_finished( bool tared, std::chrono::milliseconds now ) noexcept;
    void on_calibration_started( std::chrono::milliseconds now ) noexcept;
    void on_calibration_finished( std::chrono::milliseconds now ) noexcept;
    void on_auto_off_warning( std::chrono::milliseconds now ) noexcept;
    void on_auto_off_cancelled() noexcept;

    void on_deadline( std::chrono::milliseconds now ) noexcept;
    [[nodiscard]] std::optional<std::chrono::milliseconds> deadline() const noexcept;

    [[nodiscard]] Screen screen() const noexcept;
    [[nodiscard]] const Band &band() const noexcept;
    [[nodiscard]] number_format::Unit unit() const noexcept;

private:
    [[nodiscard]] Screen mode_screen() const noexcept;
    void show( Screen screen, std::chrono::milliseconds now ) noexcept;

    FlowTiming timing_;
    Band band_;
    Screen screen_{ Screen::intro };
    device_model::Mode mode_{ device_model::Mode::booting };
    number_format::Unit unit_{ number_format::Unit::kg };
    bool after_update_{ false };
    std::optional<std::chrono::milliseconds> deadline_;
};

} // namespace ui_model
