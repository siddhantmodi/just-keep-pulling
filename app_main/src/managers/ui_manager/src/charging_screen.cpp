/**
 * @file charging_screen.cpp
 * @brief The charging screen.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "charging_screen.hpp"

#include "widgets.hpp"

#include <jkp_ui_icons.h>

namespace ui_manager
{

ChargingScreen::ChargingScreen( lv_obj_t *screen )
    : status_{ screen }
    , percent_{ text( screen, jkp_font_big_55, Align::right, JKP_VALUE_RIGHT, JKP_VALUE_BASELINE ) }
{
    blank( screen );
    lv_label_set_text( text( screen, jkp_font_text_16, Align::right, JKP_UNIT_RIGHT, JKP_UNIT_BASELINE ), "%" );
    rule( screen, JKP_RULE2_Y );
    lv_label_set_text( text( screen, jkp_font_text_16, Align::centre, centre, JKP_PEAK_BASELINE ), "unplug to use" );
    set_percent( 0 );
}

void ChargingScreen::set_percent( std::uint8_t percent )
{
    lv_label_set_text_fmt( percent_, "%u", static_cast<unsigned>( percent ) );
}

} // namespace ui_manager
