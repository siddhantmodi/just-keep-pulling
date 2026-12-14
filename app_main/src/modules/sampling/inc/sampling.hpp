/**
 * @file sampling.hpp
 * @brief sampling::Pacer: whether the load cell samples at full rate, takes an
 *        idle reading now and then, or stays off (UI spec: Sample rates).
 *
 * Pure, no Zephyr: told whether the live screen is up, fed every reading and
 * tare with its timestamp, and asked for the mode. The caller runs the load
 * cell and paces the idle readings.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

namespace sampling
{

enum class Mode : std::uint8_t {
    off,  // nothing wants readings
    idle, // a reading now and then, the load cell off between
    full, // the configured rate
};

struct Config {
    float change_kg;                     // a reading further than this from the last change is a change
    std::chrono::microseconds quiet_for; // full rate falls back to idle after this long with no change
};

class Pacer
{
public:
    constexpr explicit Pacer( Config config ) noexcept
        : config_{ config }
    {
    }

    /** @brief The live screen is up, or not: it wants idle readings at least. */
    void on_live( bool live ) noexcept;

    /** @brief A reading taken at @p timestamp. The first is where changes count from. */
    void on_reading( float kg, std::chrono::microseconds timestamp ) noexcept;

    /** @brief A tare zeroed the readings at @p timestamp: a change, though nothing moved. */
    void on_tare( std::chrono::microseconds timestamp ) noexcept;

    /**
     * @brief The mode at @p now. @p busy: a measurement or a tare needs every
     *        sample. @p peak_on_show: a pull or its peak, which only the live screen shows.
     */
    [[nodiscard]] Mode mode( bool busy, bool peak_on_show, std::chrono::microseconds now ) const noexcept;

private:
    Config config_;
    bool live_{ false };
    std::optional<float> changed_kg_; // the reading at the last change
    std::optional<std::chrono::microseconds> changed_at_;
};

} // namespace sampling
