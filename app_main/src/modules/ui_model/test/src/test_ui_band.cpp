/**
 * @file test_ui_band.cpp
 * @brief Unit tests for the band (UI spec: Tare, Calibration, Auto-off).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "ui_band.hpp"

#include <chrono>
#include <gtest/gtest.h>
#include <optional>

using ui_model::Band;
using ui_model::BandBar;
using ui_model::BandText;
using ui_model::BandView;
using namespace std::chrono_literals;

namespace
{

// The UI spec's timings.
constexpr ui_model::BandTiming spec_timing{ .tare = 2000ms,
                                            .hold_still = 500ms,
                                            .zeroed_hold = 1000ms,
                                            .not_steady_hold = 1500ms,
                                            .calibration_point = 1250ms,
                                            .calibration_linger = 200ms,
                                            .auto_off_warning = 10s };

constexpr BandBar tare_bar( std::chrono::milliseconds started_at )
{
    return { .motion = BandBar::Motion::shrinks, .started_at = started_at, .length = 2000ms };
}

constexpr BandBar calibration_bar( std::chrono::milliseconds started_at )
{
    return { .motion = BandBar::Motion::grows, .started_at = started_at, .length = 1250ms };
}

class UiBandTest : public ::testing::Test
{
protected:
    Band band_{ spec_timing };
};

TEST( UiBandBarTest, ShrinkingBarEmptiesOverItsLength )
{
    EXPECT_FLOAT_EQ( ui_model::bar_fraction( tare_bar( 1000ms ), 500ms ), 1.0F );
    EXPECT_FLOAT_EQ( ui_model::bar_fraction( tare_bar( 1000ms ), 1000ms ), 1.0F );
    EXPECT_FLOAT_EQ( ui_model::bar_fraction( tare_bar( 1000ms ), 1500ms ), 0.75F );
    EXPECT_FLOAT_EQ( ui_model::bar_fraction( tare_bar( 1000ms ), 3000ms ), 0.0F );
    EXPECT_FLOAT_EQ( ui_model::bar_fraction( tare_bar( 1000ms ), 9000ms ), 0.0F );
}

TEST( UiBandBarTest, GrowingBarFillsOverItsLength )
{
    EXPECT_FLOAT_EQ( ui_model::bar_fraction( calibration_bar( 0ms ), 0ms ), 0.0F );
    EXPECT_FLOAT_EQ( ui_model::bar_fraction( calibration_bar( 0ms ), 625ms ), 0.5F );
    EXPECT_FLOAT_EQ( ui_model::bar_fraction( calibration_bar( 0ms ), 2000ms ), 1.0F );
}

TEST_F( UiBandTest, StartsOut )
{
    EXPECT_EQ( band_.view(), std::nullopt );
    EXPECT_EQ( band_.deadline(), std::nullopt );
    EXPECT_FALSE( band_.taring() );
}

TEST_F( UiBandTest, TareShowsTaringWithAShrinkingBar )
{
    band_.on_tare_started( 100ms );

    EXPECT_EQ( band_.view(), ( BandView{ BandText::taring, tare_bar( 100ms ) } ) );
    EXPECT_EQ( band_.deadline(), 600ms );
    EXPECT_TRUE( band_.taring() );
}

TEST_F( UiBandTest, SlowTareAsksToHoldStill )
{
    band_.on_tare_started( 0ms );
    band_.on_deadline( 500ms );

    EXPECT_EQ( band_.view(), ( BandView{ BandText::hold_still, tare_bar( 0ms ) } ) );
    EXPECT_EQ( band_.deadline(), std::nullopt );
    EXPECT_TRUE( band_.taring() );
}

TEST_F( UiBandTest, TaredShowsZeroedForASecond )
{
    band_.on_tare_started( 0ms );
    band_.on_tare_finished( true, 250ms );

    EXPECT_EQ( band_.view(), ( BandView{ BandText::zeroed, std::nullopt } ) );
    EXPECT_EQ( band_.deadline(), 1250ms );
    EXPECT_FALSE( band_.taring() );

    band_.on_deadline( 1250ms );
    EXPECT_EQ( band_.view(), std::nullopt );
    EXPECT_EQ( band_.deadline(), std::nullopt );
}

TEST_F( UiBandTest, NotSteadyHoldsForOneAndAHalfSeconds )
{
    band_.on_tare_started( 0ms );
    band_.on_deadline( 500ms );
    band_.on_tare_finished( false, 2000ms );

    EXPECT_EQ( band_.view(), ( BandView{ BandText::not_steady, std::nullopt } ) );
    EXPECT_EQ( band_.deadline(), 3500ms );

    band_.on_deadline( 3500ms );
    EXPECT_EQ( band_.view(), std::nullopt );
}

TEST_F( UiBandTest, TareDuringATareIsIgnored )
{
    band_.on_tare_started( 0ms );
    band_.on_tare_started( 300ms );

    EXPECT_EQ( band_.view(), ( BandView{ BandText::taring, tare_bar( 0ms ) } ) );
    EXPECT_EQ( band_.deadline(), 500ms );
}

TEST_F( UiBandTest, TareDuringTheHoldStartsStraightAway )
{
    band_.on_tare_started( 0ms );
    band_.on_tare_finished( true, 250ms );
    band_.on_tare_started( 600ms );

    EXPECT_EQ( band_.view(), ( BandView{ BandText::taring, tare_bar( 600ms ) } ) );
    EXPECT_EQ( band_.deadline(), 1100ms );
}

TEST_F( UiBandTest, CalibrationPointGrowsTheBar )
{
    band_.on_calibration_started( 0ms );

    EXPECT_EQ( band_.view(), ( BandView{ BandText::calibrating, calibration_bar( 0ms ) } ) );
    EXPECT_EQ( band_.deadline(), std::nullopt );
}

TEST_F( UiBandTest, BandLingersAfterTheLastPoint )
{
    band_.on_calibration_started( 0ms );
    band_.on_calibration_finished( 1250ms );

    EXPECT_EQ( band_.view(), ( BandView{ BandText::calibrating, calibration_bar( 0ms ) } ) );
    EXPECT_EQ( band_.deadline(), 1450ms );

    band_.on_deadline( 1450ms );
    EXPECT_EQ( band_.view(), std::nullopt );
}

TEST_F( UiBandTest, NextPointRestartsTheBar )
{
    band_.on_calibration_started( 0ms );
    band_.on_calibration_finished( 1250ms );
    band_.on_calibration_started( 1300ms );

    EXPECT_EQ( band_.view(), ( BandView{ BandText::calibrating, calibration_bar( 1300ms ) } ) );
    EXPECT_EQ( band_.deadline(), std::nullopt );
}

TEST_F( UiBandTest, AutoOffWarningShrinksTheBarOverTenSeconds )
{
    band_.on_auto_off_warning( 0ms );

    constexpr BandBar bar{ .motion = BandBar::Motion::shrinks, .started_at = 0ms, .length = 10s };
    EXPECT_EQ( band_.view(), ( BandView{ BandText::turning_off, bar } ) );
    EXPECT_EQ( band_.deadline(), std::nullopt );
}

TEST_F( UiBandTest, CancelledWarningSlidesOut )
{
    band_.on_auto_off_warning( 0ms );
    band_.on_auto_off_cancelled();

    EXPECT_EQ( band_.view(), std::nullopt );
}

TEST_F( UiBandTest, CancellingWithoutAWarningChangesNothing )
{
    band_.on_tare_started( 0ms );
    band_.on_auto_off_cancelled();

    EXPECT_EQ( band_.view(), ( BandView{ BandText::taring, tare_bar( 0ms ) } ) );
}

TEST_F( UiBandTest, ClearDropsTheBandAtOnce )
{
    band_.on_tare_started( 0ms );
    band_.clear();

    EXPECT_EQ( band_.view(), std::nullopt );
    EXPECT_EQ( band_.deadline(), std::nullopt );
    EXPECT_FALSE( band_.taring() );
}

} // namespace
