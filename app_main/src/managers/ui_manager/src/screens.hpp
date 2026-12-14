/**
 * @file screens.hpp
 * @brief The screens of the UI spec (ui/README.md), each drawn on an empty LVGL screen.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <chrono>
#include <lvgl.h>

namespace ui_manager::screens
{

/** @brief 01_intro: JustKeepPulling and the firmware's @p version, shown at boot. */
void intro( lv_obj_t *screen, const char *version );

/** @brief 11_power_off_hold: the bar fills over @p fill, while the button is held. */
void power_off_hold( lv_obj_t *screen, std::chrono::milliseconds fill );

/** @brief 12_gg: the last screen before off. */
void gg( lv_obj_t *screen );

/** @brief 13_off: white, as the panel looks unpowered. */
void off( lv_obj_t *screen );

/** @brief 14_battery_low: the empty battery and "charge me". */
void battery_low( lv_obj_t *screen );

} // namespace ui_manager::screens
