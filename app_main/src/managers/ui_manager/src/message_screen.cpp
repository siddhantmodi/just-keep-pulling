/**
 * @file message_screen.cpp
 * @brief A two-line message under the status bar.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "message_screen.hpp"

#include "widgets.hpp"

#include <jkp_ui_icons.h>

namespace ui_manager
{

MessageScreen::MessageScreen( lv_obj_t *screen, const char *first, const char *second )
    : status_{ screen }
{
    blank( screen );
    lv_label_set_text( text( screen, jkp_font_text_16, Align::centre, centre, JKP_MSG2_A_BASELINE ), first );
    lv_label_set_text( text( screen, jkp_font_text_16, Align::centre, centre, JKP_MSG2_B_BASELINE ), second );
}

} // namespace ui_manager
