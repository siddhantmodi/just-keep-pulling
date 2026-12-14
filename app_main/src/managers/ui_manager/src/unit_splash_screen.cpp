/**
 * @file unit_splash_screen.cpp
 * @brief The unit alone, while it changes.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "unit_splash_screen.hpp"

#include "widgets.hpp"

#include <jkp_ui_icons.h>

namespace ui_manager
{

UnitSplashScreen::UnitSplashScreen( lv_obj_t *screen, number_format::Unit unit )
    : unit_{ text( screen, jkp_font_big_55, Align::centre, centre, JKP_SPLASH_BASELINE ) }
{
    blank( screen );
    set_unit( unit );
}

void UnitSplashScreen::set_unit( number_format::Unit unit )
{
    set_text( unit_, number_format::symbol( unit ) );
}

} // namespace ui_manager
