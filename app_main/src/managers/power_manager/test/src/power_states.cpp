/**
 * @file power_states.cpp
 * @brief A zbus listener recording channels::power_state.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "power_states.hpp"

#include <zephyr/kernel.h>
#include <zephyr/zbus/zbus.h>

// NOLINTNEXTLINE(modernize-avoid-c-arrays): the Zephyr macro declares the queue's buffer.
K_MSGQ_DEFINE( published_power_states_msgq, sizeof( channels::PowerState ), 8, alignof( channels::PowerState ) );

namespace
{

void on_power_state( const zbus_channel *chan )
{
    k_msgq_put( &published_power_states_msgq, zbus_chan_const_msg( chan ), K_NO_WAIT );
}

} // namespace

ZBUS_LISTENER_DEFINE( test_power_state_listener, on_power_state );
ZBUS_CHAN_ADD_OBS( power_state_chan, test_power_state_listener, 0 );

std::vector<channels::PowerStatus> published_power_states()
{
    std::vector<channels::PowerStatus> statuses;
    channels::PowerState state{};
    while( k_msgq_get( &published_power_states_msgq, &state, K_NO_WAIT ) == 0 ) {
        statuses.push_back( state.status );
    }

    return statuses;
}
