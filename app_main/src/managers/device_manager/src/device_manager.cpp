/**
 * @file device_manager.cpp
 * @brief The device manager's plumbing: a zbus listener and a deadline timer
 *        feeding its event queue, and the thread that hands events to
 *        device_model::Device and publishes its mode and actions.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "device_manager.hpp"

#include "channels.hpp"
#include "device_model.hpp"
#include "firmware_update.hpp"
#include "gesture.hpp"

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/zbus/zbus.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <fw/queue_ref.hpp>
#include <optional>
#include <type_traits>

LOG_MODULE_REGISTER( device_manager, CONFIG_APP_DEVICE_MANAGER_LOG_LEVEL );

namespace
{

struct Event {
    enum class Type : std::uint8_t {
        gesture,      // a button gesture (gesture)
        usb,          // a battery reading (active: external power)
        calibrating,  // the calibration state changed (active: measuring a point)
        tare,         // a tare's progress (tare)
        warning,      // the auto-off warning
        powering_off, // by the button, auto-off or a low battery
        power_on,     // the warning cancelled, or a power-off failed or stopped by USB
        update,       // a firmware upload's progress (update)
        deadline,     // the deadline timer
    };

    Type type;
    gesture::Gesture gesture;
    bool active;
    channels::TareStatus tare;
    firmware_update::Status update;
};

static_assert( std::is_trivially_copyable_v<Event>, "events are copied through a k_msgq" );

} // namespace

// NOLINTNEXTLINE(modernize-avoid-c-arrays): the Zephyr macro declares the queue's buffer.
K_MSGQ_DEFINE( device_manager_events_msgq, sizeof( Event ), CONFIG_APP_DEVICE_MANAGER_QUEUE_DEPTH, alignof( Event ) );

namespace
{

using device_model::Action;
using device_model::Device;

constinit fw::QueueRef<Event> events{ device_manager_events_msgq };
constinit std::atomic<std::uint32_t> dropped_events{ 0 };

Device &model()
{
    static Device instance{ { .settle = std::chrono::milliseconds{ CONFIG_APP_DEVICE_MANAGER_SETTLE_MS } } };
    return instance;
}

std::chrono::milliseconds now()
{
    return std::chrono::milliseconds{ k_uptime_get() };
}

/** @brief Queue @p event without waiting: from the timer (interrupt context) and zbus listeners. */
void post( const Event &event )
{
    if( !events.put( event, K_NO_WAIT ) ) {
        dropped_events.fetch_add( 1, std::memory_order_relaxed );
    }
}

void on_deadline_timer( k_timer * /*timer*/ )
{
    post( { .type = Event::Type::deadline } );
}

/**
 * @brief zbus listener: runs in the publisher's thread with the channel locked,
 *        so it only copies the message into the event queue and returns.
 */
void on_message( const zbus_channel *chan )
{
    if( channels::button.is( chan ) ) {
        post( { .type = Event::Type::gesture, .gesture = channels::button.const_msg().gesture } );
    } else if( channels::battery.is( chan ) ) {
        post( { .type = Event::Type::usb, .active = channels::battery.const_msg().status.external_power } );
    } else if( channels::calibration_state.is( chan ) ) {
        auto const measuring = channels::calibration_state.const_msg().status == channels::CalibrationStatus::measuring;
        post( { .type = Event::Type::calibrating, .active = measuring } );
    } else if( channels::tare_state.is( chan ) ) {
        post( { .type = Event::Type::tare, .tare = channels::tare_state.const_msg().status } );
    } else if( channels::power_state.is( chan ) ) {
        switch( channels::power_state.const_msg().status ) {
        case channels::PowerStatus::on:
        case channels::PowerStatus::power_off_failed:
            post( { .type = Event::Type::power_on } );
            break;
        case channels::PowerStatus::auto_off_warning:
            post( { .type = Event::Type::warning } );
            break;
        case channels::PowerStatus::powering_off:
        case channels::PowerStatus::battery_low:
            post( { .type = Event::Type::powering_off } );
            break;
        }
    } else if( channels::update.is( chan ) ) {
        post( { .type = Event::Type::update, .update = channels::update.const_msg().status } );
    }
}

} // namespace

K_TIMER_DEFINE( device_manager_deadline_timer, on_deadline_timer, nullptr );

