/**
 * @file test_tare.cpp
 * @brief Unit tests for finding a new zero (UI spec: Tare).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "tare.hpp"

#include <chrono>
#include <cstdint>
#include <gtest/gtest.h>
#include <optional>

using namespace std::chrono_literals;

namespace
{

constexpr tare::Config spec_config{ .steady_kg = 0.020F, .steady_for = 200ms, .timeout = 2s };
constexpr std::chrono::microseconds period = 5ms;

class TareTest : public ::testing::Test
{
protected:
    /**
     * @brief Feed samples every period from @p from until before @p until,
     *        alternating between @p kg and @p kg + @p swing (raw @p raw and @p raw + 2).
     * @return The first result, if any.
     */
    std::optional<tare::Result> feed( std::chrono::microseconds from, std::chrono::microseconds until, float kg, float swing, std::int32_t raw )
    {
        bool high = false;
        for( auto at = from; at < until; at += period ) {
            if( auto result = search_.on_sample( high ? kg + swing : kg, high ? raw + 2 : raw, at ) ) {
                ended_at_ = at;
                return result;
            }

            high = !high;
        }

        return std::nullopt;
    }

    tare::Search search_{ spec_config };
    std::chrono::microseconds ended_at_{ 0 };
};

TEST_F( TareTest, ASteadyReadingGivesItsMeanCode )
{
    search_.start();
    auto const result = feed( 0ms, 1s, 0.100F, 0.010F, 1000 );

    ASSERT_TRUE( result );
    EXPECT_TRUE( result->steady );
    EXPECT_EQ( result->zero, 1001 );
    EXPECT_EQ( ended_at_, 200ms );
    EXPECT_FALSE( search_.searching() );
}

TEST_F( TareTest, AnyLoadCanBeTheZero )
{
    search_.start();
    auto const result = feed( 0ms, 1s, 25.0F, 0.010F, -40000 );

    ASSERT_TRUE( result );
    EXPECT_TRUE( result->steady );
    EXPECT_EQ( result->zero, -39999 );
}

TEST_F( TareTest, MovingMoreThanTheLimitStartsTheWaitAgain )
{
    search_.start();
    EXPECT_FALSE( feed( 0ms, 150ms, 0.100F, 0.010F, 1000 ) );

    auto const result = feed( 150ms, 1s, 0.130F, 0.010F, 1100 );
    ASSERT_TRUE( result );
    EXPECT_TRUE( result->steady );
    EXPECT_EQ( result->zero, 1101 ); // only the samples since the move
    EXPECT_EQ( ended_at_, 350ms );
}

TEST_F( TareTest, NoSteadyReadingWithinTheTimeoutIsNotSteady )
{
    search_.start();
    auto const result = feed( 0ms, 3s, 0.100F, 0.030F, 1000 );

    ASSERT_TRUE( result );
    EXPECT_FALSE( result->steady );
    EXPECT_EQ( ended_at_, 2s );
    EXPECT_FALSE( search_.searching() );
}

TEST_F( TareTest, TheTimeoutCountsFromTheFirstSample )
{
    search_.start();
    EXPECT_FALSE( feed( 10s, 12s, 0.100F, 0.030F, 1000 ) );

    auto const result = feed( 12s, 13s, 0.100F, 0.030F, 1000 );
    ASSERT_TRUE( result );
    EXPECT_FALSE( result->steady );
}

TEST_F( TareTest, SamplesOutsideASearchAreIgnored )
{
    EXPECT_FALSE( search_.searching() );
    EXPECT_FALSE( feed( 0ms, 1s, 0.100F, 0.0F, 1000 ) );
}

TEST_F( TareTest, ACancelledSearchEndsWithoutAResult )
{
    search_.start();
    EXPECT_FALSE( feed( 0ms, 100ms, 0.100F, 0.0F, 1000 ) );

    search_.cancel();
    EXPECT_FALSE( search_.searching() );
    EXPECT_FALSE( feed( 100ms, 1s, 0.100F, 0.0F, 1000 ) );
}

TEST_F( TareTest, StartingAgainSearchesAfresh )
{
    search_.start();
    EXPECT_FALSE( feed( 0ms, 150ms, 0.100F, 0.0F, 1000 ) );

    search_.start();
    EXPECT_TRUE( search_.searching() );
    auto const result = feed( 5s, 6s, 0.500F, 0.0F, 5000 );
    ASSERT_TRUE( result );
    EXPECT_EQ( result->zero, 5001 );
    EXPECT_EQ( ended_at_, 5200ms );
}

} // namespace
