/**
 * @file test_shutdown.cpp
 * @brief Unit tests of power_manager::Shutdown against a mocked PMIC, client and fuel gauge.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "channels.hpp"
#include "mock_client.hpp"
#include "mock_pmic.hpp"
#include "power_states.hpp"
#include "shutdown.hpp"

#include <chrono>
#include <expected>
#include <fw/settings.hpp>
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <hal/mocks/mock_fuel_gauge.hpp>
#include <optional>
#include <system_error>
#include <vector>

namespace
{

using namespace std::chrono_literals;
using channels::PowerStatus;
using power_manager::disconnect_timeout;
using power_manager::ship_mode_timeout;
using testing::_;
using testing::AnyNumber;
using testing::NiceMock;
using testing::Return;
using testing::StrictMock;

class ShutdownTest : public testing::Test
{
protected:
    ShutdownTest()
    {
        ON_CALL( pmic_, read_battery() ).WillByDefault( Return( hal::BatteryStatus{} ) );
        EXPECT_CALL( pmic_, read_battery() ).Times( AnyNumber() );
    }

    void SetUp() override
    {
        ASSERT_TRUE( fw::settings::init() );
        static_cast<void>( published_power_states() ); // from earlier tests
    }

    void plug_in_usb()
    {
        ON_CALL( pmic_, read_battery() ).WillByDefault( Return( hal::BatteryStatus{ .external_power = true } ) );
    }

    /** @brief Start powering off and run out the grace, with a client that takes the disconnect. */
    void start_disconnecting()
    {
        shutdown_.start( PowerStatus::powering_off );
        EXPECT_CALL( client_, disconnect() ).WillOnce( Return( fw::Result<>{} ) );
        ASSERT_TRUE( shutdown_.check() );
    }

    StrictMock<pmic_svc::MockPmic> pmic_;
    StrictMock<ble_svc::MockClient> client_;
    NiceMock<hal::mocks::MockFuelGauge> fuel_;
    power_manager::Gauge gauge_{ fuel_ };
    power_manager::Shutdown shutdown_{ pmic_, client_, gauge_ };
};

TEST_F( ShutdownTest, IdleUntilStarted )
{
    EXPECT_FALSE( shutdown_.active() );
    EXPECT_EQ( shutdown_.next_check(), std::nullopt );
    EXPECT_TRUE( shutdown_.check() ); // nothing: StrictMock
}

TEST_F( ShutdownTest, PublishesWhyAndWaitsTheGrace )
{
    shutdown_.start( PowerStatus::powering_off );

    EXPECT_TRUE( shutdown_.active() );
    EXPECT_EQ( published_power_states(), std::vector{ PowerStatus::powering_off } );
    EXPECT_EQ( shutdown_.next_check(), channels::power_off_grace );
}

TEST_F( ShutdownTest, ALowBatteryWaitsItsOwnGrace )
{
    shutdown_.start( PowerStatus::battery_low );

    EXPECT_EQ( published_power_states(), std::vector{ PowerStatus::battery_low } );
    EXPECT_EQ( shutdown_.next_check(), channels::battery_low_grace );
}

TEST_F( ShutdownTest, IgnoresAStartWhileOneRuns )
{
    shutdown_.start( PowerStatus::powering_off );
    static_cast<void>( published_power_states() );

    shutdown_.start( PowerStatus::battery_low );
    EXPECT_TRUE( published_power_states().empty() );
    EXPECT_EQ( shutdown_.next_check(), channels::power_off_grace );
}

TEST_F( ShutdownTest, EntersShipModeAfterTheGraceWithoutAClient )
{
    shutdown_.start( PowerStatus::powering_off );
    EXPECT_CALL( client_, disconnect() ).WillOnce( Return( std::unexpected( std::errc::not_connected ) ) );
    EXPECT_CALL( pmic_, ship_mode() ).WillOnce( Return( fw::Result<>{} ) );

    EXPECT_TRUE( shutdown_.check() );
}

