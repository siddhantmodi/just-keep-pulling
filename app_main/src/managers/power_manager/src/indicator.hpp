/**
 * @file indicator.hpp
 * @brief power_manager::Indicator: what the status LED shows.
 *
 * At start, the LED service's intro (a rainbow); then blue breathing while
 * waiting for a client, solid green while one is connected, red blinking while
 * the battery is at or below low_battery_led_percent, and off while the device
 * sleeps. All at led_percent: dim, to save the battery.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "led_svc.hpp"

#include <cstdint>
#include <fw/error.hpp>

namespace power_manager
{

inline constexpr std::uint8_t low_battery_led_percent = 10;
inline constexpr std::uint8_t led_percent = 50;

class Indicator
{
public:
    constexpr explicit Indicator( led_svc::ILed &led ) noexcept
        : led_{ led }
    {
    }

    /** @brief Play the intro, which ends in the initial state: no client yet. */
    [[nodiscard]] fw::Result<> start();
    [[nodiscard]] fw::Result<> on_client_connection( bool connected );
    [[nodiscard]] fw::Result<> on_battery( std::uint8_t percent );
    [[nodiscard]] fw::Result<> on_sleep( bool sleeping );

private:
    fw::Result<> show();

    led_svc::ILed &led_;
    bool connected_{ false };
    bool low_battery_{ false };
    bool sleeping_{ false };
};

} // namespace power_manager
