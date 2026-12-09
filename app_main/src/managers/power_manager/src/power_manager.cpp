/**
 * @file power_manager.cpp
 * @brief The power manager's plumbing: timers, a zbus listener and the PMIC's
 *        USB callback feeding its event queue, and the thread that hands
 *        events to power_manager::Power (battery), power_manager::Activity
 *        (inactivity) and power_manager::Shutdown, which both start. The fuel
 *        gauge is Nordic's library where it is built, else the voltage curve
 *        (native_sim).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "power_manager.hpp"

#include "activity.hpp"
#include "ble_svc.hpp"
#include "channels.hpp"
#include "event.hpp"
#include "firmware_update.hpp"
#include "gauge.hpp"
#include "indicator.hpp"
#include "led_svc.hpp"
#include "pmic_svc.hpp"
#include "power.hpp"
#include "shutdown.hpp"

#include <zephyr/devicetree.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/zbus/zbus.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <fw/queue_ref.hpp>
#include <optional>
#if defined( CONFIG_NRF_FUEL_GAUGE )
#include <hal/zephyr/nrf_fuel_gauge.hpp>
#else
#include "curve_gauge.hpp"
#endif

LOG_MODULE_DECLARE( power_manager, CONFIG_APP_POWER_MANAGER_LOG_LEVEL );

// NOLINTNEXTLINE(modernize-avoid-c-arrays): the Zephyr macro declares the queue's buffer.
K_MSGQ_DEFINE( power_manager_events_msgq, sizeof( power_manager::Event ), CONFIG_APP_POWER_MANAGER_QUEUE_DEPTH, alignof( power_manager::Event ) );

namespace
{

using power_manager::Event;

#if defined( CONFIG_NRF_FUEL_GAUGE )
/** @brief Nordic's model of the LiPol LP602760, a 1000 mAh cell like the one fitted. */
const battery_model battery_model_lp602760{
#include "battery_model_lp602760.inc"
};

constexpr std::uint32_t charge_microamps = DT_PROP( DT_ALIAS( pmic_charger ), current_microamp );
constexpr std::uint32_t term_microamps = charge_microamps / 100 * DT_PROP_OR( DT_ALIAS( pmic_charger ), term_current_percent, 10 );
constinit hal::zephyr::NrfFuelGauge fuel_gauge{ battery_model_lp602760, charge_microamps, term_microamps };
#else
constinit power_manager::CurveGauge fuel_gauge{};
#endif
constinit power_manager::Gauge gauge{ fuel_gauge };

/** @brief The production logic, built on first use: its dependencies come from other files, so it cannot be constinit. */
power_manager::Shutdown &shutdown()
{
    static power_manager::Shutdown instance{ pmic_svc::pmic(), ble_svc::client(), gauge };
    return instance;
}

power_manager::Power &power()
{
    static power_manager::Power instance{ pmic_svc::pmic(), ble_svc::client(), gauge, shutdown() };
    return instance;
}

power_manager::Indicator &indicator()
{
    static power_manager::Indicator instance{ led_svc::led() };
    return instance;
}

power_manager::Activity &activity()
{
    static power_manager::Activity instance{ shutdown(),
                                             { .disconnected = std::chrono::seconds{ CONFIG_APP_POWER_MANAGER_IDLE_TIMEOUT_S },
                                               .connected = std::chrono::seconds{ CONFIG_APP_POWER_MANAGER_CONNECTED_IDLE_TIMEOUT_S } } };
    return instance;
}

constinit fw::QueueRef<Event> events{ power_manager_events_msgq };
constinit std::atomic<std::uint32_t> dropped_events{ 0 };
constinit bool pmic_started{ false }; // set by start() before the thread runs

/** @brief From USB coming or going to the battery reading: one reading for a bouncing connector. */
constexpr std::chrono::milliseconds usb_settle{ 100 };

std::chrono::milliseconds now()
{
    return std::chrono::milliseconds{ k_uptime_get() };
}

