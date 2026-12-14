/**
 * @file button_svc.cpp
 * @brief Turns the button's key events into gestures on the button channel.
 *
 * The button is the input device chosen as jkp,button; any key event from it
 * is a press (1) or a release (0). The input callback only queues the event:
 * the recognizer runs on the system work queue, with its deadline, so a due
 * deadline is always handled before a later key event.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "channels.hpp"
#include "gesture.hpp"

#include <zephyr/device.h>
#include <zephyr/input/input.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <chrono>
#include <cstdint>
#include <fw/error.hpp>
#include <optional>

LOG_MODULE_REGISTER( button_svc, CONFIG_APP_BUTTON_SVC_LOG_LEVEL );

BUILD_ASSERT( CONFIG_APP_BUTTON_LONG_PRESS_START_MS < CONFIG_APP_BUTTON_LONG_PRESS_COMPLETE_MS, "a long press must start before it completes" );

namespace
{

using std::chrono::milliseconds;

struct KeyEvent {
    bool pressed;
    std::int64_t uptime_ms;
};

constexpr std::size_t key_queue_depth = 8;

// NOLINTNEXTLINE(modernize-avoid-c-arrays): the Zephyr macro declares the queue's buffer.
K_MSGQ_DEFINE( button_svc_keys, sizeof( KeyEvent ), key_queue_depth, alignof( KeyEvent ) );

// Only touched on the system work queue.
gesture::Recognizer recognizer{ { .double_press_window = milliseconds{ CONFIG_APP_BUTTON_DOUBLE_PRESS_WINDOW_MS },
                                  .long_press_start = milliseconds{ CONFIG_APP_BUTTON_LONG_PRESS_START_MS },
                                  .long_press_complete = milliseconds{ CONFIG_APP_BUTTON_LONG_PRESS_COMPLETE_MS } } };

void on_deadline( k_work *work );
void on_keys( k_work *work );

K_WORK_DELAYABLE_DEFINE( deadline_work, on_deadline );
K_WORK_DEFINE( keys_work, on_keys );

void handle( std::optional<gesture::Gesture> gesture )
{
    if( gesture ) {
        LOG_INF( "gesture %d", static_cast<int>( *gesture ) );
        if( auto ret = channels::button.publish( { .gesture = *gesture }, channels::lock_timeout ); !ret ) {
            LOG_ERR( "button publish failed: %d", fw::err::to_zephyr( ret.error() ) );
        }
    }

    if( auto const due = recognizer.deadline() ) {
        k_work_reschedule( &deadline_work, K_TIMEOUT_ABS_MS( due->count() ) );
    } else {
        k_work_cancel_delayable( &deadline_work );
    }
}

void on_deadline( k_work * /*work*/ )
{
    handle( recognizer.on_deadline( milliseconds{ k_uptime_get() } ) );
}

void on_keys( k_work * /*work*/ )
{
    KeyEvent key{};
    while( k_msgq_get( &button_svc_keys, &key, K_NO_WAIT ) == 0 ) {
        milliseconds const now{ key.uptime_ms };
        // The deadline work may not have run yet: deadlines due before this key go first.
        for( auto due = recognizer.deadline(); due && *due <= now; due = recognizer.deadline() ) {
            handle( recognizer.on_deadline( *due ) );
        }

        handle( key.pressed ? recognizer.on_press( now ) : recognizer.on_release( now ) );
    }
}

void on_input( input_event *event, void * /*user_data*/ )
{
    if( event->type != INPUT_EV_KEY ) {
        return;
    }

    KeyEvent const key{ .pressed = event->value != 0, .uptime_ms = k_uptime_get() };
    if( k_msgq_put( &button_svc_keys, &key, K_NO_WAIT ) != 0 ) {
        LOG_WRN( "key event dropped" );
        return;
    }

    k_work_submit( &keys_work );
}

} // namespace

INPUT_CALLBACK_DEFINE( DEVICE_DT_GET( DT_CHOSEN( jkp_button ) ), on_input, nullptr );
