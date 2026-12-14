/**
 * @file test_npm13xx_shphld.cpp
 * @brief The jkp,npm13xx-shphld input driver against the nPM1300 emulator,
 *        through Zephyr's own nPM13xx MFD driver and its interrupt line.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/device.h>
#include <zephyr/drivers/emul.h>
#include <zephyr/input/input.h>
#include <zephyr/kernel.h>

#include <cstdint>
#include <gtest/gtest.h>
#include <jkp/drivers/npm1300_emul.h>
#include <optional>

namespace
{

struct Key {
    std::uint16_t code;
    std::int32_t value;

    bool operator==( Key const & ) const = default;
};

const emul *const pmic = EMUL_DT_GET( DT_NODELABEL( pmic ) );

// Long enough for the MFD's work and the input thread to run.
constexpr k_timeout_t delivery = K_MSEC( 50 );

K_MSGQ_DEFINE( keys, sizeof( Key ), 8, alignof( Key ) );

void on_input( input_event *event, void * /*user_data*/ )
{
    if( event->type == INPUT_EV_KEY ) {
        Key const key{ .code = event->code, .value = event->value };
        k_msgq_put( &keys, &key, K_NO_WAIT );
    }
}

INPUT_CALLBACK_DEFINE( DEVICE_DT_GET( DT_NODELABEL( pmic_shphld ) ), on_input, nullptr );

std::optional<Key> next_key()
{
    Key key{};
    if( k_msgq_get( &keys, &key, delivery ) != 0 ) {
        return std::nullopt;
    }

    return key;
}

constexpr Key pressed{ .code = INPUT_KEY_POWER, .value = 1 };
constexpr Key released{ .code = INPUT_KEY_POWER, .value = 0 };

class Npm13xxShphldTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        k_msgq_purge( &keys );
    }
};

TEST_F( Npm13xxShphldTest, PressAndReleaseAreReportedAsTheKeyDownThenUp )
{
    npm1300_emul_shphld( pmic, true );
    EXPECT_EQ( next_key(), pressed );

    npm1300_emul_shphld( pmic, false );
    EXPECT_EQ( next_key(), released );
    EXPECT_EQ( next_key(), std::nullopt );
}

TEST_F( Npm13xxShphldTest, PressAndReleaseLatchedTogetherAreReportedPressFirst )
{
    // Both latched before the MFD's work reads them: the chip keeps no order, the MFD reports press first.
    k_sched_lock();
    npm1300_emul_shphld( pmic, true );
    npm1300_emul_shphld( pmic, false );
    k_sched_unlock();

    EXPECT_EQ( next_key(), pressed );
    EXPECT_EQ( next_key(), released );
    EXPECT_EQ( next_key(), std::nullopt );
}

TEST_F( Npm13xxShphldTest, AReleaseAloneIsReported )
{
    // As after a wake from ship mode: the PMIC's reset drops the waking press.
    npm1300_emul_shphld( pmic, false );
    EXPECT_EQ( next_key(), released );
    EXPECT_EQ( next_key(), std::nullopt );
}

} // namespace