/** @brief Queue @p event without waiting: from timers (interrupt context) and zbus listeners. */
void post( const Event &event )
{
    if( !events.put( event, K_NO_WAIT ) ) {
        dropped_events.fetch_add( 1, std::memory_order_relaxed );
    }
}

void on_battery_timer( k_timer * /*timer*/ )
{
    post( Event::of( Event::Type::battery_check ) );
}

void on_activity_timer( k_timer * /*timer*/ )
{
    post( Event::of( Event::Type::activity_check ) );
}

void on_shutdown_timer( k_timer * /*timer*/ )
{
    post( Event::of( Event::Type::shutdown_check ) );
}

void on_usb_change()
{
    post( Event::of( Event::Type::usb ) );
}

/**
 * @brief zbus listener: runs in the publisher's thread with the channel locked,
 *        so it only copies the message into the event queue and returns.
 */
void on_message( const zbus_channel *chan )
{
    if( channels::progressor_command.is( chan ) ) {
        post( Event::command_from( channels::progressor_command.const_msg().opcode ) );
    } else if( channels::config_command.is( chan ) ) {
        post( Event::of( Event::Type::configuration ) );
    } else if( channels::ble.is( chan ) ) {
        post( Event::change( Event::Type::ble, channels::ble.const_msg().connected ) );
    } else if( channels::measurement_state.is( chan ) ) {
        post( Event::change( Event::Type::measurement_state, channels::measurement_state.const_msg().measuring ) );
    } else if( channels::pull.is( chan ) ) {
        post( Event::of( Event::Type::pull ) );
    } else if( channels::battery.is( chan ) ) {
        auto const &battery = channels::battery.const_msg();
        post( Event::battery_reading( { .percent = battery.percent, .external_power = battery.status.external_power } ) );
    } else if( channels::button.is( chan ) ) {
        post( Event::of( Event::Type::button ) );
    } else if( channels::update.is( chan ) ) {
        post( Event::change( Event::Type::update, channels::update.const_msg().status == firmware_update::Status::restarting ) );
    } else if( channels::device_action.is( chan ) && channels::device_action.const_msg().action == device_model::Action::power_off ) {
        post( Event::of( Event::Type::power_off ) );
    }
}

} // namespace

K_TIMER_DEFINE( power_manager_battery_timer, on_battery_timer, nullptr );
K_TIMER_DEFINE( power_manager_activity_timer, on_activity_timer, nullptr );
K_TIMER_DEFINE( power_manager_shutdown_timer, on_shutdown_timer, nullptr );

ZBUS_LISTENER_DEFINE( power_manager_listener, on_message );
ZBUS_CHAN_ADD_OBS( progressor_command_chan, power_manager_listener, 0 );
ZBUS_CHAN_ADD_OBS( config_command_chan, power_manager_listener, 0 );
ZBUS_CHAN_ADD_OBS( ble_chan, power_manager_listener, 0 );
ZBUS_CHAN_ADD_OBS( measurement_state_chan, power_manager_listener, 0 );
ZBUS_CHAN_ADD_OBS( pull_chan, power_manager_listener, 0 );
ZBUS_CHAN_ADD_OBS( battery_chan, power_manager_listener, 0 );
ZBUS_CHAN_ADD_OBS( button_chan, power_manager_listener, 0 );
ZBUS_CHAN_ADD_OBS( update_chan, power_manager_listener, 0 );
ZBUS_CHAN_ADD_OBS( device_action_chan, power_manager_listener, 0 );

