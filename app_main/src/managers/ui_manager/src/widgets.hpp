/**
 * @file widgets.hpp
 * @brief The UI's building blocks, placed as the UI spec places them: text by
 *        its baseline, rectangles and icons by their top-left corner.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <cstdint>
#include <lvgl.h>
#include <string_view>

namespace ui_manager
{

inline constexpr std::int32_t panel_size = 128;
inline constexpr std::int32_t centre = panel_size / 2;

enum class Align : std::uint8_t {
    left,
    centre,
    right,
};

/** @brief Clear @p screen to the UI's black background. */
void blank( lv_obj_t *screen );

/**
 * @brief Create a white label on @p parent with its baseline at @p baseline.
 *
 * @param x The left edge, the centre or the right edge, by @p align.
 */
lv_obj_t *text( lv_obj_t *parent, lv_font_t const &font, Align align, std::int32_t x, std::int32_t baseline );

/** @brief lv_label_set_text() for text that isn't null-terminated. */
void set_text( lv_obj_t *label, std::string_view text );

/** @brief Create a filled rectangle. */
lv_obj_t *rect( lv_obj_t *parent, lv_color_t colour, std::int32_t x, std::int32_t y, std::int32_t width, std::int32_t height );

/** @brief A 1 px white rule across the panel, as under the status bar. */
lv_obj_t *rule( lv_obj_t *parent, std::int32_t y );

lv_obj_t *image( lv_obj_t *parent, lv_image_dsc_t const &icon, std::int32_t x, std::int32_t y );

/** @brief The UI's progress bar, an lv_bar of 0 to 100: rounded, 100 x 14 at x 14 and @p y. */
lv_obj_t *progress_bar( lv_obj_t *parent, std::int32_t y );

void set_visible( lv_obj_t *obj, bool visible );

} // namespace ui_manager
