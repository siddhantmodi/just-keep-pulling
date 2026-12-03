/**
 * @file test_led.cpp
 * @brief led_svc::Led on Zephyr's GPIO LED driver, against native_sim's emulated GPIOs.
 *
 * GPIO LEDs are on at any brightness above 0, which is enough to see the
 * service's timing; the brightness levels are effects.hpp's, tested there.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "led.hpp"

#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/gpio/gpio_emul.h>
#include <zephyr/drivers/led.h>
#include <zephyr/kernel.h>

#include <gtest/gtest.h>

namespace
{

using led_svc::Color;
using led_svc::Effect;
using led_svc::Look;

/** @brief Whether the LED on @p pin is lit: they are active low. */
bool lit( gpio_pin_t pin )
{
    return gpio_emul_output_get( DEVICE_DT_GET( DT_NODELABEL( gpio0 ) ), pin ) == 0;
}

class LedTest : public testing::Test
{
protected:
    void SetUp() override
    {
        ASSERT_TRUE( led_.init() );
    }

    void TearDown() override
    {
        ASSERT_TRUE( led_.show( {} ) );
        k_sleep( K_MSEC( 2 * led_svc::frame_interval.count() ) ); // a frame already running finishes before led_ goes
    }

    static void expect_lit( bool red, bool green, bool blue )
    {
        EXPECT_EQ( lit( 0 ), red );
        EXPECT_EQ( lit( 1 ), green );
        EXPECT_EQ( lit( 2 ), blue );
    }

    led_svc::Led led_{ LED_DT_SPEC_GET( DT_ALIAS( status_led_red ) ), LED_DT_SPEC_GET( DT_ALIAS( status_led_green ) ),
                       LED_DT_SPEC_GET( DT_ALIAS( status_led_blue ) ) };
};

TEST_F( LedTest, InitTurnsAllOff )
{
    ASSERT_TRUE( led_.show( { .color = Color::red, .effect = Effect::solid, .percent = 30 } ) );
    ASSERT_TRUE( led_.init() );
    expect_lit( false, false, false );
    EXPECT_EQ( led_.look(), Look{} );
}

TEST_F( LedTest, ShowsOneColorAtATime )
{
    ASSERT_TRUE( led_.show( { .color = Color::green, .effect = Effect::solid, .percent = 30 } ) );
    expect_lit( false, true, false );
    ASSERT_TRUE( led_.show( { .color = Color::blue, .effect = Effect::solid, .percent = 30 } ) );
    expect_lit( false, false, true );
}

TEST_F( LedTest, AnimatesOnItsOwn )
{
    ASSERT_TRUE( led_.show( { .color = Color::red, .effect = Effect::blink, .percent = 30 } ) );
    expect_lit( true, false, false );
    k_sleep( K_MSEC( 500 ) );
    expect_lit( false, false, false );
    k_sleep( K_MSEC( 600 ) );
    expect_lit( true, false, false );
}

TEST_F( LedTest, OffIsImmediateAndStaysOff )
{
    ASSERT_TRUE( led_.show( { .color = Color::blue, .effect = Effect::breathe, .percent = 30 } ) );
    ASSERT_TRUE( led_.show( {} ) );
    expect_lit( false, false, false );
    k_sleep( K_MSEC( 3000 ) );
    expect_lit( false, false, false );
}

TEST_F( LedTest, TheIntroPlaysThenTheLookShows )
{
    ASSERT_TRUE( led_.show( { .color = Color::green, .effect = Effect::solid, .percent = 30 } ) );
    ASSERT_TRUE( led_.play_intro( 30 ) );
    expect_lit( true, false, false ); // the rainbow starts red
    k_sleep( K_MSEC( 1250 ) );
    expect_lit( false, true, false );
    k_sleep( K_MSEC( 2000 ) );
    expect_lit( false, true, false );
    EXPECT_EQ( led_.look().color, Color::green );
}

TEST_F( LedTest, OffEndsTheIntro )
{
    ASSERT_TRUE( led_.play_intro( 30 ) );
    ASSERT_TRUE( led_.show( {} ) );
    expect_lit( false, false, false );
    k_sleep( K_MSEC( 500 ) );
    expect_lit( false, false, false );
}

} // namespace
