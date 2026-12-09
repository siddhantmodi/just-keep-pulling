/**
 * @file sampling.cpp
 * @brief Picks how the load cell samples.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "sampling.hpp"

#include <cmath>

namespace sampling
{

void Pacer::on_live( bool live ) noexcept
{
    live_ = live;
}

void Pacer::on_reading( float kg, std::chrono::microseconds timestamp ) noexcept
{
    if( !changed_kg_ ) {
        changed_kg_ = kg;
    } else if( std::fabs( kg - *changed_kg_ ) > config_.change_kg ) {
        changed_kg_ = kg;
        changed_at_ = timestamp;
    }
}

void Pacer::on_tare( std::chrono::microseconds timestamp ) noexcept
{
    changed_kg_ = 0.0F;
    changed_at_ = timestamp;
}

Mode Pacer::mode( bool busy, bool peak_on_show, std::chrono::microseconds now ) const noexcept
{
    if( busy ) {
        return Mode::full;
    }

    if( !live_ ) {
        return Mode::off;
    }

    if( peak_on_show ) {
        return Mode::full;
    }

    return changed_at_ && now - *changed_at_ < config_.quiet_for ? Mode::full : Mode::idle;
}

} // namespace sampling
