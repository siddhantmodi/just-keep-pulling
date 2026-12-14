/**
 * @file ui_manager.cpp
 * @brief The UI manager's plumbing: a zbus listener feeding its event queue,
 *        and the thread that hands events to ui_manager::Ui and runs LVGL's
 *        timers, sleeping until the next event, timer or deadline.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "ui_manager.hpp"

#include "channels.hpp"
#include "device_model.hpp"
#include "firmware_update.hpp"
#include "ui.hpp"

#include <zephyr/app_version.h>
#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/zbus/zbus.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <fw/queue_ref.hpp>
#include <lvgl.h>
#include <lvgl_zephyr.h>
#include <optional>
#include <type_traits>

LOG_MODULE_DECLARE( ui_manager, CONFIG_APP_UI_MANAGER_LOG_LEVEL );

namespace
{

struct Event {
    enum class Type : std::uint8_t {
        mode,        // the device's mode changed (mode)
        action,      // the device did something (action)
        ble,         // a client connected or disconnected (flag)
        battery,     // a battery reading (battery)
        calibration, // the calibration state changed (flag: measuring a point)
        tare,        // a tare started or ended (tare)
        force,       // a reading for the display (force)
        power,       // the power manager's state (power)
        update,      // a firmware upload's progress (update)
    };

    Type type;
    device_model::Mode mode;
    device_model::Action action;
    bool flag;
    ui_manager::Battery battery;
    channels::TareStatus tare;
    channels::Force force;
    channels::PowerStatus power;
    firmware_update::State update;
};

static_assert( std::is_trivially_copyable_v<Event>, "events are copied through a k_msgq" );
static_assert( ui_manager::flow_timing.gg < channels::power_off_grace, "gg, then white, before ship mode" );
static_assert( ui_manager::flow_timing.battery_low < channels::battery_low_grace, "charge me, then white, before ship mode" );
static_assert( ui_manager::band_timing.auto_off_warning == channels::auto_off_warning_time );
static_assert( ui_manager::hold_fill.count() == CONFIG_APP_BUTTON_LONG_PRESS_COMPLETE_MS - CONFIG_APP_BUTTON_LONG_PRESS_START_MS );

} // namespace

// NOLINTNEXTLINE(modernize-avoid-c-arrays): the Zephyr macro declares the queue's buffer.
K_MSGQ_DEFINE( ui_manager_events_msgq, sizeof( Event ), CONFIG_APP_UI_MANAGER_QUEUE_DEPTH, alignof( Event ) );

namespace
{

const struct device *const display = DEVICE_DT_GET( DT_CHOSEN( zephyr_display ) );

constinit fw::QueueRef<Event> events{ ui_manager_events_msgq };
constinit std::atomic<std::uint32_t> dropped_events{ 0 };
constinit bool after_update{ false }; // set by start() before the thread runs

ui_manager::Ui &ui()
{
    static ui_manager::Ui instance{ APP_VERSION_STRING };
    return instance;
}

std::chrono::milliseconds now()
{
    return std::chrono::milliseconds{ k_uptime_get() };
}

void post( const Event &event )
{
    if( !events.put( event, K_NO_WAIT ) ) {
        dropped_events.fetch_add( 1, std::memory_order_relaxed );
    }
}

ui_manager::Battery battery_of( const channels::Battery &battery )
{
    return {
        .percent = battery.percent, .external_power = battery.status.external_power, .charged = battery.status.charge == hal::ChargeState::complete };
}

/**
 * @brief zbus listener: runs in the publisher's thread with the channel locked,
 *        so it only copies the message into the event queue and returns.
 */
void on_message( const zbus_channel *chan )
{
    if( channels::device_mode.is( chan ) ) {
        post( { .type = Event::Type::mode, .mode = channels::device_mode.const_msg().mode } );
    } else if( channels::device_action.is( chan ) ) {
        post( { .type = Event::Type::action, .action = channels::device_action.const_msg().action } );
    } else if( channels::ble.is( chan ) ) {
        post( { .type = Event::Type::ble, .flag = channels::ble.const_msg().connected } );
    } else if( channels::battery.is( chan ) ) {
        post( { .type = Event::Type::battery, .battery = battery_of( channels::battery.const_msg() ) } );
    } else if( channels::calibration_state.is( chan ) ) {
        auto const measuring = channels::calibration_state.const_msg().status == channels::CalibrationStatus::measuring;
        post( { .type = Event::Type::calibration, .flag = measuring } );
    } else if( channels::tare_state.is( chan ) ) {
        post( { .type = Event::Type::tare, .tare = channels::tare_state.const_msg().status } );
    } else if( channels::force.is( chan ) ) {
        post( { .type = Event::Type::force, .force = channels::force.const_msg() } );
    } else if( channels::power_state.is( chan ) ) {
        post( { .type = Event::Type::power, .power = channels::power_state.const_msg().status } );
    } else if( channels::update.is( chan ) ) {
        post( { .type = Event::Type::update, .update = channels::update.const_msg() } );
    }
}

} // namespace

