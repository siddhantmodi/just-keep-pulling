/**
 * @file test_button_svc.cpp
 * @brief Tests that the button service turns key events into gestures on the
 *        button channel, on time. The gesture rules are the gesture module's.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "channels.hpp"

#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/gpio/gpio_emul.h>
#include <zephyr/kernel.h>
#include <zephyr/zbus/zbus.h>

#include <gtest/gtest.h>
#include <optional>
#include <ostream>

using gesture::Gesture;

namespace gesture
{

// Found by gtest through argument-dependent lookup, so failures name the gesture.
void PrintTo( Gesture gesture, std::ostream *os )
{
    switch( gesture ) {
    case Gesture::single:
        *os << "single";
        return;
    case Gesture::double_press:
        *os << "double_press";
        return;
    case Gesture::long_started:
        *os << "long_started";
        return;
    case Gesture::long_cancelled:
        *os << "long_cancelled";
        return;
    case Gesture::long_completed:
        *os << "long_completed";
        return;
    }

    *os << "Gesture(" << static_cast<int>( gesture ) << ")";
}

} // namespace gesture

namespace
{

constexpr gpio_dt_spec button = GPIO_DT_SPEC_GET( DT_NODELABEL( test_button ), gpios );

K_MSGQ_DEFINE( published, sizeof( channels::Button ), 8, alignof( channels::Button ) );

void on_button( const zbus_channel *chan )
{
    k_msgq_put( &published, zbus_chan_const_msg( chan ), K_NO_WAIT );
}

ZBUS_LISTENER_DEFINE( test_button_listener, on_button );
ZBUS_CHAN_ADD_OBS( button_chan, test_button_listener, 0 );

std::optional<Gesture> next_gesture()
{
    channels::Button message{};
    if( k_msgq_get( &published, &message, K_NO_WAIT ) != 0 ) {
        return std::nullopt;
    }

    return message.gesture;
}

void set_button( bool pressed )
{
    ASSERT_EQ( gpio_emul_input_set( button.port, button.pin, pressed ? 1 : 0 ), 0 );
}

class ButtonSvcTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        k_msgq_purge( &published );
    }

    void TearDown() override
    {
        // Released, and past every deadline, so the next test starts idle.
        set_button( false );
        k_sleep( K_SECONDS( 4 ) );
        k_msgq_purge( &published );
    }
};

TEST_F( ButtonSvcTest, ShortPressIsPublishedAsSingleOnceTheWindowCloses )
{
    set_button( true );
    k_sleep( K_MSEC( 100 ) );
    set_button( false );
    k_sleep( K_MSEC( 150 ) ); // inside the window
    EXPECT_EQ( next_gesture(), std::nullopt );

    k_sleep( K_MSEC( 200 ) );
    EXPECT_EQ( next_gesture(), Gesture::single );
    EXPECT_EQ( next_gesture(), std::nullopt );
}

TEST_F( ButtonSvcTest, TwoQuickPressesArePublishedAsDouble )
{
    set_button( true );
    k_sleep( K_MSEC( 80 ) );
    set_button( false );
    k_sleep( K_MSEC( 80 ) );
    set_button( true );
    k_sleep( K_MSEC( 80 ) );
    set_button( false );
    k_sleep( K_SECONDS( 1 ) );

    EXPECT_EQ( next_gesture(), Gesture::double_press );
    EXPECT_EQ( next_gesture(), std::nullopt );
}

TEST_F( ButtonSvcTest, HoldingIsPublishedAsALongPressThatStartsThenCompletes )
{
    set_button( true );
    k_sleep( K_MSEC( 900 ) );
    EXPECT_EQ( next_gesture(), std::nullopt );

    k_sleep( K_MSEC( 200 ) );
    EXPECT_EQ( next_gesture(), Gesture::long_started );

    k_sleep( K_SECONDS( 2 ) );
    EXPECT_EQ( next_gesture(), Gesture::long_completed );

    set_button( false );
    k_sleep( K_MSEC( 500 ) );
    EXPECT_EQ( next_gesture(), std::nullopt );
}

} // namespace
