/**
 * @file pull_tracker.hpp
 * @brief Detects pulls and keeps the peak (UI spec: Peak logic).
 *
 * Pure, no Zephyr: fed every force sample with its timestamp. Samples keep
 * arriving even at the idle rate, so the timeouts are checked against them.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <chrono>
#include <optional>

namespace pull_tracker
{

struct Config {
    float start_kg; // a pull starts above this
    float end_kg;   // and ends once below this for end_hold
    std::chrono::microseconds end_hold;
    std::chrono::microseconds peak_hold; // after a pull ends, then the peak resets to 0
};

class Tracker
{
public:
    constexpr explicit Tracker( Config config ) noexcept
        : config_{ config }
    {
    }

    /** @return True when this sample starts a pull. */
    [[nodiscard]] bool on_sample( float kg, std::chrono::microseconds timestamp ) noexcept;

    /** @brief A successful tare: no pull, the peak is 0, no reset pending. */
    void on_tare() noexcept;

    /** @brief While frozen (calibrating), samples are ignored. */
    void set_frozen( bool frozen ) noexcept;

    [[nodiscard]] float peak() const noexcept;
    [[nodiscard]] bool pulling() const noexcept;

private:
    Config config_;
    bool frozen_{ false };
    bool pulling_{ false };
    float peak_{ 0.0F };
    std::optional<std::chrono::microseconds> below_end_since_; // during a pull
    std::optional<std::chrono::microseconds> ended_at_;        // the peak reset is pending
};

} // namespace pull_tracker
