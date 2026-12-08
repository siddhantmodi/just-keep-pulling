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

#include <chrono>
#include <cstdint>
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
    ~LiveScreen();
    LiveScreen( const LiveScreen & ) = delete;
    LiveScreen &operator=( const LiveScreen & ) = delete;
    LiveScreen( LiveScreen && ) = delete;
    LiveScreen &operator=( LiveScreen && ) = delete;

    void set_unit( number_format::Unit unit );
    void set_value( float kg );
    void set_peak( float kg );
    /** @brief Count the peak from the one showing to @p kg (the peak reset). */
    void count_peak_to( float kg );

    [[nodiscard]] StatusBar &status() noexcept
    {
        return status_;
    }

    /** @brief Show the band at once, or slide it in from the bottom edge. */
    void show_band( ui_model::BandText text );
    void slide_band_in( ui_model::BandText text );
    void set_band_text( ui_model::BandText text );
    void hide_band();
    void slide_band_out();

    /** @brief The bar's length, as a fraction of the full bar; nothing hides it. */
    void set_band_bar( std::optional<float> fraction );
    /** @brief Change the bar's length linearly from @p from to @p to. */
    void run_band_bar( float from, float to, std::chrono::milliseconds duration );

private:
    static void show_counted_peak( void *screen, std::int32_t grams );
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
