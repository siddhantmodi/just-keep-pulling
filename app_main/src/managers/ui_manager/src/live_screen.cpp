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
constexpr std::uint32_t band_slide_ms = 200;
constexpr std::uint32_t peak_count_ms = 500;

std::int32_t grams( float kg )
{
    return static_cast<std::int32_t>( std::lround( kg * 1000.0F ) );
}

std::int32_t bar_width( float fraction )
{
    return static_cast<std::int32_t>( std::lround( band_bar_width * std::clamp( fraction, 0.0F, 1.0F ) ) );
}

void set_y( void *obj, std::int32_t y )
{
    lv_obj_set_y( static_cast<lv_obj_t *>( obj ), y );
}

void set_bar_width( void *obj, std::int32_t width )
{
    lv_obj_set_width( static_cast<lv_obj_t *>( obj ), width );
    set_visible( static_cast<lv_obj_t *>( obj ), width > 0 );
}

void hide_band_obj( lv_anim_t *anim )
{
    set_visible( static_cast<lv_obj_t *>( anim->var ), false );
}

void slide( lv_obj_t *band, std::int32_t to, lv_anim_path_cb_t path, lv_anim_completed_cb_t completed )
{
    // Until a new screen is laid out, the band reads y 0.
    lv_obj_update_layout( band );
    lv_anim_t anim;
    lv_anim_init( &anim );
    lv_anim_set_var( &anim, band );
    lv_anim_set_exec_cb( &anim, set_y );
    lv_anim_set_values( &anim, lv_obj_get_y( band ), to );
    lv_anim_set_duration( &anim, band_slide_ms );
    lv_anim_set_path_cb( &anim, path );
    lv_anim_set_completed_cb( &anim, completed );
    lv_anim_start( &anim );
}

/** @return The peak's value label, after its rule and its "peak" label. */
lv_obj_t *peak_row( lv_obj_t *screen )
{
    rule( screen, JKP_RULE2_Y );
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

LiveScreen::~LiveScreen()
{
    lv_anim_delete( this, nullptr );
}

void LiveScreen::set_unit( number_format::Unit unit )
{
    unit_shown_ = unit;
    set_text( unit_, number_format::symbol( unit ) );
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
    lv_anim_delete( this, show_counted_peak );
    peak_kg_ = kg;
    show_peak();
}

void LiveScreen::count_peak_to( float kg )
{
    lv_anim_delete( this, show_counted_peak );
    lv_anim_t anim;
    lv_anim_init( &anim );
    lv_anim_set_var( &anim, this );
    lv_anim_set_exec_cb( &anim, show_counted_peak );
    lv_anim_set_values( &anim, grams( peak_kg_ ), grams( kg ) );
    lv_anim_set_duration( &anim, peak_count_ms );
    lv_anim_set_path_cb( &anim, lv_anim_path_ease_in_out );
    lv_anim_start( &anim );
}

void LiveScreen::show_counted_peak( void *screen, std::int32_t grams )
{
    auto *const live = static_cast<LiveScreen *>( screen );
    live->peak_kg_ = static_cast<float>( grams ) / 1000.0F;
    live->show_peak();
}

void LiveScreen::show_band( ui_model::BandText text )
{
    lv_anim_delete( band_, set_y );
    lv_obj_set_y( band_, JKP_TOAST_Y );
    set_visible( band_, true );
    set_band_text( text );
}

void LiveScreen::slide_band_in( ui_model::BandText text )
{
    set_band_text( text );
    set_visible( band_, true );
    slide( band_, JKP_TOAST_Y, lv_anim_path_ease_out, nullptr );
}

void LiveScreen::set_band_text( ui_model::BandText text )
{
    lv_label_set_text( band_text_, band_text( text ) );
}

void LiveScreen::hide_band()
{
    lv_anim_delete( band_, set_y );
    lv_obj_set_y( band_, panel_size );
    set_visible( band_, false );
    set_band_bar( std::nullopt );
}

void LiveScreen::slide_band_out()
{
    slide( band_, panel_size, lv_anim_path_ease_in_out, hide_band_obj );
}

void LiveScreen::set_band_bar( std::optional<float> fraction )
{
    lv_anim_delete( band_bar_, set_bar_width );
    set_bar_width( band_bar_, fraction ? bar_width( *fraction ) : 0 );
}

void LiveScreen::run_band_bar( float from, float to, std::chrono::milliseconds duration )
{
    set_band_bar( from );
    lv_anim_t anim;
    lv_anim_init( &anim );
    lv_anim_set_var( &anim, band_bar_ );
    lv_anim_set_exec_cb( &anim, set_bar_width );
    lv_anim_set_values( &anim, bar_width( from ), bar_width( to ) );
    lv_anim_set_duration( &anim, static_cast<std::uint32_t>( duration.count() ) );
    lv_anim_set_path_cb( &anim, lv_anim_path_linear );
    lv_anim_start( &anim );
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
