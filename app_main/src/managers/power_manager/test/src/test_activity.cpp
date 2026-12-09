/**
 * @file test_activity.cpp
 * @brief Unit tests of power_manager::Activity, on a Shutdown with a mocked PMIC, client and fuel gauge.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "activity.hpp"
#include "channels.hpp"
#include "mock_client.hpp"
#include "mock_pmic.hpp"
#include "power_states.hpp"
#include "shutdown.hpp"

#include <array>
#include <chrono>
#include <expected>
#include <fw/settings.hpp>
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <hal/mocks/mock_fuel_gauge.hpp>
#include <system_error>
#include <utility>
#include <vector>

namespace
{

using namespace std::chrono_literals;
using channels::PowerStatus;
using power_manager::activity_check_interval;
using progressor::Opcode;
using testing::NiceMock;
using testing::Return;
using testing::StrictMock;

constexpr power_manager::IdleTimeouts timeouts{ .disconnected = 300s, .connected = 600s };

/** @brief Run the checks that fit in @p duration. */
void idle( power_manager::Activity &activity, std::chrono::seconds duration )
{
    for( auto elapsed = 0s; elapsed < duration; elapsed += activity_check_interval ) {
        activity.check();
    }
}

class ActivityTest : public testing::Test
{
protected:
    void SetUp() override
    {
        ASSERT_TRUE( fw::settings::init() );
        static_cast<void>( published_power_states() ); // from earlier tests
    }

    void idle_for( std::chrono::seconds duration )
    {
        idle( activity_, duration );
    }

    // Strict: nothing reaches the PMIC or the client unless the shutdown is run.
    StrictMock<pmic_svc::MockPmic> pmic_;
    StrictMock<ble_svc::MockClient> client_;
    NiceMock<hal::mocks::MockFuelGauge> fuel_;
    power_manager::Gauge gauge_{ fuel_ };
    power_manager::Shutdown shutdown_{ pmic_, client_, gauge_ };
    power_manager::Activity activity_{ shutdown_, timeouts };
};

TEST_F( ActivityTest, CountsIdleTime )
{
    idle_for( 60s );
    EXPECT_EQ( activity_.idle(), 60s );
}

TEST_F( ActivityTest, WarnsOneCheckBeforeTheTimeout )
{
    idle_for( 280s );
    EXPECT_TRUE( published_power_states().empty() );

    idle_for( 10s );
    EXPECT_EQ( published_power_states(), std::vector{ PowerStatus::auto_off_warning } );
}

TEST_F( ActivityTest, PowersOffAtTheTimeout )
{
    idle_for( 290s );
    static_cast<void>( published_power_states() );

    activity_.check();
    EXPECT_EQ( published_power_states(), std::vector{ PowerStatus::powering_off } );
    EXPECT_TRUE( shutdown_.active() );
}

TEST_F( ActivityTest, WaitsLongerWithAClient )
{
    activity_.on_client_connection( true );
    idle_for( 580s ); // past the 300 s without a client
    EXPECT_TRUE( published_power_states().empty() );

    idle_for( 20s );
    EXPECT_EQ( published_power_states(), ( std::vector{ PowerStatus::auto_off_warning, PowerStatus::powering_off } ) );
}

TEST_F( ActivityTest, ActivityCancelsTheWarning )
{
    using Act = void ( * )( power_manager::Activity & );
    const std::array<std::pair<const char *, Act>, 8> kinds{ {
        { "command", []( power_manager::Activity &activity ) { activity.on_command( Opcode::tare ); } },
        { "configuration", []( power_manager::Activity &activity ) { activity.on_configuration(); } },
        { "connection", []( power_manager::Activity &activity ) { activity.on_client_connection( true ); } },
        { "measurement", []( power_manager::Activity &activity ) { activity.on_measurement(); } },
        { "pull", []( power_manager::Activity &activity ) { activity.on_pull(); } },
        { "button", []( power_manager::Activity &activity ) { activity.on_button(); } },
        { "update", []( power_manager::Activity &activity ) { activity.on_update(); } },
        { "usb", []( power_manager::Activity &activity ) { activity.on_external_power( true ); } },
    } };

    for( auto const &[name, act] : kinds ) {
        SCOPED_TRACE( name );
        power_manager::Activity activity{ shutdown_, timeouts };
        idle( activity, 290s );
        ASSERT_EQ( published_power_states(), std::vector{ PowerStatus::auto_off_warning } );

        act( activity );
        EXPECT_EQ( published_power_states(), std::vector{ PowerStatus::on } );
        EXPECT_EQ( activity.idle(), 0s );
    }
}

