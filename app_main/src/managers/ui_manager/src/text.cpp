/**
 * @file text.cpp
 * @brief ui_manager::text(): label placement by baseline (ui/README.md, Layout).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "text.hpp"

namespace ui_manager
{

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

} // namespace ui_manager
