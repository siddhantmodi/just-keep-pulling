/**
 * @file update_svc.cpp
 * @brief Firmware uploads over MCUmgr: their progress on the update channel,
 *        and a restart into the new image once it's in.
 *
 * MCUmgr's callbacks run on its work queue and the disconnection on
 * Bluetooth's thread; a mutex keeps the tracker and its publishing in order.
 * The image is marked for a test boot as soon as it's in, before the phone's
 * own test command, which MCUboot then ignores.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "channels.hpp"
#include "firmware_update.hpp"

#include <zephyr/bluetooth/conn.h>
#include <zephyr/dfu/mcuboot.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/mgmt/mcumgr/grp/img_mgmt/img_mgmt.h>
#include <zephyr/mgmt/mcumgr/mgmt/callbacks.h>
#include <zephyr/sys/reboot.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <fw/error.hpp>
#include <optional>

LOG_MODULE_REGISTER( update_svc, CONFIG_APP_UPDATE_SVC_LOG_LEVEL );

namespace
{

/** @brief Time for the phone's own test and reset commands after the upload. */
constexpr std::chrono::milliseconds restart_delay{ 2000 };

K_MUTEX_DEFINE( update_svc_lock );
firmware_update::Tracker tracker; // under update_svc_lock

void on_restart( k_work * /*work*/ )
{
    LOG_INF( "restarting into the new firmware" );
    sys_reboot( SYS_REBOOT_WARM );
}

K_WORK_DELAYABLE_DEFINE( update_svc_restart_work, on_restart );

template<typename Event>
void track( Event event )
{
    k_mutex_lock( &update_svc_lock, K_FOREVER );
    if( auto const state = event( tracker ) ) {
        if( auto ret = channels::update.publish( *state, channels::lock_timeout ); !ret ) {
            LOG_ERR( "update publish failed: %d", fw::err::to_zephyr( ret.error() ) );
        }
    }

    k_mutex_unlock( &update_svc_lock );
}

void on_uploaded()
{
    if( int const rc = boot_request_upgrade( BOOT_UPGRADE_TEST ); rc != 0 ) {
        LOG_ERR( "new firmware not marked to boot: %d", rc );
        track( []( firmware_update::Tracker &t ) { return t.on_stopped(); } );
        return;
    }

    LOG_INF( "new firmware in, restarting in %lld ms", static_cast<long long>( restart_delay.count() ) );
    track( []( firmware_update::Tracker &t ) { return t.on_uploaded(); } );
    k_work_schedule( &update_svc_restart_work, K_MSEC( restart_delay.count() ) );
}

mgmt_cb_return on_image_event( std::uint32_t event, mgmt_cb_return /*prev_status*/, std::int32_t * /*rc*/, std::uint16_t * /*group*/,
                               bool * /*abort_more*/, void *data, std::size_t /*data_size*/ )
{
    switch( event ) {
    case MGMT_EVT_OP_IMG_MGMT_DFU_CHUNK:
    {
        auto const *check = static_cast<const img_mgmt_upload_check *>( data );
        auto const received = check->req->off + check->req->img_data.len;
        auto const size = static_cast<std::size_t>( check->action->size );
        track( [received, size]( firmware_update::Tracker &t ) { return t.on_chunk( received, size ); } );
        break;
    }
    case MGMT_EVT_OP_IMG_MGMT_DFU_STARTED:
        track( []( firmware_update::Tracker &t ) { return t.on_started(); } );
        break;
    case MGMT_EVT_OP_IMG_MGMT_DFU_PENDING:
        on_uploaded();
        break;
    case MGMT_EVT_OP_IMG_MGMT_DFU_STOPPED:
        track( []( firmware_update::Tracker &t ) { return t.on_stopped(); } );
        break;
    default:
        break;
    }

    return MGMT_CB_OK;
}

mgmt_callback image_events{ .callback = on_image_event,
                            .event_id = MGMT_EVT_OP_IMG_MGMT_DFU_CHUNK | MGMT_EVT_OP_IMG_MGMT_DFU_STARTED | MGMT_EVT_OP_IMG_MGMT_DFU_PENDING |
                                        MGMT_EVT_OP_IMG_MGMT_DFU_STOPPED };

void on_disconnected( bt_conn * /*conn*/, std::uint8_t /*reason*/ )
{
    track( []( firmware_update::Tracker &t ) { return t.on_disconnected(); } );
}

int register_callbacks()
{
    mgmt_callback_register( &image_events );
    return 0;
}

} // namespace

BT_CONN_CB_DEFINE( update_svc_conn_callbacks ) = {
    .disconnected = on_disconnected,
};

SYS_INIT( register_callbacks, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY );
