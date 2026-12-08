/**
 * @file live_screen.hpp
 * @brief The live screen: the force, its unit, the peak, the status bar and
 *        the band (UI spec: Layout, Number format).
 *
 * Shows what it's given; the models decide, and animations drive the band's bar.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "number_format.hpp"
#include "status_bar.hpp"
#include "ui_band.hpp"

#include <lvgl.h>
#include <optional>

namespace ui_manager
{

/** @brief Above this, the value shows OVER; the peak still shows the number. */
inline constexpr float capacity_kg = 150.0F;

class LiveScreen
{
public:
    explicit LiveScreen( lv_obj_t *screen );

    void set_unit( number_format::Unit unit );
    void set_value( float kg );
    void set_peak( float kg );

    [[nodiscard]] StatusBar &status() noexcept
    {
        return status_;
    }

    void show_band( ui_model::BandText text );
    void hide_band();
    /** @brief The bar's length, as a fraction of the full bar; nothing hides it. */
    void set_band_bar( std::optional<float> fraction );

private:
    void show_value();
    void show_peak();

    StatusBar status_;
    lv_obj_t *value_;
    lv_obj_t *over_;
    lv_obj_t *unit_;
    lv_obj_t *peak_;
    lv_obj_t *band_;
    lv_obj_t *band_text_;
    lv_obj_t *band_bar_;
    number_format::Unit unit_shown_{ number_format::Unit::kg };
    float value_kg_{ 0.0F };
    float peak_kg_{ 0.0F };
};

} // namespace ui_manager
