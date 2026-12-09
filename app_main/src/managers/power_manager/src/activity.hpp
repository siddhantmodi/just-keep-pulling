/**
 * @file activity.hpp
 * @brief power_manager::Activity: the inactivity side of the power manager's logic.
 *
 * Counts idle time in steps of activity_check_interval: each check() without
 * activity adds one. Commands (except battery polls, as Crimpdeq), configuration
 * requests, connections, a measurement starting or stopping, pulls during a
 * measurement, button gestures and a firmware upload's progress are activity:
 * a measurement nobody pulls on idles like any connection. One check before the
 * idle timeout (longer while a client is connected) it publishes the auto-off
 * warning, which activity cancels; at the timeout it starts the Shutdown, as it
 * does when the device asks (a long press). It doesn't count while one runs,
 * and starts again from zero if it fails.
 * On USB power none of this happens: the device is charging.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "channels.hpp"
#include "progressor.hpp"
#include "shutdown.hpp"

#include <chrono>

namespace power_manager
{

inline constexpr std::chrono::seconds activity_check_interval{ 10 };
static_assert( activity_check_interval == channels::auto_off_warning_time, "the warning comes one check before the timeout" );

struct IdleTimeouts {
    std::chrono::seconds disconnected;
    std::chrono::seconds connected;
};

class Activity
{
public:
    constexpr Activity( Shutdown &shutdown, IdleTimeouts timeouts ) noexcept
        : shutdown_{ shutdown }
        , timeouts_{ timeouts }
    {
    }

    void on_command( progressor::Opcode opcode );
    void on_configuration();
    void on_client_connection( bool connected );
    void on_measurement();
    void on_pull();

    /** @brief From each battery reading: unplugging is activity. */
    void on_external_power( bool present );

    /** @brief Any gesture is activity. */
    void on_button();

    /** @brief A firmware upload's progress is activity. */
    void on_update();

    /** @brief The device asks to power off. */
    void on_power_off();

    /** @brief Every activity_check_interval: count idle time, warn, and power off at the timeout. */
    void check();

    [[nodiscard]] std::chrono::seconds idle() const noexcept
    {
        return idle_;
    }

private:
    void reset();
    void power_off();

    Shutdown &shutdown_;
    IdleTimeouts timeouts_;
    std::chrono::seconds idle_{ 0 };
    bool warning_{ false };
    bool connected_{ false };
    bool external_power_{ false };
};

} // namespace power_manager