ZBUS_LISTENER_DEFINE( device_manager_listener, on_message );
ZBUS_CHAN_ADD_OBS( button_chan, device_manager_listener, 0 );
ZBUS_CHAN_ADD_OBS( battery_chan, device_manager_listener, 0 );
ZBUS_CHAN_ADD_OBS( calibration_state_chan, device_manager_listener, 0 );
ZBUS_CHAN_ADD_OBS( tare_state_chan, device_manager_listener, 0 );
ZBUS_CHAN_ADD_OBS( power_state_chan, device_manager_listener, 0 );
ZBUS_CHAN_ADD_OBS( update_chan, device_manager_listener, 0 );

namespace
{

void schedule_deadline()
{
    auto const due = model().deadline();
    if( !due ) {
        k_timer_stop( &device_manager_deadline_timer );
        return;
    }

    auto const wait = std::max( *due - now(), std::chrono::milliseconds{ 0 } );
    k_timer_start( &device_manager_deadline_timer, K_MSEC( wait.count() ), K_NO_WAIT );
}

std::optional<Action> handle( const Event &event )
{
    switch( event.type ) {
    case Event::Type::gesture:
        return model().on_gesture( event.gesture );
    case Event::Type::usb:
        return model().on_usb( event.active );
    case Event::Type::calibrating:
        model().on_calibrating( event.active );
        return std::nullopt;
    case Event::Type::tare:
        if( event.tare == channels::TareStatus::running ) {
            model().on_tare_started();
            return std::nullopt;
        }

        return model().on_tare_finished( event.tare == channels::TareStatus::tared );
    case Event::Type::warning:
        model().on_auto_off_warning();
        return std::nullopt;
    case Event::Type::powering_off:
        model().on_powering_off();
        return std::nullopt;
    case Event::Type::power_on:
        model().on_power_on();
        return std::nullopt;
    case Event::Type::update:
        if( event.update == firmware_update::Status::running ) {
            model().on_update_started();
        } else {
            model().on_update_finished( event.update == firmware_update::Status::restarting );
        }

        return std::nullopt;
    case Event::Type::deadline:
        return model().on_deadline( now() );
    }

    return std::nullopt;
}

void run( void * /*p1*/, void * /*p2*/, void * /*p3*/ )
{
    auto mode = model().mode();
    while( true ) {
        auto event = events.get( K_FOREVER );
        if( !event ) {
            continue;
        }

        if( auto const action = handle( *event ) ) {
            LOG_INF( "action %u", static_cast<unsigned>( *action ) );
            if( auto ret = channels::device_action.publish( { .action = *action }, channels::lock_timeout ); !ret ) {
                LOG_ERR( "action publish failed: %d", fw::err::to_zephyr( ret.error() ) );
            }
        }

        if( model().mode() != mode ) {
            mode = model().mode();
            LOG_INF( "mode %u", static_cast<unsigned>( mode ) );
            if( auto ret = channels::device_mode.publish( { .mode = mode }, channels::lock_timeout ); !ret ) {
                LOG_ERR( "mode publish failed: %d", fw::err::to_zephyr( ret.error() ) );
            }
        }

        schedule_deadline();
        if( auto const dropped = dropped_events.exchange( 0, std::memory_order_relaxed ); dropped != 0 ) {
            LOG_WRN( "event queue full, %u events dropped", static_cast<unsigned>( dropped ) );
        }
    }
}

} // namespace

// Created suspended; start() runs it once the power manager has read the battery.
// NOLINTNEXTLINE(modernize-avoid-c-arrays): the Zephyr macro declares the thread's stack.
K_THREAD_DEFINE( device_manager_thread, CONFIG_APP_DEVICE_MANAGER_STACK_SIZE, run, nullptr, nullptr, nullptr, CONFIG_APP_DEVICE_MANAGER_PRIORITY, 0,
                 SYS_FOREVER_MS );

namespace device_manager
{

void start()
{
    model().start( now() );
    if( auto const battery = channels::battery.read( channels::lock_timeout ) ) {
        static_cast<void>( model().on_usb( battery->status.external_power ) );
    }

    schedule_deadline();
    k_thread_start( device_manager_thread );
}

} // namespace device_manager
