/**
 * @file firmware_update.cpp
 * @brief An upload's progress, from MCUmgr's events.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "firmware_update.hpp"

#include <algorithm>

namespace firmware_update
{

namespace
{

constexpr std::uint8_t full = 100;

} // namespace

std::optional<State> Tracker::on_started() noexcept
{
    return run( 0 );
}

std::optional<State> Tracker::on_chunk( std::size_t received, std::size_t size ) noexcept
{
    if( size == 0 ) {
        return run( 0 );
    }

    auto const percent = std::min<std::uint64_t>( std::uint64_t{ received } * full / size, full );
    return run( static_cast<std::uint8_t>( percent ) );
}

std::optional<State> Tracker::on_uploaded() noexcept
{
    if( state_ && state_->status == Status::restarting ) {
        return std::nullopt;
    }

    state_ = State{ .status = Status::restarting, .percent = full };
    return state_;
}

std::optional<State> Tracker::on_stopped() noexcept
{
    return fail();
}

std::optional<State> Tracker::on_disconnected() noexcept
{
    return fail();
}

std::optional<State> Tracker::run( std::uint8_t percent ) noexcept
{
    State const running{ .status = Status::running, .percent = percent };
    if( state_ && ( state_->status == Status::restarting || *state_ == running ) ) {
        return std::nullopt;
    }

    state_ = running;
    return state_;
}

std::optional<State> Tracker::fail() noexcept
{
    if( !state_ || state_->status != Status::running ) {
        return std::nullopt;
    }

    State const failed{ .status = Status::failed, .percent = state_->percent };
    state_.reset();
    return failed;
}

} // namespace firmware_update