ZBUS_LISTENER_DEFINE( ui_manager_listener, on_message );
ZBUS_CHAN_ADD_OBS( device_mode_chan, ui_manager_listener, 0 );
ZBUS_CHAN_ADD_OBS( device_action_chan, ui_manager_listener, 0 );
ZBUS_CHAN_ADD_OBS( ble_chan, ui_manager_listener, 0 );
ZBUS_CHAN_ADD_OBS( battery_chan, ui_manager_listener, 0 );
ZBUS_CHAN_ADD_OBS( calibration_state_chan, ui_manager_listener, 0 );
ZBUS_CHAN_ADD_OBS( tare_state_chan, ui_manager_listener, 0 );
ZBUS_CHAN_ADD_OBS( force_chan, ui_manager_listener, 0 );
ZBUS_CHAN_ADD_OBS( power_state_chan, ui_manager_listener, 0 );
ZBUS_CHAN_ADD_OBS( update_chan, ui_manager_listener, 0 );

namespace
{

void handle_power( channels::PowerStatus status )
{
    switch( status ) {
    case channels::PowerStatus::on:
        ui().on_auto_off_cancelled( now() );
        return;
    case channels::PowerStatus::auto_off_warning:
        ui().on_auto_off_warning( now() );
        return;
    case channels::PowerStatus::powering_off:
        ui().on_power_off( now() );
        return;
    case channels::PowerStatus::battery_low:
        ui().on_battery_low( now() );
        return;
    case channels::PowerStatus::power_off_failed:
        ui().on_power_off_failed( now() );
        return;
    }
}

void handle( const Event &event )
{
    switch( event.type ) {
    case Event::Type::mode:
        ui().on_mode( event.mode, now() );
        return;
    case Event::Type::action:
        ui().on_action( event.action, now() );
        return;
    case Event::Type::ble:
        ui().on_ble( event.flag );
        return;
    case Event::Type::battery:
        ui().on_battery( event.battery );
        return;
    case Event::Type::calibration:
        ui().on_calibrating( event.flag, now() );
        return;
    case Event::Type::tare:
        if( event.tare == channels::TareStatus::running ) {
            ui().on_tare_started( now() );
        } else {
            ui().on_tare_finished( event.tare == channels::TareStatus::tared, now() );
        }

        return;
    case Event::Type::force:
        ui().on_force( event.force.kg, event.force.peak_kg );
        return;
    case Event::Type::power:
        handle_power( event.power );
        return;
    case Event::Type::update:
        if( event.update.status == firmware_update::Status::running ) {
            ui().on_update_progress( event.update.percent );
        } else {
            ui().on_update_finished( event.update.status == firmware_update::Status::restarting, now() );
        }

        return;
    }
}

/** @brief Until LVGL's next timer or the UI's deadline, whichever is sooner. */
k_timeout_t wait( std::uint32_t lvgl_ms )
{
    std::optional<std::chrono::milliseconds> wait;
    if( lvgl_ms != LV_NO_TIMER_READY ) {
        wait = std::chrono::milliseconds{ lvgl_ms };
    }

    if( auto const due = ui().deadline() ) {
        auto const left = std::max( *due - now(), std::chrono::milliseconds{ 0 } );
        wait = wait ? std::min( *wait, left ) : left;
    }

    return wait ? K_MSEC( wait->count() ) : K_FOREVER;
}

void run( void * /*p1*/, void * /*p2*/, void * /*p3*/ )
{
    ui().start( after_update );
    std::uint32_t next_ms = lv_timer_handler();
    // The panel shows nothing until blanking is off: the Sharp panel's DISP pin.
    if( int const rc = display_blanking_off( display ); rc != 0 ) {
        LOG_ERR( "Display blanking off failed: %d", rc );
    }

    while( true ) {
        // All that's queued before drawing, so a change sent as two events draws once.
        for( auto event = events.get( wait( next_ms ) ); event; event = events.get( K_NO_WAIT ) ) {
            handle( *event );
        }

        ui().on_deadline( now() );
        next_ms = lv_timer_handler();
        if( auto const dropped = dropped_events.exchange( 0, std::memory_order_relaxed ); dropped != 0 ) {
            LOG_WRN( "event queue full, %u events dropped", static_cast<unsigned>( dropped ) );
        }
    }
}

} // namespace

// Created suspended until start().
// NOLINTNEXTLINE(modernize-avoid-c-arrays): the Zephyr macro declares the thread's stack.
K_THREAD_DEFINE( ui_manager_thread, CONFIG_APP_UI_MANAGER_STACK_SIZE, run, nullptr, nullptr, nullptr, CONFIG_APP_UI_MANAGER_PRIORITY, 0,
                 SYS_FOREVER_MS );

namespace ui_manager
{

fw::Result<> start( bool after_update_boot )
{
    after_update = after_update_boot;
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
