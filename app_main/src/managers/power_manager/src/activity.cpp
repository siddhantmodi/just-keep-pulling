/**
 * @file activity.cpp
 * @brief power_manager::Activity implementation.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "activity.hpp"

#include "channels.hpp"

#include <zephyr/logging/log.h>

LOG_MODULE_DECLARE( power_manager, CONFIG_APP_POWER_MANAGER_LOG_LEVEL );

namespace power_manager
{

void Activity::reset()
{
    idle_ = std::chrono::seconds{ 0 };
    if( warning_ ) {
        warning_ = false;
        publish( channels::PowerStatus::on );
    }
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

void Activity::on_client_connection( bool connected )
{
    connected_ = connected;
    reset();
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

void Activity::on_button()
{
    reset();
}

void Activity::on_update()
{
    reset();
}

void Activity::on_power_off()
{
    if( !external_power_ ) {
        power_off();
    }
}

void Activity::check()
{
    if( external_power_ || shutdown_.active() ) {
        return;
    }

    idle_ += activity_check_interval;
    auto const timeout = connected_ ? timeouts_.connected : timeouts_.disconnected;
    if( idle_ >= timeout ) {
        LOG_INF( "idle for %lld s", static_cast<long long>( idle_.count() ) );
        power_off();
        return;
    }

    if( !warning_ && idle_ + activity_check_interval >= timeout ) {
        warning_ = true;
        publish( channels::PowerStatus::auto_off_warning );
    }
}

void Activity::power_off()
{
    // From zero again if it fails.
    idle_ = std::chrono::seconds{ 0 };
    warning_ = false;
    shutdown_.start( channels::PowerStatus::powering_off );
}

} // namespace power_manager
