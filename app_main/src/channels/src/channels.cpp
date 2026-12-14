/**
 * @file channels.cpp
 * @brief Definitions of app_main's zbus channels.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "channels.hpp"

#include <zephyr/zbus/zbus.h>

// Commands are events, never read back, so the initial value is only a placeholder.
ZBUS_CHAN_DEFINE( progressor_command_chan, progressor::Command, nullptr, nullptr, ZBUS_OBSERVERS_EMPTY,
                  ZBUS_MSG_INIT( progressor::Opcode::stop_measurement ) );
ZBUS_CHAN_DEFINE( ble_chan, channels::BleState, nullptr, nullptr, ZBUS_OBSERVERS_EMPTY, ZBUS_MSG_INIT( false ) );
ZBUS_CHAN_DEFINE( measurement_state_chan, channels::MeasurementState, nullptr, nullptr, ZBUS_OBSERVERS_EMPTY, ZBUS_MSG_INIT( false ) );
ZBUS_CHAN_DEFINE( battery_chan, channels::Battery, nullptr, nullptr, ZBUS_OBSERVERS_EMPTY, ZBUS_MSG_INIT( {}, 0 ) );
// Commands are events, never read back, so the initial value is only a placeholder.
ZBUS_CHAN_DEFINE( config_command_chan, channels::ConfigCommand, nullptr, nullptr, ZBUS_OBSERVERS_EMPTY,
                  ZBUS_MSG_INIT( channels::ConfigCommand::Type::reset_calibration, 0.0F, 0 ) );
ZBUS_CHAN_DEFINE( calibration_state_chan, channels::CalibrationState, nullptr, nullptr, ZBUS_OBSERVERS_EMPTY,
                  ZBUS_MSG_INIT( channels::CalibrationStatus::ok, 0, 0.0F ) );
// An event, never read back, so the initial value is only a placeholder.
ZBUS_CHAN_DEFINE( pull_chan, channels::Pull, nullptr, nullptr, ZBUS_OBSERVERS_EMPTY, ZBUS_MSG_INIT( 0.0F ) );
// An event, never read back, so the initial value is only a placeholder.
ZBUS_CHAN_DEFINE( button_chan, channels::Button, nullptr, nullptr, ZBUS_OBSERVERS_EMPTY, ZBUS_MSG_INIT( gesture::Gesture::single ) );
ZBUS_CHAN_DEFINE( device_mode_chan, channels::DeviceMode, nullptr, nullptr, ZBUS_OBSERVERS_EMPTY, ZBUS_MSG_INIT( device_model::Mode::booting ) );
// An event, never read back, so the initial value is only a placeholder.
ZBUS_CHAN_DEFINE( device_action_chan, channels::DeviceAction, nullptr, nullptr, ZBUS_OBSERVERS_EMPTY, ZBUS_MSG_INIT( device_model::Action::tare ) );
ZBUS_CHAN_DEFINE( force_chan, channels::Force, nullptr, nullptr, ZBUS_OBSERVERS_EMPTY, ZBUS_MSG_INIT( 0.0F, 0.0F ) );
// An event, never read back, so the initial value is only a placeholder.
ZBUS_CHAN_DEFINE( tare_state_chan, channels::TareState, nullptr, nullptr, ZBUS_OBSERVERS_EMPTY, ZBUS_MSG_INIT( channels::TareStatus::failed ) );
ZBUS_CHAN_DEFINE( power_state_chan, channels::PowerState, nullptr, nullptr, ZBUS_OBSERVERS_EMPTY, ZBUS_MSG_INIT( channels::PowerStatus::on ) );
// An event, never read back, so the initial value is only a placeholder.
ZBUS_CHAN_DEFINE( update_chan, firmware_update::State, nullptr, nullptr, ZBUS_OBSERVERS_EMPTY, ZBUS_MSG_INIT( firmware_update::Status::failed, 0 ) );
