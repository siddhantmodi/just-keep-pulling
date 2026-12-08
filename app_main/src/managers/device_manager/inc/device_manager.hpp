/**
 * @file device_manager.hpp
 * @brief The device manager: runs device_model::Device on its own thread.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

namespace device_manager
{

/** @brief Start booting, with USB as the battery channel last read: after power_manager::start(). */
void start();

} // namespace device_manager
