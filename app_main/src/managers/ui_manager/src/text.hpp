/**
 * @file text.hpp
 * @brief ui_manager::text(): a label placed as the UI spec places text, by its baseline.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <cstdint>
#include <lvgl.h>

namespace ui_manager
{

enum class Align : std::uint8_t {
    left,
    centre,
    right,
};

/**
 * @brief Create a white label on @p parent with its baseline at @p baseline.
 *
 * @param x The left edge, the centre or the right edge, by @p align.
 */
lv_obj_t *text( lv_obj_t *parent, lv_font_t const &font, Align align, std::int32_t x, std::int32_t baseline );

} // namespace ui_manager