namespace
{

void schedule_battery_check()
{
    k_timer_start( &power_manager_battery_timer, K_MSEC( power().next_check().count() ), K_NO_WAIT );
}

void schedule_shutdown_check()
{
    if( auto const next = shutdown().next_check() ) {
        k_timer_start( &power_manager_shutdown_timer, K_MSEC( next->count() ), K_NO_WAIT );
    } else {
        k_timer_stop( &power_manager_shutdown_timer );
    }
}

fw::Result<> handle( const Event &event )
{
    switch( event.type ) {
    case Event::Type::battery_check:
    {
        auto ret = power().check( now() );
        schedule_battery_check();
        return ret;
    }
    case Event::Type::usb:
        k_timer_start( &power_manager_battery_timer, K_MSEC( usb_settle.count() ), K_NO_WAIT );
        return {};
    case Event::Type::activity_check:
        activity().check();
        return {};
    case Event::Type::shutdown_check:
        return shutdown().check();
    case Event::Type::command:
        activity().on_command( event.opcode );
        return {};
    case Event::Type::configuration:
        activity().on_configuration();
        return {};
    case Event::Type::ble:
        activity().on_client_connection( event.active );
        shutdown().on_client_connection( event.active );
        return indicator().on_client_connection( event.active );
    case Event::Type::measurement_state:
        activity().on_measurement();
        return {};
    case Event::Type::pull:
        activity().on_pull();
        return {};
    case Event::Type::battery:
        activity().on_external_power( event.reading.external_power );
        shutdown().on_external_power( event.reading.external_power );
        return indicator().on_battery( event.reading.percent );
    case Event::Type::button:
        activity().on_button();
        return {};
    case Event::Type::update:
        activity().on_update();
        if( event.active ) {
            return power().on_restart();
        }

        return {};
    case Event::Type::power_off:
        if( pmic_started ) {
            activity().on_power_off();
        } else {
            power_manager::publish( channels::PowerStatus::power_off_failed ); // or the hold screen stays
        }

        return {};
    }

    return {};
}

void run( void * /*p1*/, void * /*p2*/, void * /*p3*/ )
{
    while( true ) {
        auto event = events.get( K_FOREVER );
        if( !event ) {
            continue;
        }

        auto const shutdown_due = shutdown().next_check();
        if( auto ret = handle( *event ); !ret ) {
            LOG_ERR( "event %u failed: %d", static_cast<unsigned>( event->type ), fw::err::to_zephyr( ret.error() ) );
        }

        // Outside its own checks, a shutdown moves on only by changing its wait: starting, the disconnection or USB.
        if( event->type == Event::Type::shutdown_check || shutdown().next_check() != shutdown_due ) {
            schedule_shutdown_check();
        }

        if( auto const dropped = dropped_events.exchange( 0, std::memory_order_relaxed ); dropped != 0 ) {
            LOG_WRN( "event queue full, %u events dropped", static_cast<unsigned>( dropped ) );
        }
    }
}

} // namespace

// Created suspended; start() runs it once main() has initialized the PMIC and the LED.
// NOLINTNEXTLINE(modernize-avoid-c-arrays): the Zephyr macro declares the thread's stack.
K_THREAD_DEFINE( power_manager_thread, CONFIG_APP_POWER_MANAGER_STACK_SIZE, run, nullptr, nullptr, nullptr, CONFIG_APP_POWER_MANAGER_PRIORITY, 0,
                 SYS_FOREVER_MS );

namespace power_manager
{

fw::Result<> start( bool pmic_ready )
{
    // Built here, before the thread runs. The first battery check also runs
    // here, so the battery channel holds a reading before anyone asks.
    static_cast<void>( activity() );
    if( auto ret = indicator().start(); !ret ) {
        LOG_WRN( "status LED not set: %d", fw::err::to_zephyr( ret.error() ) );
    }

    fw::Result<> first{};
    pmic_started = pmic_ready;
    if( pmic_ready ) {
        first = power().check( now() );
        schedule_battery_check();
        if( auto ret = pmic_svc::pmic().watch_external_power( on_usb_change ); !ret ) {
            LOG_WRN( "USB seen at the battery readings only" );
        }

        auto const interval = K_SECONDS( activity_check_interval.count() );
        k_timer_start( &power_manager_activity_timer, interval, interval );
    }

    k_thread_start( power_manager_thread );
    return first;
}

} // namespace power_manager
