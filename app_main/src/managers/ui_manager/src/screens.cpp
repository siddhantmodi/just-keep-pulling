/**
 * @file screens.cpp
 * @brief The screens of the UI spec: white ink on a black screen.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "screens.hpp"

#include "text.hpp"

#include <cstdint>
#include <jkp_ui_icons.h>

namespace ui_manager::screens
{

namespace
{

// The middle of the 128 px panel.
constexpr std::int32_t centre = 64;

void blank( lv_obj_t *screen )
{
    lv_obj_set_style_bg_color( screen, lv_color_black(), LV_PART_MAIN );
    lv_obj_set_style_bg_opa( screen, LV_OPA_COVER, LV_PART_MAIN );
}

} // namespace

void intro( lv_obj_t *screen )
{
    blank( screen );
    lv_label_set_text( text( screen, jkp_font_text_16, Align::centre, centre, JKP_INTRO_BASELINE ), "JustKeepPulling" );
}

} // namespace ui_manager::screens
