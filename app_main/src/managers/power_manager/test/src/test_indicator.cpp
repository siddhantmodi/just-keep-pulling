/**
 * @file test_indicator.cpp
 * @brief Unit tests of power_manager::Indicator against a mock LED that remembers its Look.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "indicator.hpp"
#include "mock_led.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

namespace
{

using led_svc::Color;
using led_svc::Effect;
using led_svc::Look;
using power_manager::led_percent;
using testing::_;
using testing::InSequence;
using testing::NiceMock;
using testing::Return;

constexpr Look breathing_blue{ .color = Color::blue, .effect = Effect::breathe, .percent = led_percent };
constexpr Look green{ .color = Color::green, .effect = Effect::solid, .percent = led_percent };
constexpr Look blinking_red{ .color = Color::red, .effect = Effect::blink, .percent = led_percent };

class IndicatorTest : public testing::Test
{
protected:
    IndicatorTest()
    {
        ON_CALL( led_, look() ).WillByDefault( [this] { return look_; } );
        ON_CALL( led_, show( _ ) )
            .WillByDefault(
                [this]( const Look &look )
                {
                    look_ = look;
                    return fw::Result<>{};
                } );
        ON_CALL( led_, play_intro( _ ) ).WillByDefault( Return( fw::Result<>{} ) );
    }

    NiceMock<led_svc::MockLed> led_;
    power_manager::Indicator indicator_{ led_ };
    Look look_{};
};

TEST_F( IndicatorTest, StartsWithTheIntroIntoBreathingBlue )
{
    InSequence order;
    EXPECT_CALL( led_, play_intro( led_percent ) );
    EXPECT_CALL( led_, show( breathing_blue ) );
    ASSERT_TRUE( indicator_.start() );
}

TEST_F( IndicatorTest, GreenWithAClient )
{
    ASSERT_TRUE( indicator_.on_client_connection( true ) );
    EXPECT_EQ( look_, green );

    ASSERT_TRUE( indicator_.on_client_connection( false ) );
    EXPECT_EQ( look_, breathing_blue );
}

TEST_F( IndicatorTest, BlinksRedOnALowBatteryUntilItRecovers )
{
    ASSERT_TRUE( indicator_.on_client_connection( true ) );
    ASSERT_TRUE( indicator_.on_battery( 10 ) );
    EXPECT_EQ( look_, blinking_red );

    ASSERT_TRUE( indicator_.on_battery( 11 ) );
    EXPECT_EQ( look_, green );
}

TEST_F( IndicatorTest, OffWhileSleeping )
{
    ASSERT_TRUE( indicator_.on_battery( 5 ) );
    ASSERT_TRUE( indicator_.on_sleep( true ) );
    EXPECT_EQ( look_, Look{} );

    ASSERT_TRUE( indicator_.on_sleep( false ) );
    EXPECT_EQ( look_, blinking_red );
}

} // namespace
