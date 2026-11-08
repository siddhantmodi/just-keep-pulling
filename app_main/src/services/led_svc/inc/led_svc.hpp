/**
 * @file led_svc.hpp
 * @brief LED service public API: the ILed interface and the app's RGB status LED.
 *
 * The caller says what to show (a Look) and the service animates it on its own
 * work item. Calls are not thread-safe among themselves: make them from a
 * single thread (the power manager).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <chrono>
#include <cstdint>
#include <fw/error.hpp>

namespace led_svc
{

enum class Color : std::uint8_t {
    off,
    red,
    green,
    blue,
};

enum class Effect : std::uint8_t {
    solid,
    breathe, // from full to off and back over breathe_period, starting full
    blink,   // on for blink_on of every blink_period, starting on
};

inline constexpr std::chrono::milliseconds breathe_period{ 3000 };
inline constexpr std::chrono::milliseconds blink_period{ 1000 };
inline constexpr std::chrono::milliseconds blink_on{ 250 };
/** @brief The intro: a rainbow (red, green, blue), then a fade into the Look shown. */
inline constexpr std::chrono::milliseconds rainbow_duration{ 2500 };
inline constexpr std::chrono::milliseconds intro_fade{ 500 };

struct Look {
    Color color{ Color::off };
    Effect effect{ Effect::solid };
    std::uint8_t percent{ 0 }; // peak brightness

    constexpr bool operator==( const Look & ) const = default;
};

class ILed
{
public:
    /** @brief Configure the LED, off. Fails with no_such_device if it is not usable. */
    [[nodiscard]] virtual fw::Result<> init() = 0;

    /**
     * @brief Show @p look from now on, or after the intro if one is playing.
     *        Showing the same Look again keeps its phase; off also ends the intro.
     */
    [[nodiscard]] virtual fw::Result<> show( const Look &look ) = 0;

    /** @brief Play the intro at @p percent, then continue with the Look shown. */
    [[nodiscard]] virtual fw::Result<> play_intro( std::uint8_t percent ) = 0;

    [[nodiscard]] virtual Look look() const = 0;

protected:
    // Never deleted through the interface: objects are static.
    ~ILed() = default;
};

/** @brief The app's status LED (devicetree aliases status-led-red, -green and -blue). */
[[nodiscard]] ILed &led();

} // namespace led_svc
