/**
 * @file updating_screen.cpp
 * @brief The updating screen: the status bar, the upload's progress and "keep phone close".
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "updating_screen.hpp"

#include "widgets.hpp"

#include <jkp_ui_icons.h>

namespace ui_manager
{

UpdatingScreen::UpdatingScreen( lv_obj_t *screen )
    : status_{ screen }
    , bar_{ progress_bar( screen, JKP_UPD_BAR_Y ) }
    , percent_{ text( screen, jkp_font_text_16, Align::centre, centre, JKP_UPD_PCT_BASELINE ) }
{
    blank( screen );
    lv_label_set_text( text( screen, jkp_font_text_16, Align::centre, centre, JKP_UPD_TITLE_BASELINE ), "updating" );
    rule( screen, JKP_RULE2_Y );
    lv_label_set_text( text( screen, jkp_font_text_16, Align::centre, centre, JKP_PEAK_BASELINE ), "keep phone close" );
    set_percent( 0 );
}

void UpdatingScreen::set_percent( std::uint8_t percent )
{
    lv_bar_set_value( bar_, percent, LV_ANIM_OFF );
    lv_label_set_text_fmt( percent_, "%u%%", static_cast<unsigned>( percent ) );
}

} // namespace ui_manager
