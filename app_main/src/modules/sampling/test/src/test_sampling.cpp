/**
 * @file test_sampling.cpp
 * @brief Unit tests for picking how the load cell samples (UI spec: Sample rates).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "sampling.hpp"

#include <chrono>
#include <gtest/gtest.h>

using sampling::Mode;
using sampling::Pacer;
using namespace std::chrono_literals;

namespace
{

// The UI spec's: 0.3 kg, back to idle after 10 s.
constexpr sampling::Config spec_config{ .change_kg = 0.3F, .quiet_for = 10s };

class PacerTest : public ::testing::Test
{
protected:
    Pacer pacer_{ spec_config };
};

class LivePacerTest : public PacerTest
{
protected:
    void SetUp() override
    {
        pacer_.on_live( true );
        pacer_.on_reading( 0.0F, 0ms );
    }
};

TEST_F( PacerTest, OffUntilTheLiveScreenIsUp )
{
    EXPECT_EQ( pacer_.mode( false, false, 0ms ), Mode::off );

    pacer_.on_live( true );
    EXPECT_EQ( pacer_.mode( false, false, 0ms ), Mode::idle );
}

TEST_F( PacerTest, TheFirstReadingIsNotAChange )
{
    pacer_.on_live( true );
    pacer_.on_reading( 5.0F, 0ms );

    EXPECT_EQ( pacer_.mode( false, false, 0ms ), Mode::idle );
}

TEST_F( PacerTest, BusyIsFullRateEvenWithoutTheLiveScreen )
{
    EXPECT_EQ( pacer_.mode( true, false, 0ms ), Mode::full );

    pacer_.on_live( true );
    EXPECT_EQ( pacer_.mode( true, false, 0ms ), Mode::full );
}

TEST_F( LivePacerTest, AMoveOfMoreThanTheChangeIsFullRate )
{
    pacer_.on_reading( 0.31F, 200ms );

    EXPECT_EQ( pacer_.mode( false, false, 200ms ), Mode::full );
}

TEST_F( LivePacerTest, ADropCountsToo )
{
    pacer_.on_reading( -0.31F, 200ms );

    EXPECT_EQ( pacer_.mode( false, false, 200ms ), Mode::full );
}

TEST_F( LivePacerTest, AMoveOfExactlyTheChangeStaysIdle )
{
    pacer_.on_reading( 0.3F, 200ms );
    pacer_.on_reading( -0.3F, 400ms );

    EXPECT_EQ( pacer_.mode( false, false, 400ms ), Mode::idle );
}

TEST_F( LivePacerTest, SmallStepsCountOnceTheyAddUp )
{
    pacer_.on_reading( 0.1F, 200ms );
    pacer_.on_reading( 0.2F, 400ms );
    EXPECT_EQ( pacer_.mode( false, false, 400ms ), Mode::idle );

    pacer_.on_reading( 0.4F, 600ms );
    EXPECT_EQ( pacer_.mode( false, false, 600ms ), Mode::full );
}

TEST_F( LivePacerTest, BackToIdleAfterTheQuietTime )
{
    pacer_.on_reading( 5.0F, 1s );
    pacer_.on_reading( 5.1F, 2s );

    EXPECT_EQ( pacer_.mode( false, false, 1s + 10s - 1us ), Mode::full );
    EXPECT_EQ( pacer_.mode( false, false, 1s + 10s ), Mode::idle );
}

TEST_F( LivePacerTest, ANewChangeRestartsTheQuietTime )
{
    pacer_.on_reading( 5.0F, 1s );
    pacer_.on_reading( 10.0F, 6s );

    EXPECT_EQ( pacer_.mode( false, false, 6s + 10s - 1us ), Mode::full );
    EXPECT_EQ( pacer_.mode( false, false, 6s + 10s ), Mode::idle );
}

TEST_F( LivePacerTest, BusyHoldsFullRatePastTheQuietTime )
{
    pacer_.on_reading( 20.0F, 1s );

    EXPECT_EQ( pacer_.mode( true, false, 1min ), Mode::full );
    EXPECT_EQ( pacer_.mode( false, false, 1min ), Mode::idle );
}

TEST_F( LivePacerTest, APeakOnShowHoldsFullRate )
{
    pacer_.on_reading( 20.0F, 1s );

    EXPECT_EQ( pacer_.mode( false, true, 1min ), Mode::full );
    EXPECT_EQ( pacer_.mode( false, false, 1min ), Mode::idle );
}

TEST_F( PacerTest, APeakAloneIsOffWithoutTheLiveScreen )
{
    EXPECT_EQ( pacer_.mode( false, true, 0ms ), Mode::off );
}

TEST_F( LivePacerTest, WithoutTheLiveScreenAChangeIsOff )
{
    pacer_.on_reading( 5.0F, 1s );
    pacer_.on_live( false );

    EXPECT_EQ( pacer_.mode( false, false, 1s ), Mode::off );
}

TEST_F( LivePacerTest, ATareIsAChange )
{
    pacer_.on_tare( 1s );

    EXPECT_EQ( pacer_.mode( false, false, 1s + 10s - 1us ), Mode::full );
    EXPECT_EQ( pacer_.mode( false, false, 1s + 10s ), Mode::idle );
}

TEST_F( LivePacerTest, ChangesCountFromZeroAfterATare )
{
    pacer_.on_reading( 5.0F, 1s );
    pacer_.on_tare( 2s );
    pacer_.on_reading( 0.2F, 12s );
    EXPECT_EQ( pacer_.mode( false, false, 12s ), Mode::idle );

    pacer_.on_reading( 0.4F, 13s );
    EXPECT_EQ( pacer_.mode( false, false, 13s ), Mode::full );
}

} // namespace
