/**
 * @file ui_manager.cpp
 * @brief The UI manager: starts LVGL, then its thread runs LVGL's timers and sleeps until the next one is due.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "ui_manager.hpp"

#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <cstdint>
#include <lvgl.h>
#include <lvgl_zephyr.h>

LOG_MODULE_REGISTER( ui_manager, CONFIG_APP_UI_MANAGER_LOG_LEVEL );

namespace
{

const struct device *const display = DEVICE_DT_GET( DT_CHOSEN( zephyr_display ) );

/** @brief A placeholder until the screens from the UI spec are built. */
void draw_placeholder()
{
    lv_obj_t *const screen = lv_screen_active();
    lv_obj_set_style_bg_color( screen, lv_color_black(), LV_PART_MAIN );
    lv_obj_set_style_bg_opa( screen, LV_OPA_COVER, LV_PART_MAIN );

    lv_obj_t *const label = lv_label_create( screen );
    lv_label_set_text( label, "JustKeepPulling" );
    lv_obj_set_style_text_color( label, lv_color_white(), LV_PART_MAIN );
    lv_obj_center( label );
}

void run( void * /*p1*/, void * /*p2*/, void * /*p3*/ )
{
    draw_placeholder();
    std::uint32_t next_ms = lv_timer_handler();
    // The panel shows nothing until blanking is off: the Sharp panel's DISP pin.
    if( int const rc = display_blanking_off( display ); rc != 0 ) {
        LOG_ERR( "Display blanking off failed: %d", rc );
    }

    while( true ) {
        k_sleep( next_ms == LV_NO_TIMER_READY ? K_FOREVER : K_MSEC( next_ms ) );
        next_ms = lv_timer_handler();
    }
}

} // namespace

// Created suspended until start().
// NOLINTNEXTLINE(modernize-avoid-c-arrays): the Zephyr macro declares the thread's stack.
K_THREAD_DEFINE( ui_manager_thread, CONFIG_APP_UI_MANAGER_STACK_SIZE, run, nullptr, nullptr, nullptr, CONFIG_APP_UI_MANAGER_PRIORITY, 0,
                 SYS_FOREVER_MS );

namespace ui_manager
{

fw::Result<> start()
{
    if( !device_is_ready( display ) ) {
        return std::unexpected( std::errc::no_such_device );
    }

    // LVGL takes the pixel format from the display when it starts.
    if( auto ret = fw::err::check( display_set_pixel_format( display, PIXEL_FORMAT_MONO01 ) ); !ret ) {
        return ret;
    }

    if( auto ret = fw::err::check( lvgl_init() ); !ret ) {
        return ret;
    }

    k_thread_start( ui_manager_thread );
    return {};
}

} // namespace ui_manager
