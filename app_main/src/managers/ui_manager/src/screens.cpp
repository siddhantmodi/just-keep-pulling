/**
 * @file screens.cpp
 * @brief The screens of the UI spec: white ink on a black screen.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "screens.hpp"

#include "widgets.hpp"

#include <jkp_ui_icons.h>

namespace ui_manager::screens
{

void intro( lv_obj_t *screen )
{
    blank( screen );
    lv_label_set_text( text( screen, jkp_font_text_16, Align::centre, centre, JKP_INTRO_BASELINE ), "JustKeepPulling" );
}

} // namespace ui_manager::screens
