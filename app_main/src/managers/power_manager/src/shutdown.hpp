/**
 * @file shutdown.hpp
 * @brief power_manager::Shutdown: powering off, for a low battery, auto-off or the button.
 *
 * Publishes why, waits the grace for the display's last screens, disconnects
 * the client, saves the fuel gauge and enters the PMIC's ship mode, left by
 * the button or USB. The PMIC holds off ship mode while on USB, so USB coming
 * first stops it, and it publishes on. If ship mode fails, or the device is
 * still running a moment later, it publishes power_off_failed: the device is
 * still on. The manager thread calls check() at next_check().
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "ble_svc.hpp"
#include "channels.hpp"
#include "gauge.hpp"
#include "pmic_svc.hpp"

#include <chrono>
#include <cstdint>
#include <fw/error.hpp>
#include <optional>

namespace power_manager
{

/** @brief How long the client has to close the link. */
inline constexpr std::chrono::milliseconds disconnect_timeout{ 2'000 };
/** @brief Ship mode cuts the power at once: still running this much later, it failed. */
inline constexpr std::chrono::milliseconds ship_mode_timeout{ 1'000 };

/** @brief Publish @p status on channels::power_state. */
void publish( channels::PowerStatus status );

class Shutdown
{
public:
    constexpr Shutdown( pmic_svc::IPmic &pmic, ble_svc::IClient &client, Gauge &gauge ) noexcept
        : pmic_{ pmic }
        , client_{ client }
        , gauge_{ gauge }
    {
    }

    /** @brief Publish @p status (powering_off or battery_low) and wait its grace. Ignored while one runs. */
    void start( channels::PowerStatus status );

    /** @brief The client closing the link: ship mode at once. */
    void on_client_connection( bool connected );

    /** @brief USB coming before ship mode: stop. */
    void on_external_power( bool present );

    /** @brief Take the next step. Fails if ship mode fails. */
    [[nodiscard]] fw::Result<> check();

    /** @brief When check() is due, while one runs. */
    [[nodiscard]] std::optional<std::chrono::milliseconds> next_check() const noexcept;

    [[nodiscard]] bool active() const noexcept;

private:
    enum class State : std::uint8_t {
        idle,
        grace,
        disconnecting,
        confirming, // ship mode entered: still running at the next check, it failed
    };

    /** @brief Read the PMIC: on USB, stop. */
    [[nodiscard]] bool stop_on_usb();
    void stay_on();
    fw::Result<> ship_mode();
    void fail();

    pmic_svc::IPmic &pmic_;
    ble_svc::IClient &client_;
    Gauge &gauge_;
    State state_{ State::idle };
    std::chrono::milliseconds wait_{ 0 };
};

} // namespace power_manager
