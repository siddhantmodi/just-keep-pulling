/**
 * @file test_pull_tracker.cpp
 * @brief Unit tests for pull detection and the peak (UI spec: Peak logic).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "pull_tracker.hpp"

#include <chrono>
#include <gtest/gtest.h>

using pull_tracker::Tracker;
using namespace std::chrono_literals;

namespace
{

// The UI spec's thresholds.
constexpr pull_tracker::Config spec_config{ .start_kg = 2.0F, .end_kg = 1.0F, .end_hold = 300ms, .peak_hold = 5s };

class PullTrackerTest : public ::testing::Test
{
protected:
    Tracker tracker_{ spec_config };
};

TEST_F( PullTrackerTest, AtOrBelowTheStartIsNotAPull )
{
    EXPECT_FALSE( tracker_.on_sample( 0.5F, 0ms ) );
    EXPECT_FALSE( tracker_.on_sample( 1.9F, 100ms ) );
    EXPECT_FALSE( tracker_.on_sample( 2.0F, 200ms ) );

    EXPECT_FALSE( tracker_.pulling() );
    EXPECT_FLOAT_EQ( tracker_.peak(), 0.0F );
}

TEST_F( PullTrackerTest, NegativeForceIsNeverAPull )
{
    EXPECT_FALSE( tracker_.on_sample( -5.0F, 0ms ) );
    EXPECT_FALSE( tracker_.pulling() );
    EXPECT_FLOAT_EQ( tracker_.peak(), 0.0F );
}

TEST_F( PullTrackerTest, RisingAboveTheStartStartsAPullOnce )
{
    EXPECT_TRUE( tracker_.on_sample( 2.5F, 0ms ) );
    EXPECT_FALSE( tracker_.on_sample( 10.0F, 100ms ) );
    EXPECT_FALSE( tracker_.on_sample( 8.0F, 200ms ) );

    EXPECT_TRUE( tracker_.pulling() );
    EXPECT_FLOAT_EQ( tracker_.peak(), 10.0F );
}

TEST_F( PullTrackerTest, DroppingBetweenEndAndStartKeepsThePull )
{
    EXPECT_TRUE( tracker_.on_sample( 20.0F, 0ms ) );
    EXPECT_FALSE( tracker_.on_sample( 1.5F, 100ms ) );
    EXPECT_FALSE( tracker_.on_sample( 1.5F, 1100ms ) );

    EXPECT_TRUE( tracker_.pulling() );
}

TEST_F( PullTrackerTest, BelowTheEndForTheHoldEndsThePullAndKeepsThePeak )
{
    EXPECT_TRUE( tracker_.on_sample( 20.0F, 0ms ) );
    EXPECT_FALSE( tracker_.on_sample( 0.5F, 100ms ) );
    EXPECT_FALSE( tracker_.on_sample( 0.5F, 399ms ) );
    EXPECT_TRUE( tracker_.pulling() );

    EXPECT_FALSE( tracker_.on_sample( 0.5F, 400ms ) );
    EXPECT_FALSE( tracker_.pulling() );
    EXPECT_FLOAT_EQ( tracker_.peak(), 20.0F );
}

TEST_F( PullTrackerTest, ABriefDipBelowTheEndDoesNotEndThePull )
{
    EXPECT_TRUE( tracker_.on_sample( 20.0F, 0ms ) );
    EXPECT_FALSE( tracker_.on_sample( 0.5F, 100ms ) );
    EXPECT_FALSE( tracker_.on_sample( 1.5F, 250ms ) );
    EXPECT_FALSE( tracker_.on_sample( 0.5F, 300ms ) );
    EXPECT_FALSE( tracker_.on_sample( 0.5F, 599ms ) );
    EXPECT_TRUE( tracker_.pulling() );

    EXPECT_FALSE( tracker_.on_sample( 0.5F, 600ms ) );
    EXPECT_FALSE( tracker_.pulling() );
}

TEST_F( PullTrackerTest, PeakResetsOnceTheHoldAfterThePullHasPassed )
{
    EXPECT_TRUE( tracker_.on_sample( 20.0F, 0ms ) );
    EXPECT_FALSE( tracker_.on_sample( 0.0F, 100ms ) );
    EXPECT_FALSE( tracker_.on_sample( 0.0F, 400ms ) ); // the pull ends

    EXPECT_FALSE( tracker_.on_sample( 0.0F, 5399ms ) );
    EXPECT_FLOAT_EQ( tracker_.peak(), 20.0F );

    EXPECT_FALSE( tracker_.on_sample( 0.0F, 5400ms ) );
    EXPECT_FLOAT_EQ( tracker_.peak(), 0.0F );
}

TEST_F( PullTrackerTest, AWeakerPullInsideTheHoldKeepsTheBestOfTheSet )
{
    EXPECT_TRUE( tracker_.on_sample( 30.0F, 0ms ) );
    EXPECT_FALSE( tracker_.on_sample( 0.0F, 100ms ) );
    EXPECT_FALSE( tracker_.on_sample( 0.0F, 400ms ) ); // the first pull ends

    EXPECT_TRUE( tracker_.on_sample( 20.0F, 2400ms ) );
    EXPECT_FLOAT_EQ( tracker_.peak(), 30.0F );
    EXPECT_FALSE( tracker_.on_sample( 0.0F, 2500ms ) );
    EXPECT_FALSE( tracker_.on_sample( 0.0F, 2800ms ) ); // the second ends

    EXPECT_FALSE( tracker_.on_sample( 0.0F, 5400ms ) ); // 5 s after the first ended: cancelled
    EXPECT_FLOAT_EQ( tracker_.peak(), 30.0F );
    EXPECT_FALSE( tracker_.on_sample( 0.0F, 7799ms ) );
    EXPECT_FLOAT_EQ( tracker_.peak(), 30.0F );
    EXPECT_FALSE( tracker_.on_sample( 0.0F, 7800ms ) );
    EXPECT_FLOAT_EQ( tracker_.peak(), 0.0F );
}

TEST_F( PullTrackerTest, AStrongerPullInsideTheHoldRaisesThePeak )
{
    EXPECT_TRUE( tracker_.on_sample( 30.0F, 0ms ) );
    EXPECT_FALSE( tracker_.on_sample( 0.0F, 100ms ) );
    EXPECT_FALSE( tracker_.on_sample( 0.0F, 400ms ) );

    EXPECT_TRUE( tracker_.on_sample( 40.0F, 2400ms ) );
    EXPECT_FLOAT_EQ( tracker_.peak(), 40.0F );
}

TEST_F( PullTrackerTest, AHangingWeightIsOneLongPull )
{
    EXPECT_TRUE( tracker_.on_sample( 12.0F, 0ms ) );
    EXPECT_FALSE( tracker_.on_sample( 12.0F, 60s ) );
    EXPECT_TRUE( tracker_.pulling() );
    EXPECT_FLOAT_EQ( tracker_.peak(), 12.0F );

    EXPECT_FALSE( tracker_.on_sample( 0.0F, 61s ) );
    EXPECT_FALSE( tracker_.on_sample( 0.0F, 61300ms ) ); // removed
    EXPECT_FLOAT_EQ( tracker_.peak(), 12.0F );
    EXPECT_FALSE( tracker_.on_sample( 0.0F, 66300ms ) );
    EXPECT_FLOAT_EQ( tracker_.peak(), 0.0F );
}

TEST_F( PullTrackerTest, TareWithGearHangingClearsEverything )
{
    // Carabiners and a sling: enough to start a pull.
    EXPECT_TRUE( tracker_.on_sample( 2.5F, 0ms ) );
    EXPECT_FALSE( tracker_.on_sample( 2.5F, 1s ) );

    tracker_.on_tare();
    EXPECT_FALSE( tracker_.pulling() );
    EXPECT_FLOAT_EQ( tracker_.peak(), 0.0F );

    // Against the new zero: nothing pending, and the next pull counts from there.
    EXPECT_FALSE( tracker_.on_sample( 0.0F, 2s ) );
    EXPECT_FALSE( tracker_.on_sample( 0.0F, 10s ) );
    EXPECT_FLOAT_EQ( tracker_.peak(), 0.0F );
    EXPECT_TRUE( tracker_.on_sample( 25.0F, 11s ) );
    EXPECT_FLOAT_EQ( tracker_.peak(), 25.0F );
}

TEST_F( PullTrackerTest, TareDropsAPendingReset )
{
    EXPECT_TRUE( tracker_.on_sample( 20.0F, 0ms ) );
    EXPECT_FALSE( tracker_.on_sample( 0.0F, 100ms ) );
    EXPECT_FALSE( tracker_.on_sample( 0.0F, 400ms ) ); // a reset is pending

    tracker_.on_tare();
    EXPECT_TRUE( tracker_.on_sample( 3.0F, 5400ms ) );
    EXPECT_FLOAT_EQ( tracker_.peak(), 3.0F );
}

TEST_F( PullTrackerTest, FrozenIgnoresSamples )
{
    tracker_.set_frozen( true );
    EXPECT_FALSE( tracker_.on_sample( 20.0F, 0ms ) );
    EXPECT_FALSE( tracker_.pulling() );
    EXPECT_FLOAT_EQ( tracker_.peak(), 0.0F );

    // A calibration weight still hanging afterwards is just a pull, as on a weighing scale.
    tracker_.set_frozen( false );
    EXPECT_TRUE( tracker_.on_sample( 20.0F, 1s ) );
}

TEST_F( PullTrackerTest, FrozenHoldsAPendingReset )
{
    EXPECT_TRUE( tracker_.on_sample( 20.0F, 0ms ) );
    EXPECT_FALSE( tracker_.on_sample( 0.0F, 100ms ) );
    EXPECT_FALSE( tracker_.on_sample( 0.0F, 400ms ) ); // the pull ends

    tracker_.set_frozen( true );
    EXPECT_FALSE( tracker_.on_sample( 0.0F, 6s ) );
    EXPECT_FLOAT_EQ( tracker_.peak(), 20.0F );

    tracker_.set_frozen( false );
    EXPECT_FALSE( tracker_.on_sample( 0.0F, 7s ) );
    EXPECT_FLOAT_EQ( tracker_.peak(), 0.0F );
}

} // namespace
