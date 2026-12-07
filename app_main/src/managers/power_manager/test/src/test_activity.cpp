/**
 * @file test_activity.cpp
 * @brief Unit tests of power_manager::Activity against a mocked PMIC, client and fuel gauge.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "activity.hpp"
#include "mock_client.hpp"
#include "mock_pmic.hpp"

#include <chrono>
#include <expected>
#include <fw/settings.hpp>
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <hal/mocks/mock_fuel_gauge.hpp>
#include <system_error>

namespace
{

using namespace std::chrono_literals;
using gesture::Gesture;
using power_manager::activity_check_interval;
using progressor::Opcode;
using testing::_;
using testing::NiceMock;
using testing::Return;
using testing::StrictMock;

constexpr power_manager::IdleTimeouts timeouts{ .disconnected = 300s, .connected = 600s };

class ActivityTest : public testing::Test
{
protected:
    void SetUp() override
    {
        ASSERT_TRUE( fw::settings::init() );
    }

    /** @brief Run the checks that fit in @p duration, all expected to succeed. */
    void idle_for( std::chrono::seconds duration )
    {
        for( auto elapsed = 0s; elapsed < duration; elapsed += activity_check_interval ) {
            ASSERT_TRUE( activity_.check() );
        }
    }

    StrictMock<pmic_svc::MockPmic> pmic_;
    StrictMock<ble_svc::MockClient> client_;
    NiceMock<hal::mocks::MockFuelGauge> fuel_;
    power_manager::Gauge gauge_{ fuel_ };
    power_manager::Activity activity_{ pmic_, client_, gauge_, timeouts };
};

TEST_F( ActivityTest, CountsIdleTime )
{
    idle_for( 60s );
    EXPECT_EQ( activity_.idle(), 60s );
}

TEST_F( ActivityTest, PowersOffAfterTheTimeoutWithoutAClient )
{
    idle_for( 290s );
    EXPECT_CALL( pmic_, ship_mode() ).WillOnce( Return( fw::Result<>{} ) );
    EXPECT_TRUE( activity_.check() );
}

TEST_F( ActivityTest, SavesTheGaugeBeforePoweringOff )
{
    ON_CALL( fuel_, state_size() ).WillByDefault( Return( 4 ) );
    ASSERT_TRUE( gauge_.update( {}, 0s ) ); // started, so there is a state to save
    idle_for( 290s );
    testing::InSequence const in_order;
    EXPECT_CALL( fuel_, save_state( _ ) ).WillOnce( Return( fw::Result<>{} ) );
    EXPECT_CALL( pmic_, ship_mode() ).WillOnce( Return( fw::Result<>{} ) );
    EXPECT_TRUE( activity_.check() );
}

TEST_F( ActivityTest, CommandsKeepItAwake )
{
    idle_for( 200s );
    activity_.on_command( Opcode::tare );
    EXPECT_EQ( activity_.idle(), 0s );
}

TEST_F( ActivityTest, ConfigurationKeepsItAwake )
{
    idle_for( 200s );
    activity_.on_configuration();
    EXPECT_EQ( activity_.idle(), 0s );
}

TEST_F( ActivityTest, BatteryPollsDoNotKeepItAwake )
{
    idle_for( 200s );
    activity_.on_command( Opcode::sample_battery );
    activity_.on_command( Opcode::get_battery_status );
    activity_.on_command( Opcode::get_sample_rate );
    EXPECT_EQ( activity_.idle(), 200s );
}

TEST_F( ActivityTest, CalibrationCommandsKeepItAwake )
{
    idle_for( 200s );
    activity_.on_command( Opcode::add_calibration_point );
    EXPECT_EQ( activity_.idle(), 0s );
}

TEST_F( ActivityTest, ButtonGesturesKeepItAwake )
{
    for( auto const gesture : { Gesture::single, Gesture::double_press, Gesture::long_started, Gesture::long_cancelled } ) {
        idle_for( 200s );
        ASSERT_TRUE( activity_.on_button( gesture ) );
        EXPECT_EQ( activity_.idle(), 0s ) << static_cast<int>( gesture );
    }
}

