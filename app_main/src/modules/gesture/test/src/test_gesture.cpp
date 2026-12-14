/**
 * @file test_gesture.cpp
 * @brief Unit tests for the button gestures (UI spec: Button gestures).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "gesture.hpp"

#include <chrono>
#include <gtest/gtest.h>
#include <optional>

using gesture::Gesture;
using gesture::Recognizer;
using namespace std::chrono_literals;

namespace
{

// The UI spec's timings.
constexpr gesture::Timing spec_timing{ .double_press_window = 300ms, .long_press_start = 1000ms, .long_press_complete = 3000ms };

class GestureTest : public ::testing::Test
{
protected:
    Recognizer recognizer_{ spec_timing };
};

TEST_F( GestureTest, IdleHasNoDeadline )
{
    EXPECT_EQ( recognizer_.deadline(), std::nullopt );
}

TEST_F( GestureTest, ShortPressIsSingleOnceTheWindowCloses )
{
    EXPECT_EQ( recognizer_.on_press( 0ms ), std::nullopt );
    EXPECT_EQ( recognizer_.on_release( 100ms ), std::nullopt );
    EXPECT_EQ( recognizer_.deadline(), 300ms );

    EXPECT_EQ( recognizer_.on_deadline( 300ms ), Gesture::single );
    EXPECT_EQ( recognizer_.deadline(), std::nullopt );
}

TEST_F( GestureTest, PressHeldPastTheWindowIsSingleOnRelease )
{
    EXPECT_EQ( recognizer_.on_press( 0ms ), std::nullopt );
    EXPECT_EQ( recognizer_.on_release( 600ms ), Gesture::single );
    EXPECT_EQ( recognizer_.deadline(), std::nullopt );
}

TEST_F( GestureTest, ReleasedJustUnderOneSecondIsSingle )
{
    EXPECT_EQ( recognizer_.on_press( 0ms ), std::nullopt );
    EXPECT_EQ( recognizer_.on_release( 999ms ), Gesture::single );
}

TEST_F( GestureTest, SecondPressWithinTheWindowIsDoubleOnThatPress )
{
    EXPECT_EQ( recognizer_.on_press( 0ms ), std::nullopt );
    EXPECT_EQ( recognizer_.on_release( 100ms ), std::nullopt );
    EXPECT_EQ( recognizer_.on_press( 250ms ), Gesture::double_press );
    EXPECT_EQ( recognizer_.deadline(), std::nullopt );
    EXPECT_EQ( recognizer_.on_release( 350ms ), std::nullopt );
}

TEST_F( GestureTest, SecondPressOnceTheWindowClosedIsANewPress )
{
    EXPECT_EQ( recognizer_.on_press( 0ms ), std::nullopt );
    EXPECT_EQ( recognizer_.on_release( 100ms ), std::nullopt );
    EXPECT_EQ( recognizer_.on_deadline( 300ms ), Gesture::single );

    EXPECT_EQ( recognizer_.on_press( 300ms ), std::nullopt );
    EXPECT_EQ( recognizer_.deadline(), 1300ms );
}

TEST_F( GestureTest, HoldingTheSecondPressOfADoubleIsIgnored )
{
    EXPECT_EQ( recognizer_.on_press( 0ms ), std::nullopt );
    EXPECT_EQ( recognizer_.on_release( 100ms ), std::nullopt );
    EXPECT_EQ( recognizer_.on_press( 200ms ), Gesture::double_press );
    EXPECT_EQ( recognizer_.deadline(), std::nullopt );
    EXPECT_EQ( recognizer_.on_release( 5000ms ), std::nullopt );
}

TEST_F( GestureTest, HoldingOneSecondStartsALongPress )
{
    EXPECT_EQ( recognizer_.on_press( 0ms ), std::nullopt );
    EXPECT_EQ( recognizer_.deadline(), 1000ms );

    EXPECT_EQ( recognizer_.on_deadline( 1000ms ), Gesture::long_started );
    EXPECT_EQ( recognizer_.deadline(), 3000ms );
}

TEST_F( GestureTest, ReleasingBeforeThreeSecondsCancelsTheLongPress )
{
    EXPECT_EQ( recognizer_.on_press( 0ms ), std::nullopt );
    EXPECT_EQ( recognizer_.on_deadline( 1000ms ), Gesture::long_started );

    EXPECT_EQ( recognizer_.on_release( 2000ms ), Gesture::long_cancelled );
    EXPECT_EQ( recognizer_.deadline(), std::nullopt );
}

TEST_F( GestureTest, HoldingThreeSecondsCompletesTheLongPress )
{
    EXPECT_EQ( recognizer_.on_press( 0ms ), std::nullopt );
    EXPECT_EQ( recognizer_.on_deadline( 1000ms ), Gesture::long_started );

    EXPECT_EQ( recognizer_.on_deadline( 3000ms ), Gesture::long_completed );
    EXPECT_EQ( recognizer_.deadline(), std::nullopt );
    EXPECT_EQ( recognizer_.on_release( 3500ms ), std::nullopt );
}

TEST_F( GestureTest, ReleaseWithoutAPressIsIgnored )
{
    // The press that woke the device happened before the firmware ran.
    EXPECT_EQ( recognizer_.on_release( 50ms ), std::nullopt );
    EXPECT_EQ( recognizer_.deadline(), std::nullopt );

    EXPECT_EQ( recognizer_.on_press( 1000ms ), std::nullopt );
    EXPECT_EQ( recognizer_.on_release( 1100ms ), std::nullopt );
    EXPECT_EQ( recognizer_.on_deadline( 1300ms ), Gesture::single );
}

TEST( GestureTimingTest, WindowIsConfigurable )
{
    Recognizer recognizer{ { .double_press_window = 500ms, .long_press_start = 1000ms, .long_press_complete = 3000ms } };

    EXPECT_EQ( recognizer.on_press( 0ms ), std::nullopt );
    EXPECT_EQ( recognizer.on_release( 100ms ), std::nullopt );
    EXPECT_EQ( recognizer.deadline(), 500ms );
    EXPECT_EQ( recognizer.on_press( 450ms ), Gesture::double_press );
}

TEST( GestureTimingTest, LongPressTimesAreConfigurable )
{
    Recognizer recognizer{ { .double_press_window = 300ms, .long_press_start = 1500ms, .long_press_complete = 4000ms } };

    EXPECT_EQ( recognizer.on_press( 0ms ), std::nullopt );
    EXPECT_EQ( recognizer.on_release( 1200ms ), Gesture::single );

    EXPECT_EQ( recognizer.on_press( 2000ms ), std::nullopt );
    EXPECT_EQ( recognizer.deadline(), 3500ms );
    EXPECT_EQ( recognizer.on_deadline( 3500ms ), Gesture::long_started );
    EXPECT_EQ( recognizer.deadline(), 6000ms );
    EXPECT_EQ( recognizer.on_deadline( 6000ms ), Gesture::long_completed );
}

} // namespace
