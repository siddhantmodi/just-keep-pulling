/**
 * @file status_bar.hpp
 * @brief The status bar at the top of a screen: Bluetooth, the bolt, the
 *        battery and the rule under them (UI spec: Status icons).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "ui_status.hpp"

#include <lvgl.h>

namespace ui_manager
{

class StatusBar
{
public:
    explicit StatusBar( lv_obj_t *parent );

    void set( ui_model::Status status );

    /** @brief The 1 Hz blink's phase: off hides the blinking icons. */
    void blink( bool on );

private:
    void show();

    lv_obj_t *bluetooth_;
    lv_obj_t *bolt_;
    lv_obj_t *battery_;
    ui_model::Status status_{};
    bool on_{ true };
};

} // namespace ui_manager