TEST_F( ActivityTest, ALongPressPowersOff )
{
    ON_CALL( fuel_, state_size() ).WillByDefault( Return( 4 ) );
    ASSERT_TRUE( gauge_.update( {}, 0s ) ); // started, so there is a state to save
    testing::InSequence const in_order;
    EXPECT_CALL( fuel_, save_state( _ ) ).WillOnce( Return( fw::Result<>{} ) );
    EXPECT_CALL( pmic_, ship_mode() ).WillOnce( Return( fw::Result<>{} ) );

    EXPECT_TRUE( activity_.on_button( Gesture::long_completed ) );
}

TEST_F( ActivityTest, ALongPressDisconnectsTheClientThenPowersOff )
{
    ASSERT_TRUE( activity_.on_client_connection( true ) );
    EXPECT_CALL( client_, disconnect() ).WillOnce( Return( fw::Result<>{} ) );
    ASSERT_TRUE( activity_.on_button( Gesture::long_completed ) ); // no ship mode yet: StrictMock

    EXPECT_CALL( pmic_, ship_mode() ).WillOnce( Return( fw::Result<>{} ) );
    EXPECT_TRUE( activity_.on_client_connection( false ) );
}

TEST_F( ActivityTest, ALongPressPowersOffAtTheNextCheckIfTheClientStaysConnected )
{
    ASSERT_TRUE( activity_.on_client_connection( true ) );
    EXPECT_CALL( client_, disconnect() ).WillOnce( Return( fw::Result<>{} ) );
    ASSERT_TRUE( activity_.on_button( Gesture::long_completed ) );

    EXPECT_CALL( pmic_, ship_mode() ).WillOnce( Return( fw::Result<>{} ) );
    EXPECT_TRUE( activity_.check() );
}

TEST_F( ActivityTest, ALongPressPowersOffAtOnceIfTheDisconnectFails )
{
    for( auto const error : { std::errc::io_error, std::errc::not_connected } ) {
        SCOPED_TRACE( static_cast<int>( error ) );
        ASSERT_TRUE( activity_.on_client_connection( true ) );
        EXPECT_CALL( client_, disconnect() ).WillOnce( Return( std::unexpected( error ) ) );
        EXPECT_CALL( pmic_, ship_mode() ).WillOnce( Return( fw::Result<>{} ) );

        EXPECT_TRUE( activity_.on_button( Gesture::long_completed ) );
    }
}

TEST_F( ActivityTest, ActivityDoesNotCancelALongPressPowerOff )
{
    ASSERT_TRUE( activity_.on_client_connection( true ) );
    EXPECT_CALL( client_, disconnect() ).WillOnce( Return( fw::Result<>{} ) );
    ASSERT_TRUE( activity_.on_button( Gesture::long_completed ) );

    activity_.on_command( Opcode::tare );
    activity_.on_pull();
    ASSERT_TRUE( activity_.on_button( Gesture::single ) );

    EXPECT_CALL( pmic_, ship_mode() ).WillOnce( Return( fw::Result<>{} ) );
    EXPECT_TRUE( activity_.on_client_connection( false ) );
}

TEST_F( ActivityTest, DoesNotPowerOffOnUsb )
{
    activity_.on_external_power( true );
    idle_for( 3600s ); // no ship mode: StrictMock

    ASSERT_TRUE( activity_.on_client_connection( true ) );
    idle_for( 3600s ); // no disconnect either
}

TEST_F( ActivityTest, UnpluggingRestartsTheCount )
{
    activity_.on_external_power( true );
    idle_for( 600s );
    activity_.on_external_power( false );
    EXPECT_EQ( activity_.idle(), 0s );

    idle_for( 290s );
    EXPECT_CALL( pmic_, ship_mode() ).WillOnce( Return( fw::Result<>{} ) );
    EXPECT_TRUE( activity_.check() );
}

TEST_F( ActivityTest, ReadingsWithoutUsbDoNotKeepItAwake )
{
    for( auto elapsed = 0s; elapsed < 290s; elapsed += activity_check_interval ) {
        activity_.on_external_power( false );
        ASSERT_TRUE( activity_.check() );
    }

    EXPECT_CALL( pmic_, ship_mode() ).WillOnce( Return( fw::Result<>{} ) );
    EXPECT_TRUE( activity_.check() );
}

