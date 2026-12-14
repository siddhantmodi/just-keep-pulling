/**
 * @file ui_manager.hpp
 * @brief UI manager public API.
 *
 * The UI manager thread draws the display UI with LVGL, and is the only
 * thread that calls LVGL.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <fw/error.hpp>

namespace ui_manager
{

/**
 * @brief Start LVGL on the display, then the manager thread, which draws the first screen and turns the display on.
 * @param after_update_boot The first boot after a firmware update: update complete follows the intro.
 */
[[nodiscard]] fw::Result<> start( bool after_update_boot );

} // namespace ui_manager