TEST_F( ShutdownTest, SavesTheGaugeBeforeShipMode )
{
    ON_CALL( fuel_, state_size() ).WillByDefault( Return( 4 ) );
    ASSERT_TRUE( gauge_.update( {}, 0s ) ); // started, so there is a state to save
    shutdown_.start( PowerStatus::powering_off );
    EXPECT_CALL( client_, disconnect() ).WillOnce( Return( std::unexpected( std::errc::not_connected ) ) );

    testing::InSequence const in_order;
    EXPECT_CALL( fuel_, save_state( _ ) ).WillOnce( Return( fw::Result<>{} ) );
    EXPECT_CALL( pmic_, ship_mode() ).WillOnce( Return( fw::Result<>{} ) );
    EXPECT_TRUE( shutdown_.check() );
}

TEST_F( ShutdownTest, DisconnectsTheClientAfterTheGrace )
{
    start_disconnecting(); // no ship mode yet: StrictMock
    EXPECT_EQ( shutdown_.next_check(), disconnect_timeout );
}

TEST_F( ShutdownTest, EntersShipModeOnTheDisconnection )
{
    start_disconnecting();

    shutdown_.on_client_connection( false );
    EXPECT_EQ( shutdown_.next_check(), 0ms );

    EXPECT_CALL( pmic_, ship_mode() ).WillOnce( Return( fw::Result<>{} ) );
    EXPECT_TRUE( shutdown_.check() );
}

TEST_F( ShutdownTest, EntersShipModeIfTheDisconnectionNeverComes )
{
    start_disconnecting();

    EXPECT_CALL( pmic_, ship_mode() ).WillOnce( Return( fw::Result<>{} ) );
    EXPECT_TRUE( shutdown_.check() );
}

TEST_F( ShutdownTest, EntersShipModeAtOnceIfTheDisconnectFails )
{
    shutdown_.start( PowerStatus::powering_off );
    EXPECT_CALL( client_, disconnect() ).WillOnce( Return( std::unexpected( std::errc::io_error ) ) );
    EXPECT_CALL( pmic_, ship_mode() ).WillOnce( Return( fw::Result<>{} ) );

    EXPECT_TRUE( shutdown_.check() );
}

TEST_F( ShutdownTest, ConnectionsDuringTheGraceChangeNothing )
{
    shutdown_.start( PowerStatus::powering_off );

    shutdown_.on_client_connection( true );
    shutdown_.on_client_connection( false );
    EXPECT_EQ( shutdown_.next_check(), channels::power_off_grace );
}

TEST_F( ShutdownTest, AFailedShipModeIsPublished )
{
    shutdown_.start( PowerStatus::powering_off );
    EXPECT_CALL( client_, disconnect() ).WillOnce( Return( std::unexpected( std::errc::not_connected ) ) );
    EXPECT_CALL( pmic_, ship_mode() ).WillOnce( Return( std::unexpected( std::errc::io_error ) ) );
    static_cast<void>( published_power_states() );

    EXPECT_EQ( shutdown_.check(), std::unexpected( std::errc::io_error ) );
    EXPECT_EQ( published_power_states(), std::vector{ PowerStatus::power_off_failed } );
    EXPECT_FALSE( shutdown_.active() );
}

TEST_F( ShutdownTest, StillRunningAfterShipModeIsAFailure )
{
    shutdown_.start( PowerStatus::powering_off );
    EXPECT_CALL( client_, disconnect() ).WillOnce( Return( std::unexpected( std::errc::not_connected ) ) );
    EXPECT_CALL( pmic_, ship_mode() ).WillOnce( Return( fw::Result<>{} ) );
    ASSERT_TRUE( shutdown_.check() );
    EXPECT_EQ( shutdown_.next_check(), ship_mode_timeout );
    static_cast<void>( published_power_states() );

    EXPECT_EQ( shutdown_.check(), std::unexpected( std::errc::timed_out ) );
    EXPECT_EQ( published_power_states(), std::vector{ PowerStatus::power_off_failed } );
    EXPECT_FALSE( shutdown_.active() );
    EXPECT_EQ( shutdown_.next_check(), std::nullopt );
}