TEST_F( ActivityTest, ActivityWithoutAWarningPublishesNothing )
{
    idle_for( 200s );
    activity_.on_button();
    EXPECT_TRUE( published_power_states().empty() );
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
    idle_for( 290s );
    activity_.on_command( Opcode::sample_battery );
    activity_.on_command( Opcode::get_battery_status );
    activity_.on_command( Opcode::get_sample_rate );
    EXPECT_EQ( activity_.idle(), 290s );
    EXPECT_EQ( published_power_states(), std::vector{ PowerStatus::auto_off_warning } ); // not cancelled
}

TEST_F( ActivityTest, CalibrationCommandsKeepItAwake )
{
    idle_for( 200s );
    activity_.on_command( Opcode::add_calibration_point );
    EXPECT_EQ( activity_.idle(), 0s );
}

TEST_F( ActivityTest, ButtonGesturesKeepItAwake )
{
    idle_for( 200s );
    activity_.on_button();
    EXPECT_EQ( activity_.idle(), 0s );
}

TEST_F( ActivityTest, AnUpdateKeepsItAwake )
{
    idle_for( 200s );
    activity_.on_update();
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
    activity_.on_client_connection( true );
    activity_.on_measurement();
    for( int minute = 0; minute < 60; ++minute ) {
        idle_for( 60s );
        activity_.on_pull();
    }

    EXPECT_EQ( activity_.idle(), 0s ); // an hour of pulls
    EXPECT_FALSE( shutdown_.active() );
}

TEST_F( ActivityTest, AMeasurementNobodyPullsOnIdlesLikeAConnection )
{
    activity_.on_client_connection( true );
    activity_.on_measurement();
    idle_for( 600s );
    EXPECT_TRUE( shutdown_.active() );
}

TEST_F( ActivityTest, RequestedPowerOffPowersOff )
{
    activity_.on_power_off();
    EXPECT_EQ( published_power_states(), std::vector{ PowerStatus::powering_off } );
    EXPECT_TRUE( shutdown_.active() );
}

TEST_F( ActivityTest, DoesNotCountWhilePoweringOff )
{
    idle_for( 200s );
    activity_.on_power_off();
    static_cast<void>( published_power_states() );

    idle_for( 600s );
    EXPECT_EQ( activity_.idle(), 0s );
    EXPECT_TRUE( published_power_states().empty() );
}

TEST_F( ActivityTest, CountsFromZeroAfterAFailedPowerOff )
{
    idle_for( 300s );
    EXPECT_CALL( pmic_, read_battery() ).WillOnce( Return( hal::BatteryStatus{} ) );
    EXPECT_CALL( client_, disconnect() ).WillOnce( Return( std::unexpected( std::errc::not_connected ) ) );
    EXPECT_CALL( pmic_, ship_mode() ).WillOnce( Return( std::unexpected( std::errc::io_error ) ) );
    ASSERT_FALSE( shutdown_.check() );
    static_cast<void>( published_power_states() );

    idle_for( 280s );
    EXPECT_TRUE( published_power_states().empty() );
    idle_for( 10s );
    EXPECT_EQ( published_power_states(), std::vector{ PowerStatus::auto_off_warning } );
}

TEST_F( ActivityTest, DoesNotPowerOffOnUsb )
{
    activity_.on_external_power( true );
    idle_for( 3600s );

    activity_.on_client_connection( true );
    idle_for( 3600s );
    EXPECT_TRUE( published_power_states().empty() );
    EXPECT_FALSE( shutdown_.active() );
}

TEST_F( ActivityTest, RequestedPowerOffOnUsbDoesNothing )
{
    activity_.on_external_power( true );
    activity_.on_power_off();
    EXPECT_TRUE( published_power_states().empty() );
    EXPECT_FALSE( shutdown_.active() );
}

TEST_F( ActivityTest, UnpluggingRestartsTheCount )
{
    activity_.on_external_power( true );
    idle_for( 600s );
    activity_.on_external_power( false );
    EXPECT_EQ( activity_.idle(), 0s );

    idle_for( 290s );
    EXPECT_FALSE( shutdown_.active() );
    activity_.check();
    EXPECT_TRUE( shutdown_.active() );
}

TEST_F( ActivityTest, ReadingsWithoutUsbDoNotKeepItAwake )
{
    for( auto elapsed = 0s; elapsed < 300s; elapsed += activity_check_interval ) {
        activity_.on_external_power( false );
        activity_.check();
    }

    EXPECT_TRUE( shutdown_.active() );
}

} // namespace
