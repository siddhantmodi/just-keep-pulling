/**
 * @file unit_splash_screen.hpp
 * @brief The unit alone, while it changes (UI spec: 09_unit_change_lb).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "number_format.hpp"

#include <lvgl.h>

namespace ui_manager
{

class UnitSplashScreen
{
public:
    UnitSplashScreen( lv_obj_t *screen, number_format::Unit unit );

    void set_unit( number_format::Unit unit );

private:
    lv_obj_t *unit_;
};

} // namespace ui_manager
