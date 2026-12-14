/**
 * @file tare.cpp
 * @brief Finds a new zero.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "tare.hpp"

#include <algorithm>
#include <cmath>

namespace tare
{

void Search::start() noexcept
{
    searching_ = true;
    count_ = 0;
}

void Search::cancel() noexcept
{
    searching_ = false;
}

bool Search::searching() const noexcept
{
    return searching_;
}

std::optional<Result> Search::on_sample( float kg, std::int32_t raw, std::chrono::microseconds timestamp ) noexcept
{
    if( !searching_ ) {
        return std::nullopt;
    }

    if( count_ == 0 ) {
        started_at_ = timestamp;
        restart_window( kg, raw, timestamp );
    } else if( std::max( max_kg_, kg ) - std::min( min_kg_, kg ) > config_.steady_kg ) {
        restart_window( kg, raw, timestamp );
    } else {
        min_kg_ = std::min( min_kg_, kg );
        max_kg_ = std::max( max_kg_, kg );
        sum_raw_ += raw;
        ++count_;
    }

    if( timestamp - steady_since_ >= config_.steady_for ) {
        searching_ = false;
        auto const mean = static_cast<double>( sum_raw_ ) / static_cast<double>( count_ );
        return Result{ .steady = true, .zero = static_cast<std::int32_t>( std::lround( mean ) ) };
    }

    if( timestamp - started_at_ >= config_.timeout ) {
        searching_ = false;
        return Result{ .steady = false, .zero = 0 };
    }

    return std::nullopt;
}

void Search::restart_window( float kg, std::int32_t raw, std::chrono::microseconds timestamp ) noexcept
{
    steady_since_ = timestamp;
    min_kg_ = kg;
    max_kg_ = kg;
    sum_raw_ = raw;
    count_ = 1;
}

} // namespace tare
