/**
 * @file main.cpp
 * @brief app_main entry point: a Tindeq Progressor-compatible finger-strength dynamometer.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "ble_svc.hpp"
#include "device_manager.hpp"
#include "identity_svc.hpp"
#include "load_cell_svc.hpp"
#include "measurement_manager.hpp"
#include "pmic_svc.hpp"
#include "power_manager.hpp"
#if defined( CONFIG_APP_UI_MANAGER )
#include "ui_manager.hpp"
#endif

#include <zephyr/app_version.h>
#include <zephyr/logging/log.h>
#if defined( CONFIG_BOOTLOADER_MCUBOOT )
#include <zephyr/dfu/mcuboot.h>
#endif
#if defined( CONFIG_MEMFAULT_NCS_DEVICE_ID_RUNTIME )
#include <memfault_ncs.h>
#endif

#include <cmath>
#include <fw/settings.hpp>

LOG_MODULE_REGISTER( app_main, CONFIG_APP_MAIN_LOG_LEVEL );

int main()
{
    LOG_INF( "app_main v%s", APP_VERSION_STRING );

    if( auto ret = fw::settings::init(); !ret ) {
        LOG_ERR( "settings init failed: %d", fw::err::to_zephyr( ret.error() ) );
    }

    if( auto ret = identity_svc::identity().init(); !ret ) {
        LOG_ERR( "identity init failed: %d", fw::err::to_zephyr( ret.error() ) );
    }

#if defined( CONFIG_MEMFAULT_NCS_DEVICE_ID_RUNTIME )
    // nRF Cloud knows the device by its ID.
    auto const serial = identity_svc::format_device_id( identity_svc::identity().id() );
    if( auto ret = fw::err::check( memfault_ncs_device_id_set( serial.data(), identity_svc::device_id_hex_length ) ); !ret ) {
        LOG_ERR( "Memfault device ID not set: %d", fw::err::to_zephyr( ret.error() ) );
    }
#endif

#if defined( CONFIG_APP_UI_MANAGER )
#if defined( CONFIG_BOOTLOADER_MCUBOOT )
    // MCUboot swapped this image in and it isn't confirmed yet: an over-the-air update, never a west flash.
    bool const after_update = mcuboot_swap_type() == BOOT_SWAP_TYPE_REVERT;
#else
    bool const after_update = false;
#endif
    if( auto ret = ui_manager::start( after_update ); !ret ) {
        LOG_ERR( "UI manager start failed: %d", fw::err::to_zephyr( ret.error() ) );
    }
#endif

    auto const load_cell_ready = load_cell_svc::load_cell().init();
    if( !load_cell_ready ) {
        LOG_ERR( "load cell init failed: %d", fw::err::to_zephyr( load_cell_ready.error() ) );
    } else {
        LOG_INF( "calibration: %ld ug per code", std::lround( load_cell_svc::load_cell().calibration_factor() * 1e6F ) );
    }

    // Without the PMIC the device still measures; only battery reports and power-off are lost.
    auto const pmic_ready = pmic_svc::pmic().init();
    if( !pmic_ready ) {
        LOG_ERR( "PMIC init failed: %d", fw::err::to_zephyr( pmic_ready.error() ) );
    }

    if( auto started = power_manager::start( pmic_ready.has_value() ); !started ) {
        LOG_ERR( "first battery reading failed: %d", fw::err::to_zephyr( started.error() ) );
    }

    // After the power manager, so it boots knowing whether USB is connected.
    device_manager::start();

    // Without the load cell there is nothing to measure: the device still
    // advertises, so it can be found (device information, battery), but Progressor commands
    // and calibration requests go unanswered. Before Bluetooth, so the manager
    // observes the first command.
    if( load_cell_ready ) {
        measurement_manager::start();
    }

    if( auto ret = ble_svc::init(); !ret ) {
        LOG_ERR( "BLE service init failed: %d", fw::err::to_zephyr( ret.error() ) );
        return 0;
    }

#if defined( CONFIG_BOOTLOADER_MCUBOOT )
    // A new image runs on trial until here: if it fails before, MCUboot goes back to the previous one at the next reset.
    if( !boot_is_img_confirmed() ) {
        if( auto ret = fw::err::check( boot_write_img_confirmed() ); ret ) {
            LOG_INF( "new firmware confirmed" );
        } else {
            LOG_ERR( "new firmware not confirmed, the previous one returns at the next reset: %d", fw::err::to_zephyr( ret.error() ) );
        }
    }
#endif

    return 0;
}
