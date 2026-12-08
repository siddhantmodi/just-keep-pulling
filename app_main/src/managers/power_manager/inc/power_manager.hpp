/**
 * @file power_manager.hpp
 * @brief Power manager public API.
 *
 * The power manager thread reads the battery every 5 s, and as USB comes or
 * goes, and publishes it on channels::battery. A low battery (3.3 V or less,
 * not charging and no USB power, confirmed by a second reading) is announced
 * to the client with the Progressor low-power warning and on
 * channels::power_state, then the PMIC enters ship mode, as Crimpdeq sleeps.
 * It is the only caller of pmic_svc.
 *
 * It also tracks inactivity (commands, configuration requests, connections,
 * a measurement starting or stopping, pulls during a measurement and button
 * gestures are activity): it warns 10 s before 5 minutes idle, or 10 with a
 * client connected, then powers off, as a long press does. Powering off waits
 * a grace for the display, disconnects the client and enters ship mode, which
 * the button or USB ends; USB coming first stops it, and if the device is
 * still on after ship mode, it publishes power_off_failed. Idle and the long
 * press do nothing on USB power.
 *
 * And it drives the status LED, as Crimpdeq: blue without a client, green
 * with one, red blinking on a low battery.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <fw/error.hpp>

namespace power_manager
{

/**
 * @brief Read and publish the battery, then start the manager thread. Call
 *        once the PMIC and the LED are initialized, and before Bluetooth, so
 *        the first battery request is answered with a reading.
 *
 * @param pmic_ready Whether the PMIC started. Without it the PMIC is never
 *        used: no battery readings and no power-off, for a low battery or
 *        when idle, while the LED works as usual.
 */
[[nodiscard]] fw::Result<> start( bool pmic_ready );

} // namespace power_manager
