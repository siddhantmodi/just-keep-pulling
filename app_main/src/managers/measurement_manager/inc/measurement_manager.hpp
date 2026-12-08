/**
 * @file measurement_manager.hpp
 * @brief Measurement manager public API.
 *
 * The measurement manager thread answers the client's Progressor commands
 * (channels::progressor_command) and, while measuring, streams load-cell
 * samples to it. It also handles configuration requests (channels::config_command:
 * calibration, sample rate) and publishes channels::calibration_state. It runs
 * every tare, the client's and the device's (channels::device_action), and
 * publishes channels::tare_state. It is the only caller of load_cell_svc's
 * single-threaded operations.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

namespace measurement_manager
{

/**
 * @brief Start the manager thread. Call once the load cell and identity are
 *        initialized, and before Bluetooth, so no command is missed.
 */
void start();

} // namespace measurement_manager
