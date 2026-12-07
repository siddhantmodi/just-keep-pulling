/**
 * @file led.hpp
 * @brief led_svc::Led: an RGB LED as three Zephyr LEDs, animated on a delayable work item.
 *
 * show() and play_intro() render their first frame in the caller's thread, so
 * off is off on return (before powering off, say); later frames come from the
 * system work queue every frame_interval while the Look or the intro animates.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "effects.hpp"
#include "led_svc.hpp"

#include <zephyr/drivers/led.h>
#include <zephyr/kernel.h>

#include <chrono>
#include <cstdint>
#include <fw/error.hpp>

namespace led_svc
{

inline constexpr std::chrono::milliseconds frame_interval{ 20 };

class Led final : public ILed
{
public:
    constexpr Led( const led_dt_spec &red, const led_dt_spec &green, const led_dt_spec &blue ) noexcept
        : red_{ red }
        , green_{ green }
        , blue_{ blue }
    {
    }

    [[nodiscard]] fw::Result<> init() override;
    [[nodiscard]] fw::Result<> show( const Look &look ) override;
    [[nodiscard]] fw::Result<> play_intro( std::uint8_t percent ) override;
    [[nodiscard]] Look look() const override;

private:
    /** @brief The work item and its owner: the handler finds the Led through it. */
    struct Ticker {
        k_work_delayable work;
        Led *owner;
    };

    static void on_tick( k_work *work );
    /** @brief Write the frame for now and schedule the next if animating. Call with lock_ held. */
    fw::Result<> render();
    fw::Result<> write( Rgb rgb );

    led_dt_spec red_;
    led_dt_spec green_;
    led_dt_spec blue_;
    Ticker ticker_{};
    k_mutex lock_{};
    Look look_{};
    std::int64_t look_start_ms_{ 0 };
    bool intro_{ false };
    std::uint8_t intro_percent_{ 0 };
    std::int64_t intro_start_ms_{ 0 };
    Rgb written_{};
    bool written_valid_{ false };
};

} // namespace led_svc
