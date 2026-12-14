/**
 * @file tare.hpp
 * @brief Finds a new zero: the mean reading once it holds steady (UI spec: Tare).
 *
 * Pure, no Zephyr: fed every sample during a search, with its timestamp.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

namespace tare
{

struct Config {
    float steady_kg;                      // the most a steady reading varies
    std::chrono::microseconds steady_for; // how long it holds steady
    std::chrono::microseconds timeout;    // from the search's first sample
};

/** @brief How a search ended. */
struct Result {
    bool steady;
    std::int32_t zero; // when steady: the mean ADC code while it held steady
};

class Search
{
public:
    constexpr explicit Search( Config config ) noexcept
        : config_{ config }
    {
    }

    /** @brief Search from the next sample, dropping any search under way. */
    void start() noexcept;
    void cancel() noexcept;
    [[nodiscard]] bool searching() const noexcept;

    /** @return The result once this sample ends the search; nothing outside a search. */
    [[nodiscard]] std::optional<Result> on_sample( float kg, std::int32_t raw, std::chrono::microseconds timestamp ) noexcept;

private:
    void restart_window( float kg, std::int32_t raw, std::chrono::microseconds timestamp ) noexcept;

    Config config_;
    bool searching_{ false };
    std::chrono::microseconds started_at_{ 0 };
    std::chrono::microseconds steady_since_{ 0 };
    float min_kg_{ 0.0F };
    float max_kg_{ 0.0F };
    std::int64_t sum_raw_{ 0 };
    std::int64_t count_{ 0 }; // samples since steady_since_; 0 before the search's first
};

} // namespace tare
