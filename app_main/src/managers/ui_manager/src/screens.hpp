/**
 * @file screens.hpp
 * @brief The screens of the UI spec (ui/README.md), each drawn on an empty LVGL screen.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <lvgl.h>

namespace ui_manager::screens
{

/** @brief 01_intro: JustKeepPulling, shown at boot. */
void intro( lv_obj_t *screen );

} // namespace ui_manager::screens
