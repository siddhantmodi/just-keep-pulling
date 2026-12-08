/**
 * @file ui_band.cpp
 * @brief The band at the bottom of the live screen.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "ui_band.hpp"

#include <algorithm>

namespace ui_model
{

namespace
{

BandView with_bar( BandText text, BandBar::Motion motion, std::chrono::milliseconds now, std::chrono::milliseconds length ) noexcept
{
    return { .text = text, .bar = BandBar{ .motion = motion, .started_at = now, .length = length } };
}

} // namespace

float bar_fraction( BandBar bar, std::chrono::milliseconds now ) noexcept
{
    auto const elapsed = std::clamp( now - bar.started_at, std::chrono::milliseconds{ 0 }, bar.length );
    auto const done = bar.length.count() > 0 ? static_cast<float>( elapsed.count() ) / static_cast<float>( bar.length.count() ) : 1.0F;
    return bar.motion == BandBar::Motion::grows ? done : 1.0F - done;
}

Band::Band( BandTiming timing ) noexcept
    : timing_{ timing }
{
}

void Band::on_tare_started( std::chrono::milliseconds now ) noexcept
{
    if( taring() ) {
        return;
    }

    view_ = with_bar( BandText::taring, BandBar::Motion::shrinks, now, timing_.tare );
    deadline_ = now + timing_.hold_still;
}

void Band::on_tare_finished( bool tared, std::chrono::milliseconds now ) noexcept
{
    if( !taring() ) {
        return;
    }

    view_ = BandView{ .text = tared ? BandText::zeroed : BandText::not_steady, .bar = std::nullopt };
    deadline_ = now + ( tared ? timing_.zeroed_hold : timing_.not_steady_hold );
}

void Band::on_calibration_started( std::chrono::milliseconds now ) noexcept
{
    view_ = with_bar( BandText::calibrating, BandBar::Motion::grows, now, timing_.calibration_point );
    deadline_.reset();
}

void Band::on_calibration_finished( std::chrono::milliseconds now ) noexcept
{
    if( view_ && view_->text == BandText::calibrating ) {
        deadline_ = now + timing_.calibration_linger;
    }
}

void Band::on_auto_off_warning( std::chrono::milliseconds now ) noexcept
{
    view_ = with_bar( BandText::turning_off, BandBar::Motion::shrinks, now, timing_.auto_off_warning );
    deadline_.reset();
}

void Band::on_auto_off_cancelled() noexcept
{
    if( view_ && view_->text == BandText::turning_off ) {
        clear();
    }
}

void Band::clear() noexcept
{
    view_.reset();
    deadline_.reset();
}

void Band::on_deadline( std::chrono::milliseconds now ) noexcept
{
    if( !deadline_ || now < *deadline_ ) {
        return;
    }

    deadline_.reset();
    if( view_ && view_->text == BandText::taring ) {
        view_->text = BandText::hold_still;
        return;
    }

    view_.reset();
}

std::optional<std::chrono::milliseconds> Band::deadline() const noexcept
{
    return deadline_;
}

std::optional<BandView> Band::view() const noexcept
{
    return view_;
}

bool Band::taring() const noexcept
{
    return view_ && ( view_->text == BandText::taring || view_->text == BandText::hold_still );
}

} // namespace ui_model
