/**
 * @file activity.cpp
 * @brief power_manager::Activity implementation.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "activity.hpp"

#include <zephyr/logging/log.h>

#include <system_error>

LOG_MODULE_DECLARE( power_manager, CONFIG_APP_POWER_MANAGER_LOG_LEVEL );

namespace power_manager
{

void Activity::reset()
{
    idle_ = std::chrono::seconds{ 0 };
    disconnecting_ = false;
}

void Activity::on_command( progressor::Opcode opcode )
{
    // Apps poll the battery (and Crimpdeq's the sample rate) while they sit open; that alone shouldn't keep the device awake.
    switch( opcode ) {
    case progressor::Opcode::sample_battery:
    case progressor::Opcode::get_battery_status:
    case progressor::Opcode::get_sample_rate:
        break;
    default:
        reset();
        break;
    }
}

void Activity::on_configuration()
{
    reset();
}

fw::Result<> Activity::on_client_connection( bool connected )
{
    connected_ = connected;
    if( !connected && powering_off_ ) {
        return power_off();
    }

    // The disconnection we asked for: power off at the next check.
    if( !connected && disconnecting_ ) {
        return {};
    }

    reset();
    return {};
}

void Activity::on_measurement()
{
    reset();
}

void Activity::on_pull()
{
    reset();
}

void Activity::on_external_power( bool present )
{
    if( present != external_power_ ) {
        external_power_ = present;
        reset();
    }
}

fw::Result<> Activity::on_button( gesture::Gesture gesture )
{
    reset();
    if( gesture != gesture::Gesture::long_completed || external_power_ ) {
        return {};
    }

    if( !connected_ || !client_.disconnect() ) {
        return power_off();
    }

    powering_off_ = true;
    return {};
}

fw::Result<> Activity::check()
{
    if( powering_off_ || disconnecting_ ) {
        return power_off();
    }

    if( external_power_ ) {
        return {};
    }

    idle_ += activity_check_interval;
    if( idle_ < ( connected_ ? timeouts_.connected : timeouts_.disconnected ) ) {
        return {};
    }

    LOG_INF( "idle for %lld s", static_cast<long long>( idle_.count() ) );
    if( !connected_ ) {
        return power_off();
    }

    // As Crimpdeq: the client sees the link close rather than time out.
    if( auto ret = client_.disconnect(); !ret && ret.error() != std::errc::not_connected ) {
        LOG_WRN( "disconnect failed: %d", fw::err::to_zephyr( ret.error() ) );
    }

    disconnecting_ = true;
    return {};
}

fw::Result<> Activity::power_off()
{
    powering_off_ = false;
    if( auto saved = gauge_.save(); !saved ) {
        LOG_WRN( "fuel gauge state not saved: %d", fw::err::to_zephyr( saved.error() ) );
    }

    auto ret = pmic_.ship_mode();
    // Still running: ship mode failed, or this board stays powered (native_sim). Start counting again.
    reset();
    return ret;
}

} // namespace power_manager
