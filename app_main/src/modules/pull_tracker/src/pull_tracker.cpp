/**
 * @file pull_tracker.cpp
 * @brief Detects pulls and keeps the peak.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "pull_tracker.hpp"

#include <algorithm>

namespace pull_tracker
{

Tracker::Tracker( Config config ) noexcept
    : config_{ config }
{
}

bool Tracker::on_sample( float kg, std::chrono::microseconds timestamp ) noexcept
{
    if( frozen_ ) {
        return false;
    }

    if( pulling_ ) {
        peak_ = std::max( peak_, kg );
        if( kg >= config_.end_kg ) {
            below_end_since_.reset();
        } else if( !below_end_since_ ) {
            below_end_since_ = timestamp;
        } else if( timestamp - *below_end_since_ >= config_.end_hold ) {
            pulling_ = false;
            below_end_since_.reset();
            ended_at_ = timestamp;
        }

        return false;
    }

    if( kg > config_.start_kg ) {
        pulling_ = true;
        ended_at_.reset();
        peak_ = std::max( peak_, kg );
        return true;
    }

    if( ended_at_ && timestamp - *ended_at_ >= config_.peak_hold ) {
        peak_ = 0.0F;
        ended_at_.reset();
    }

    return false;
}

void Tracker::on_tare() noexcept
{
    pulling_ = false;
    peak_ = 0.0F;
    below_end_since_.reset();
    ended_at_.reset();
}

void Tracker::set_frozen( bool frozen ) noexcept
{
    frozen_ = frozen;
}

float Tracker::peak() const noexcept
{
    return peak_;
}

bool Tracker::pulling() const noexcept
{
    return pulling_;
}

} // namespace pull_tracker
