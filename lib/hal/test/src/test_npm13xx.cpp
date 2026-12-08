/**
 * @file test_npm13xx.cpp
 * @brief hal::zephyr::Npm13xxCharger and RegulatorShipMode against the nPM1300 emulator,
 *        through Zephyr's own nPM13xx drivers.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/device.h>
#include <zephyr/drivers/emul.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/gpio/gpio_emul.h>
#include <zephyr/kernel.h>

#include <gtest/gtest.h>
#include <hal/zephyr/npm13xx_charger.hpp>
#include <hal/zephyr/regulator_ship_mode.hpp>
#include <jkp/drivers/npm1300_emul.h>

namespace
{

const emul *const pmic = EMUL_DT_GET( DT_NODELABEL( pmic ) );

// Long enough for the MFD's work to run.
constexpr k_timeout_t delivery = K_MSEC( 50 );

K_SEM_DEFINE( usb_changes, 0, 1 );

void on_usb_change()
{
    k_sem_give( &usb_changes );
}

// Static, as in the app: the MFD keeps calling it after the test.
constinit hal::zephyr::Npm13xxCharger watched{ DEVICE_DT_GET( DT_NODELABEL( pmic_charger ) ), DEVICE_DT_GET( DT_NODELABEL( pmic ) ) };
const gpio_dt_spec usb_key = GPIO_DT_SPEC_GET( DT_NODELABEL( usb_key_pin ), gpios );

/** @brief Press and release the USB key, waiting out gpio-keys' debounce each time. */
void press_usb_key()
{
    ASSERT_EQ( gpio_emul_input_set( usb_key.port, usb_key.pin, 1 ), 0 );
    k_sleep( K_MSEC( 100 ) );
    ASSERT_EQ( gpio_emul_input_set( usb_key.port, usb_key.pin, 0 ), 0 );
    k_sleep( K_MSEC( 100 ) );
}

class Npm13xxTest : public ::testing::Test
{
protected:
    void TearDown() override
    {
        npm1300_emul_set_battery_mv( pmic, 3750 );
        npm1300_emul_set_charging( pmic, false );
        npm1300_emul_set_charge_complete( pmic, false );
        npm1300_emul_set_vbus( pmic, false );
    }

    hal::zephyr::Npm13xxCharger charger_{ DEVICE_DT_GET( DT_NODELABEL( pmic_charger ) ), DEVICE_DT_GET( DT_NODELABEL( pmic ) ) };
    hal::zephyr::RegulatorShipMode ship_mode_{ DEVICE_DT_GET( DT_NODELABEL( pmic_regulators ) ) };
};

TEST_F( Npm13xxTest, InitSucceedsForReadyDevices )
{
    EXPECT_TRUE( charger_.init() );
    EXPECT_TRUE( ship_mode_.init() );
}

TEST_F( Npm13xxTest, ReadsTheBatteryVoltage )
{
    auto status = charger_.read();
    ASSERT_TRUE( status );
    EXPECT_EQ( status->millivolts, 3750U ); // 768 codes of 5000/1024 mV: exact
    EXPECT_EQ( status->charge, hal::ChargeState::idle );
    EXPECT_FALSE( status->external_power );
}

TEST_F( Npm13xxTest, ReadsTheCurrentAndDieTemperature )
{
    auto status = charger_.read();
    ASSERT_TRUE( status );
    EXPECT_EQ( status->microamps, 0 );
    EXPECT_NEAR( status->die_millicelsius, 25'000, 1'000 );
}

TEST_F( Npm13xxTest, ReportsChargingAndUsbPower )
{
    npm1300_emul_set_charging( pmic, true );
    npm1300_emul_set_vbus( pmic, true );
    auto status = charger_.read();
    ASSERT_TRUE( status );
    EXPECT_EQ( status->charge, hal::ChargeState::constant_current );
    EXPECT_TRUE( status->charging() );
    EXPECT_TRUE( status->external_power );
}

TEST_F( Npm13xxTest, ReportsTheChargeComplete )
{
    npm1300_emul_set_charge_complete( pmic, true );
    npm1300_emul_set_vbus( pmic, true );
    auto status = charger_.read();
    ASSERT_TRUE( status );
    EXPECT_EQ( status->charge, hal::ChargeState::complete );
    EXPECT_FALSE( status->charging() );
}

TEST_F( Npm13xxTest, UsbPowerWithoutChargingIsNotCharging )
{
    npm1300_emul_set_vbus( pmic, true );
    auto status = charger_.read();
    ASSERT_TRUE( status );
    EXPECT_FALSE( status->charging() );
    EXPECT_TRUE( status->external_power );
}

TEST_F( Npm13xxTest, ReportsUsbComingAndGoing )
{
    ASSERT_TRUE( watched.watch_external_power( on_usb_change ) );

    npm1300_emul_set_vbus( pmic, true );
    EXPECT_EQ( k_sem_take( &usb_changes, delivery ), 0 );

    npm1300_emul_set_vbus( pmic, false );
    EXPECT_EQ( k_sem_take( &usb_changes, delivery ), 0 );
}

TEST_F( Npm13xxTest, TheUsbKeyPlugsUsbInAndOut )
{
    press_usb_key();
    auto status = charger_.read();
    ASSERT_TRUE( status );
    EXPECT_TRUE( status->external_power );

    press_usb_key();
    status = charger_.read();
    ASSERT_TRUE( status );
    EXPECT_FALSE( status->external_power );
}

TEST_F( Npm13xxTest, PowerOffOnUsbDoesNotEnterShipMode )
{
    npm1300_emul_set_vbus( pmic, true );
    EXPECT_TRUE( ship_mode_.power_off() );
    EXPECT_FALSE( npm1300_emul_in_ship_mode( pmic ) );
}

// Last: the emulator stays in ship mode afterwards.
TEST_F( Npm13xxTest, PowerOffEntersShipMode )
{
    EXPECT_FALSE( npm1300_emul_in_ship_mode( pmic ) );
    EXPECT_TRUE( ship_mode_.power_off() );
    EXPECT_TRUE( npm1300_emul_in_ship_mode( pmic ) );
}

} // namespace