TEST_F( ActivityTest, PluggingInCancelsAnIdleDisconnect )
{
    ASSERT_TRUE( activity_.on_client_connection( true ) );
    idle_for( 590s );
    EXPECT_CALL( client_, disconnect() ).WillOnce( Return( fw::Result<>{} ) );
    ASSERT_TRUE( activity_.check() );
    ASSERT_TRUE( activity_.on_client_connection( false ) ); // the disconnection asked for

    activity_.on_external_power( true );
    EXPECT_TRUE( activity_.check() ); // no ship mode: StrictMock
}

TEST_F( ActivityTest, ALongPressOnUsbDoesNothing )
{
    activity_.on_external_power( true );
    EXPECT_TRUE( activity_.on_button( Gesture::long_completed ) );

    ASSERT_TRUE( activity_.on_client_connection( true ) );
    EXPECT_TRUE( activity_.on_button( Gesture::long_completed ) ); // no disconnect, no ship mode
}

TEST_F( ActivityTest, AFailedLongPressPowerOffStartsCountingAgain )
{
    idle_for( 200s );
    EXPECT_CALL( pmic_, ship_mode() ).WillOnce( Return( std::unexpected( std::errc::io_error ) ) );

    EXPECT_EQ( activity_.on_button( Gesture::long_completed ), std::unexpected( std::errc::io_error ) );
    EXPECT_EQ( activity_.idle(), 0s );
}

TEST_F( ActivityTest, AMeasurementStartingOrStoppingKeepsItAwake )
{
    idle_for( 200s );
    activity_.on_measurement();
    EXPECT_EQ( activity_.idle(), 0s );
}

TEST_F( ActivityTest, PullsKeepItAwake )
{
    ASSERT_TRUE( activity_.on_client_connection( true ) );
    activity_.on_measurement();
    for( int minute = 0; minute < 60; ++minute ) {
        idle_for( 60s );
        activity_.on_pull();
    }

    EXPECT_EQ( activity_.idle(), 0s ); // an hour of pulls: no disconnect (StrictMock fails on any call)
}

TEST_F( ActivityTest, AMeasurementNobodyPullsOnIdlesLikeAConnection )
{
    ASSERT_TRUE( activity_.on_client_connection( true ) );
    activity_.on_measurement();
    idle_for( 590s );
    EXPECT_CALL( client_, disconnect() ).WillOnce( Return( fw::Result<>{} ) );

    idle_for( 10s );
}

TEST_F( ActivityTest, WaitsLongerWithAClient )
{
    ASSERT_TRUE( activity_.on_client_connection( true ) );
    idle_for( 590s ); // past the 300 s without a client
    EXPECT_EQ( activity_.idle(), 590s );
}

TEST_F( ActivityTest, DisconnectsTheClientThenPowersOff )
{
    ASSERT_TRUE( activity_.on_client_connection( true ) );
    idle_for( 590s );

    EXPECT_CALL( client_, disconnect() ).WillOnce( Return( fw::Result<>{} ) );
    ASSERT_TRUE( activity_.check() );

    ASSERT_TRUE( activity_.on_client_connection( false ) ); // the disconnection asked for
    EXPECT_CALL( pmic_, ship_mode() ).WillOnce( Return( fw::Result<>{} ) );
    EXPECT_TRUE( activity_.check() );
}

TEST_F( ActivityTest, AReconnectionCancelsThePowerOff )
{
    ASSERT_TRUE( activity_.on_client_connection( true ) );
    idle_for( 590s );
    EXPECT_CALL( client_, disconnect() ).WillOnce( Return( fw::Result<>{} ) );
    ASSERT_TRUE( activity_.check() );
    ASSERT_TRUE( activity_.on_client_connection( false ) );

    ASSERT_TRUE( activity_.on_client_connection( true ) );
    ASSERT_TRUE( activity_.check() ); // no power-off
    EXPECT_EQ( activity_.idle(), activity_check_interval );
}

TEST_F( ActivityTest, AFailedPowerOffStartsCountingAgain )
{
    idle_for( 290s );
    EXPECT_CALL( pmic_, ship_mode() ).WillOnce( Return( std::unexpected( std::errc::io_error ) ) );

    EXPECT_EQ( activity_.check(), std::unexpected( std::errc::io_error ) );
    EXPECT_EQ( activity_.idle(), 0s );
}

} // namespace
