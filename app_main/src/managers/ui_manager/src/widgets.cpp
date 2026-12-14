/**
 * @file widgets.cpp
 * @brief The UI's building blocks (ui/README.md, Layout).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "widgets.hpp"

#include <array>
#include <jkp_ui_icons.h>

namespace ui_manager
{

void blank( lv_obj_t *screen )
{
    lv_obj_set_style_bg_color( screen, lv_color_black(), LV_PART_MAIN );
    lv_obj_set_style_bg_opa( screen, LV_OPA_COVER, LV_PART_MAIN );
    lv_obj_remove_flag( screen, LV_OBJ_FLAG_SCROLLABLE );
}

lv_obj_t *text( lv_obj_t *parent, lv_font_t const &font, Align align, std::int32_t x, std::int32_t baseline )
{
    lv_obj_t *const label = lv_label_create( parent );
    lv_obj_set_style_text_font( label, &font, LV_PART_MAIN );
    lv_obj_set_style_text_color( label, lv_color_white(), LV_PART_MAIN );

    std::int32_t const y = baseline - ( font.line_height - font.base_line );
    switch( align ) {
    case Align::left:
        lv_obj_set_pos( label, x, y );
        break;
    case Align::centre:
        lv_obj_set_pos( label, 0, y );
        lv_obj_set_width( label, 2 * x );
        lv_obj_set_style_text_align( label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN );
        break;
    case Align::right:
        lv_obj_set_pos( label, 0, y );
        lv_obj_set_width( label, x );
        lv_obj_set_style_text_align( label, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN );
        break;
    }

    return label;
}

void set_text( lv_obj_t *label, std::string_view text )
{
    std::array<char, 24> chars{};
    text.copy( chars.data(), chars.size() - 1 );
    lv_label_set_text( label, chars.data() );
}

lv_obj_t *rect( lv_obj_t *parent, lv_color_t colour, std::int32_t x, std::int32_t y, std::int32_t width, std::int32_t height )
{
    lv_obj_t *const obj = lv_obj_create( parent );
    lv_obj_remove_style_all( obj );
    lv_obj_set_style_bg_color( obj, colour, LV_PART_MAIN );
    lv_obj_set_style_bg_opa( obj, LV_OPA_COVER, LV_PART_MAIN );
    lv_obj_set_pos( obj, x, y );
    lv_obj_set_size( obj, width, height );
    return obj;
}

lv_obj_t *rule( lv_obj_t *parent, std::int32_t y )
{
    return rect( parent, lv_color_white(), JKP_RULE_X0, y, JKP_RULE_X1 - JKP_RULE_X0 + 1, 1 );
}

lv_obj_t *image( lv_obj_t *parent, lv_image_dsc_t const &icon, std::int32_t x, std::int32_t y )
{
    lv_obj_t *const obj = lv_image_create( parent );
    lv_image_set_src( obj, &icon );
    lv_obj_set_pos( obj, x, y );
    return obj;
}

lv_obj_t *progress_bar( lv_obj_t *parent, std::int32_t y )
{
    lv_obj_t *const bar = lv_bar_create( parent );
    lv_obj_set_pos( bar, 14, y );
    lv_obj_set_size( bar, 100, 14 );
    lv_obj_set_style_bg_opa( bar, LV_OPA_TRANSP, LV_PART_MAIN );
    lv_obj_set_style_border_color( bar, lv_color_white(), LV_PART_MAIN );
    lv_obj_set_style_border_width( bar, 2, LV_PART_MAIN );
    lv_obj_set_style_radius( bar, 6, LV_PART_MAIN );
    lv_obj_set_style_pad_all( bar, 3, LV_PART_MAIN );
    lv_obj_set_style_bg_color( bar, lv_color_white(), LV_PART_INDICATOR );
    lv_obj_set_style_bg_opa( bar, LV_OPA_COVER, LV_PART_INDICATOR );
    lv_obj_set_style_radius( bar, 3, LV_PART_INDICATOR );
    return bar;
}

void set_visible( lv_obj_t *obj, bool visible )
{
    if( visible ) {
        lv_obj_remove_flag( obj, LV_OBJ_FLAG_HIDDEN );
    } else {
        lv_obj_add_flag( obj, LV_OBJ_FLAG_HIDDEN );
    }
}

} // namespace ui_manager
