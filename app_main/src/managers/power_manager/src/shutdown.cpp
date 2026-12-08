/**
 * @file shutdown.cpp
 * @brief power_manager::Shutdown implementation.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "shutdown.hpp"

#include "channels.hpp"

#include <zephyr/logging/log.h>

#include <expected>
#include <system_error>

LOG_MODULE_DECLARE( power_manager, CONFIG_APP_POWER_MANAGER_LOG_LEVEL );

namespace power_manager
{

void publish( channels::PowerStatus status )
{
    if( auto ret = channels::power_state.publish( { .status = status }, channels::lock_timeout ); !ret ) {
        LOG_ERR( "power state publish failed: %d", fw::err::to_zephyr( ret.error() ) );
    }
}

void Shutdown::start( channels::PowerStatus status )
{
    if( state_ != State::idle ) {
        return;
    }

    state_ = State::grace;
    wait_ = status == channels::PowerStatus::battery_low ? channels::battery_low_grace : channels::power_off_grace;
    publish( status );
}

void Shutdown::on_client_connection( bool connected )
{
    if( state_ == State::disconnecting && !connected ) {
        wait_ = std::chrono::milliseconds{ 0 };
    }
}

void Shutdown::on_external_power( bool present )
{
    if( present && ( state_ == State::grace || state_ == State::disconnecting ) ) {
        stay_on();
    }
}

fw::Result<> Shutdown::check()
{
    switch( state_ ) {
    case State::idle:
        return {};
    case State::grace:
        if( stop_on_usb() ) {
            return {};
        }

        // As Crimpdeq: the client sees the link close rather than time out.
        if( auto ret = client_.disconnect(); !ret ) {
            if( ret.error() != std::errc::not_connected ) {
                LOG_WRN( "disconnect failed: %d", fw::err::to_zephyr( ret.error() ) );
            }

            return ship_mode();
        }

        state_ = State::disconnecting;
        wait_ = disconnect_timeout;
        return {};
    case State::disconnecting:
        if( stop_on_usb() ) {
            return {};
        }

        return ship_mode();
    case State::confirming:
        fail();
        return std::unexpected( std::errc::timed_out );
    }

    return {};
}

std::optional<std::chrono::milliseconds> Shutdown::next_check() const noexcept
{
    return state_ == State::idle ? std::nullopt : std::optional{ wait_ };
}

bool Shutdown::active() const noexcept
{
    return state_ != State::idle;
}

bool Shutdown::stop_on_usb()
{
    // Unread: carry on with the power-off.
    if( auto status = pmic_.read_battery(); !status || !status->external_power ) {
        return false;
    }

    stay_on();
    return true;
}

void Shutdown::stay_on()
{
    LOG_INF( "on USB: staying on" );
    state_ = State::idle;
    publish( channels::PowerStatus::on );
}

fw::Result<> Shutdown::ship_mode()
{
    if( auto saved = gauge_.save(); !saved ) {
        LOG_WRN( "fuel gauge state not saved: %d", fw::err::to_zephyr( saved.error() ) );
    }

    if( auto ret = pmic_.ship_mode(); !ret ) {
        fail();
        return ret;
    }

    state_ = State::confirming;
    wait_ = ship_mode_timeout;
    return {};
}

void Shutdown::fail()
{
    state_ = State::idle;
    publish( channels::PowerStatus::power_off_failed );
}

} // namespace power_manager
