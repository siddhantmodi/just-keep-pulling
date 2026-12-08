/**
 * @file status_bar.cpp
 * @brief The status bar at the top of a screen.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "status_bar.hpp"

#include "widgets.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <jkp_ui_icons.h>

namespace ui_manager
{

namespace
{

constexpr std::array<lv_image_dsc_t const *, JKP_BATT_FILL_MAX + 1> battery_icons{
    &icon_batt_00, &icon_batt_01, &icon_batt_02, &icon_batt_03, &icon_batt_04, &icon_batt_05, &icon_batt_06, &icon_batt_07, &icon_batt_08,
    &icon_batt_09, &icon_batt_10, &icon_batt_11, &icon_batt_12, &icon_batt_13, &icon_batt_14, &icon_batt_15, &icon_batt_16 };

} // namespace

StatusBar::StatusBar( lv_obj_t *parent )
    : bluetooth_{ image( parent, icon_bt, JKP_BT_X, JKP_BT_Y ) }
    , bolt_{ image( parent, icon_bolt, JKP_BOLT_X, JKP_BOLT_Y ) }
    , battery_{ image( parent, icon_batt_00, JKP_BATT_X, JKP_BATT_Y ) }
{
    rect( parent, lv_color_white(), JKP_RULE_X0, JKP_RULE1_Y, JKP_RULE_X1 - JKP_RULE_X0 + 1, 1 );
    show();
}

void StatusBar::set( ui_model::Status status )
{
    status_ = status;
    auto const level = std::min<std::size_t>( status.battery_level, battery_icons.size() - 1 );
    lv_image_set_src( battery_, battery_icons.at( level ) );
    show();
}

void StatusBar::blink( bool on )
{
    on_ = on;
    show();
}

void StatusBar::show()
{
    set_visible( bluetooth_, on_ || !status_.bluetooth_blinks );
    set_visible( battery_, on_ || !status_.battery_blinks );
    set_visible( bolt_, status_.bolt );
}

} // namespace ui_manager
