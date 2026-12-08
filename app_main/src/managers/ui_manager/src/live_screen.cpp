/**
 * @file live_screen.cpp
 * @brief The live screen.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "live_screen.hpp"

#include "widgets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <jkp_ui_icons.h>

namespace ui_manager
{

namespace
{

constexpr std::int32_t band_bar_width = JKP_TARE_BAR_X1 - JKP_TARE_BAR_X0 + 1;

/** @return The peak's value label, after its rule and its "peak" label. */
lv_obj_t *peak_row( lv_obj_t *screen )
{
    rect( screen, lv_color_white(), JKP_RULE_X0, JKP_RULE2_Y, JKP_RULE_X1 - JKP_RULE_X0 + 1, 1 );
    lv_label_set_text( text( screen, jkp_font_text_16, Align::left, JKP_PEAK_LABEL_X, JKP_PEAK_BASELINE ), "peak" );
    return text( screen, jkp_font_text_16, Align::right, JKP_PEAK_VALUE_RIGHT, JKP_PEAK_BASELINE );
}

char const *band_text( ui_model::BandText text )
{
    switch( text ) {
    case ui_model::BandText::taring:
        return "taring";
    case ui_model::BandText::hold_still:
        return "hold still";
    case ui_model::BandText::zeroed:
        return "zeroed";
    case ui_model::BandText::not_steady:
        return "not steady";
    case ui_model::BandText::calibrating:
        return "calibrating";
    case ui_model::BandText::turning_off:
        return "turning off";
    }

    return "";
}

} // namespace

LiveScreen::LiveScreen( lv_obj_t *screen )
    : status_{ screen }
    , value_{ text( screen, jkp_font_big_55, Align::right, JKP_VALUE_RIGHT, JKP_VALUE_BASELINE ) }
    , over_{ text( screen, jkp_font_big_55, Align::centre, centre, JKP_VALUE_BASELINE ) }
    , unit_{ text( screen, jkp_font_text_16, Align::right, JKP_UNIT_RIGHT, JKP_UNIT_BASELINE ) }
    , peak_{ peak_row( screen ) }
    , band_{ rect( screen, lv_color_white(), 0, JKP_TOAST_Y, panel_size, JKP_TOAST_H ) }
    , band_text_{ text( band_, jkp_font_text_16, Align::centre, centre, JKP_TOAST_BASELINE - JKP_TOAST_Y ) }
    , band_bar_{ rect( band_, lv_color_black(), JKP_TARE_BAR_X0, JKP_TARE_BAR_Y - JKP_TOAST_Y, band_bar_width, 2 ) }
{
    blank( screen );
    lv_label_set_text( over_, "OVER" );
    lv_obj_set_style_text_color( band_text_, lv_color_black(), LV_PART_MAIN );
    hide_band();
    set_unit( unit_shown_ );
}

void LiveScreen::set_unit( number_format::Unit unit )
{
    unit_shown_ = unit;
    lv_label_set_text( unit_, unit == number_format::Unit::kg ? "kg" : "lb" );
    show_value();
    show_peak();
}

void LiveScreen::set_value( float kg )
{
    value_kg_ = kg;
    show_value();
}

void LiveScreen::set_peak( float kg )
{
    peak_kg_ = kg;
    show_peak();
}

void LiveScreen::show_band( ui_model::BandText text )
{
    lv_label_set_text( band_text_, band_text( text ) );
    set_visible( band_, true );
}

void LiveScreen::hide_band()
{
    set_visible( band_, false );
    set_band_bar( std::nullopt );
}

void LiveScreen::set_band_bar( std::optional<float> fraction )
{
    auto const width = fraction ? std::lround( band_bar_width * std::clamp( *fraction, 0.0F, 1.0F ) ) : 0;
    lv_obj_set_width( band_bar_, static_cast<std::int32_t>( width ) );
    set_visible( band_bar_, width > 0 );
}

void LiveScreen::show_value()
{
    auto const over = value_kg_ > capacity_kg;
    set_visible( over_, over );
    set_visible( value_, !over );
    set_visible( unit_, !over );
    set_text( value_, number_format::format( value_kg_, unit_shown_ ).view() );
}

void LiveScreen::show_peak()
{
    set_text( peak_, number_format::format( peak_kg_, unit_shown_ ).view() );
}

} // namespace ui_manager
