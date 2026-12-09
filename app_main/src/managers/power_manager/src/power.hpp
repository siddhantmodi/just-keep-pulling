/**
 * @file power.hpp
 * @brief power_manager::Power: the battery side of the power manager's logic, with no thread or timer of its own.
 *
 * The manager thread (power_manager.cpp) calls check() when its battery timer
 * fires, then sets the timer to next_check(); USB coming or going fires it
 * early. Tests call check() directly.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "ble_svc.hpp"
#include "channels.hpp"
#include "gauge.hpp"
#include "pmic_svc.hpp"
#include "shutdown.hpp"

#include <chrono>
#include <cstdint>
#include <fw/error.hpp>
#include <hal/battery_charger.hpp>
#include <optional>

namespace power_manager
{

/** @brief At or below this, on battery alone, the device warns and powers off (Crimpdeq's: the 3.3 V rail drops out below). */
inline constexpr std::uint32_t low_battery_mv = 3300;

/** @brief Often enough for the fuel gauge, whose current readings are single samples of a bursty load. */
inline constexpr std::chrono::milliseconds check_interval{ 5'000 };
/** @brief A low reading is confirmed by another this much later, so a load transient (e.g. a radio burst) doesn't power off. */
inline constexpr std::chrono::milliseconds confirm_delay{ 1'000 };
/** @brief Time for the low-power warning to reach the client before power goes (Crimpdeq's). */
inline constexpr std::chrono::milliseconds warning_delay{ 500 };
static_assert( channels::battery_low_grace >= warning_delay );

/** @brief Whether @p status calls for powering off: low, and nothing charging or powering the device. */
[[nodiscard]] constexpr bool is_low( const hal::BatteryStatus &status ) noexcept
{
    return status.millivolts <= low_battery_mv && !status.charging() && !status.external_power;
}

class Power
{
public:
    constexpr Power( pmic_svc::IPmic &pmic, ble_svc::IClient &client, Gauge &gauge, Shutdown &shutdown ) noexcept
        : pmic_{ pmic }
        , client_{ client }
        , gauge_{ gauge }
        , shutdown_{ shutdown }
    {
    }

    /**
     * @brief Read the battery, feed the fuel gauge, publish both, and power off
     *        on a confirmed low reading. @p now: the uptime, for the gauge.
     */
    [[nodiscard]] fw::Result<> check( std::chrono::milliseconds now );

    /** @brief Save the fuel gauge's state: the device restarts next. */
    [[nodiscard]] fw::Result<> on_restart()
    {
        return gauge_.save();
    }

    /** @brief When to check the battery next: the interval, or sooner to confirm a low reading. */
    [[nodiscard]] std::chrono::milliseconds next_check() const noexcept
    {
        return next_check_;
    }

private:
    enum class State : std::uint8_t {
        monitoring,
        confirming_low, // one low reading so far
    };

    void monitor();

    pmic_svc::IPmic &pmic_;
    ble_svc::IClient &client_;
    Gauge &gauge_;
    Shutdown &shutdown_;
    State state_{ State::monitoring };
    std::chrono::milliseconds next_check_{ check_interval };
    std::optional<std::chrono::milliseconds> last_reading_; // for the fuel gauge
    std::uint8_t percent_{ 0 };
};

} // namespace power_manager
