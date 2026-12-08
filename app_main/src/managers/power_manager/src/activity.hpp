/**
 * @file activity.hpp
 * @brief power_manager::Activity: the inactivity side of the power manager's logic.
 *
 * Counts idle time in steps of activity_check_interval: each check() without
 * activity adds one. Commands (except battery polls, as Crimpdeq), configuration
 * requests, connections, a measurement starting or stopping, pulls during a
 * measurement and button gestures are activity: a measurement nobody pulls on
 * idles like any connection. After the idle timeout (longer while a client is
 * connected), the client is disconnected and, at the next check, the device
 * powers off: the PMIC's ship mode, left by the button or USB. The device's
 * power off (a long press) powers off as soon as the client has disconnected,
 * and nothing cancels it.
 * On USB power neither happens: the device is charging.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "ble_svc.hpp"
#include "gauge.hpp"
#include "pmic_svc.hpp"
#include "progressor.hpp"

#include <chrono>
#include <cstdint>
#include <fw/error.hpp>

namespace power_manager
{

inline constexpr std::chrono::seconds activity_check_interval{ 10 };

struct IdleTimeouts {
    std::chrono::seconds disconnected;
    std::chrono::seconds connected;
};

class Activity
{
public:
    constexpr Activity( pmic_svc::IPmic &pmic, ble_svc::IClient &client, Gauge &gauge, IdleTimeouts timeouts ) noexcept
        : pmic_{ pmic }
        , client_{ client }
        , gauge_{ gauge }
        , timeouts_{ timeouts }
    {
    }

    void on_command( progressor::Opcode opcode );
    void on_configuration();
    /** @brief Fails only if powering off fails. */
    [[nodiscard]] fw::Result<> on_client_connection( bool connected );
    void on_measurement();
    void on_pull();

    /** @brief From each battery reading: unplugging is activity. */
    void on_external_power( bool present );

    /** @brief Any gesture is activity. */
    void on_button();

    /** @brief The device asks to power off. Fails only if powering off fails. */
    [[nodiscard]] fw::Result<> on_power_off();

    /** @brief Every activity_check_interval: count idle time, and act on the timeout. Fails only if powering off fails. */
    [[nodiscard]] fw::Result<> check();

    [[nodiscard]] std::chrono::seconds idle() const noexcept
    {
        return idle_;
    }

private:
    void reset();
    fw::Result<> power_off();

    pmic_svc::IPmic &pmic_;
    ble_svc::IClient &client_;
    Gauge &gauge_;
    IdleTimeouts timeouts_;
    std::chrono::seconds idle_{ 0 };
    bool connected_{ false };
    bool external_power_{ false };
    bool disconnecting_{ false }; // idle: the client was asked to disconnect; power off at the next check
    bool powering_off_{ false };  // asked to: power off on the disconnection, or at the next check
};

} // namespace power_manager
