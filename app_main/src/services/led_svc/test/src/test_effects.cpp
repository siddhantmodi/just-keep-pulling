/**
 * @file test_effects.cpp
 * @brief led_svc's frames: solid, breathe, blink and the intro.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "effects.hpp"

#include <gtest/gtest.h>

namespace
{

using namespace std::chrono_literals;
using led_svc::animated;
using led_svc::Color;
using led_svc::Effect;
using led_svc::frame;
using led_svc::intro_frame;
using led_svc::Look;
using led_svc::Rgb;

TEST( EffectsTest, SolidIsTheColorAtItsBrightness )
{
    Look const look{ .color = Color::green, .effect = Effect::solid, .percent = 30 };
    EXPECT_EQ( frame( look, 0ms ), ( Rgb{ .green = 30 } ) );
    EXPECT_EQ( frame( look, 12'345ms ), ( Rgb{ .green = 30 } ) );
    EXPECT_FALSE( animated( look ) );
}

TEST( EffectsTest, OffIsDarkWhateverTheEffect )
{
    EXPECT_EQ( frame( { .color = Color::off, .effect = Effect::breathe, .percent = 30 }, 0ms ), Rgb{} );
    EXPECT_FALSE( animated( { .color = Color::off, .effect = Effect::blink, .percent = 30 } ) );
}

TEST( EffectsTest, BreatheStartsFullFallsToOffAndRepeats )
{
    Look const look{ .color = Color::blue, .effect = Effect::breathe, .percent = 30 };
    EXPECT_TRUE( animated( look ) );
    EXPECT_EQ( frame( look, 0ms ), ( Rgb{ .blue = 30 } ) );
    EXPECT_EQ( frame( look, 1500ms ), Rgb{} );
    EXPECT_EQ( frame( look, 3000ms ), ( Rgb{ .blue = 30 } ) );
    EXPECT_LT( frame( look, 750ms ).blue, 15 ); // longer near off than near full
    EXPECT_GT( frame( look, 750ms ).blue, 0 );
    EXPECT_NEAR( frame( look, 750ms ).blue, frame( look, 2250ms ).blue, 1 ); // symmetric, up to rounding
}

TEST( EffectsTest, BlinkIsOnForAQuarterOfEachSecond )
{
    Look const look{ .color = Color::red, .effect = Effect::blink, .percent = 30 };
    EXPECT_EQ( frame( look, 0ms ), ( Rgb{ .red = 30 } ) );
    EXPECT_EQ( frame( look, 249ms ), ( Rgb{ .red = 30 } ) );
    EXPECT_EQ( frame( look, 250ms ), Rgb{} );
    EXPECT_EQ( frame( look, 999ms ), Rgb{} );
    EXPECT_EQ( frame( look, 1000ms ), ( Rgb{ .red = 30 } ) );
}

TEST( EffectsTest, TheIntroRunsRedGreenBlue )
{
    Look const next{};
    EXPECT_EQ( intro_frame( 0ms, 30, next ), ( Rgb{ .red = 30 } ) );
    EXPECT_EQ( intro_frame( 625ms, 30, next ), ( Rgb{ .red = 30, .green = 30 } ) ); // yellow
    EXPECT_EQ( intro_frame( 1250ms, 30, next ), ( Rgb{ .green = 30 } ) );
    EXPECT_EQ( intro_frame( 1875ms, 30, next ), ( Rgb{ .green = 30, .blue = 30 } ) ); // cyan
    EXPECT_EQ( intro_frame( 2499ms, 30, next ).blue, 30 );
}

TEST( EffectsTest, TheIntroFadesIntoTheNextLook )
{
    Look const green{ .color = Color::green, .effect = Effect::solid, .percent = 30 };
    EXPECT_EQ( intro_frame( 2500ms, 30, green ), ( Rgb{ .blue = 30 } ) );
    EXPECT_EQ( intro_frame( 2750ms, 30, green ), ( Rgb{ .green = 15, .blue = 15 } ) );
    EXPECT_EQ( intro_frame( 3000ms, 30, green ), ( Rgb{ .green = 30 } ) );

    Look const breathing{ .color = Color::blue, .effect = Effect::breathe, .percent = 30 };
    EXPECT_EQ( intro_frame( 2750ms, 30, breathing ), ( Rgb{ .blue = 30 } ) ); // seamless: breathing starts full
}

} // namespace
