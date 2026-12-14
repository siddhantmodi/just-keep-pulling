/**
 * @file screens.cpp
 * @brief The screens of the UI spec: white ink on a black screen.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "screens.hpp"

#include "widgets.hpp"

#include <cstdint>
#include <jkp_ui_icons.h>

namespace ui_manager::screens
{

namespace
{

// UI spec: Hold-to-off, and 14_battery_low's battery.
constexpr std::int32_t hold_title_baseline = 50;
constexpr std::int32_t hold_bar_y = 59;
constexpr std::int32_t hold_hint_baseline = 94;
constexpr std::int32_t battery_low_y = 34;

void set_bar_value( void *bar, std::int32_t value )
{
    lv_bar_set_value( static_cast<lv_obj_t *>( bar ), value, LV_ANIM_OFF );
}

} // namespace

void intro( lv_obj_t *screen, const char *version )
{
    blank( screen );
    lv_label_set_text( text( screen, jkp_font_text_16, Align::centre, centre, JKP_INTRO_BASELINE ), "JustKeepPulling" );
    lv_label_set_text_fmt( text( screen, jkp_font_text_12, Align::centre, centre, JKP_INTRO_VERSION_BASELINE ), "fw v%s", version );
}

void power_off_hold( lv_obj_t *screen, std::chrono::milliseconds fill )
{
    blank( screen );
    lv_label_set_text( text( screen, jkp_font_text_16, Align::centre, centre, hold_title_baseline ), "hold to turn off" );
    lv_obj_t *const bar = progress_bar( screen, hold_bar_y );
    lv_label_set_text( text( screen, jkp_font_text_16, Align::centre, centre, hold_hint_baseline ), "release to cancel" );

    lv_anim_t anim;
    lv_anim_init( &anim );
    lv_anim_set_var( &anim, bar );
    lv_anim_set_exec_cb( &anim, set_bar_value );
    lv_anim_set_values( &anim, 0, 100 );
    lv_anim_set_duration( &anim, static_cast<std::uint32_t>( fill.count() ) );
    lv_anim_set_path_cb( &anim, lv_anim_path_linear );
    lv_anim_start( &anim );
}

void gg( lv_obj_t *screen )
{
    blank( screen );
    lv_label_set_text( text( screen, jkp_font_big_55, Align::centre, centre, JKP_GG_BASELINE ), "gg" );
}

void off( lv_obj_t *screen )
{
    blank( screen );
    lv_obj_set_style_bg_color( screen, lv_color_white(), LV_PART_MAIN );
}

void battery_low( lv_obj_t *screen )
{
    blank( screen );
    image( screen, big_battery_low, centre - ( big_battery_low.header.w / 2 ), battery_low_y );
    lv_label_set_text( text( screen, jkp_font_text_16, Align::centre, centre, JKP_MSG_BASELINE ), "charge me" );
}

} // namespace ui_manager::screens