TEST_F( ShutdownTest, StaysOnUsbAfterTheGrace )
{
    shutdown_.start( PowerStatus::battery_low );
    plug_in_usb();
    static_cast<void>( published_power_states() );

    EXPECT_TRUE( shutdown_.check() ); // no disconnect, no ship mode: StrictMock
    EXPECT_EQ( published_power_states(), std::vector{ PowerStatus::on } );
    EXPECT_FALSE( shutdown_.active() );
}

TEST_F( ShutdownTest, StaysOnIfUsbComesWhileDisconnecting )
{
    start_disconnecting();
    plug_in_usb();
    static_cast<void>( published_power_states() );

    EXPECT_TRUE( shutdown_.check() );
    EXPECT_EQ( published_power_states(), std::vector{ PowerStatus::on } );
    EXPECT_FALSE( shutdown_.active() );
}

TEST_F( ShutdownTest, StopsAtOnceWhenUsbComesDuringTheGrace )
{
    shutdown_.start( PowerStatus::battery_low );
    static_cast<void>( published_power_states() );

    shutdown_.on_external_power( false );
    EXPECT_TRUE( shutdown_.active() );

    shutdown_.on_external_power( true );
    EXPECT_EQ( published_power_states(), std::vector{ PowerStatus::on } );
    EXPECT_FALSE( shutdown_.active() );
}

TEST_F( ShutdownTest, StopsAtOnceWhenUsbComesWhileDisconnecting )
{
    start_disconnecting();
    static_cast<void>( published_power_states() );

    shutdown_.on_external_power( true );
    EXPECT_EQ( published_power_states(), std::vector{ PowerStatus::on } );
    EXPECT_FALSE( shutdown_.active() );
}

TEST_F( ShutdownTest, UsbAfterShipModeLeavesItToTheCheck )
{
    shutdown_.start( PowerStatus::powering_off );
    EXPECT_CALL( client_, disconnect() ).WillOnce( Return( std::unexpected( std::errc::not_connected ) ) );
    EXPECT_CALL( pmic_, ship_mode() ).WillOnce( Return( fw::Result<>{} ) );
    ASSERT_TRUE( shutdown_.check() );
    static_cast<void>( published_power_states() );

    shutdown_.on_external_power( true );
    EXPECT_TRUE( published_power_states().empty() );
    EXPECT_EQ( shutdown_.next_check(), ship_mode_timeout );
}

TEST_F( ShutdownTest, PowersOffIfUsbCannotBeRead )
{
    shutdown_.start( PowerStatus::powering_off );
    EXPECT_CALL( pmic_, read_battery() ).WillOnce( Return( std::unexpected( std::errc::io_error ) ) );
    EXPECT_CALL( client_, disconnect() ).WillOnce( Return( std::unexpected( std::errc::not_connected ) ) );
    EXPECT_CALL( pmic_, ship_mode() ).WillOnce( Return( fw::Result<>{} ) );

    EXPECT_TRUE( shutdown_.check() );
}

TEST_F( ShutdownTest, StartsAgainAfterAFailure )
{
    shutdown_.start( PowerStatus::powering_off );
    EXPECT_CALL( client_, disconnect() ).WillOnce( Return( std::unexpected( std::errc::not_connected ) ) );
    EXPECT_CALL( pmic_, ship_mode() ).WillOnce( Return( std::unexpected( std::errc::io_error ) ) );
    ASSERT_FALSE( shutdown_.check() );
    static_cast<void>( published_power_states() );

    shutdown_.start( PowerStatus::battery_low );
    EXPECT_EQ( published_power_states(), std::vector{ PowerStatus::battery_low } );
    EXPECT_EQ( shutdown_.next_check(), channels::battery_low_grace );
}

} // namespace
