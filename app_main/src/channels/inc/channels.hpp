/**
 * @file channels.hpp
 * @brief app_main's zbus channels: the message types components exchange and
 *        a typed handle for each channel.
 *
 * Channels know nothing about their observers; each observer attaches itself
 * with ZBUS_CHAN_ADD_OBS next to its own code.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "device_model.hpp"
#include "firmware_update.hpp"
#include "gesture.hpp"
#include "progressor.hpp"

#include <zephyr/zbus/zbus.h>

#include <chrono>
#include <cstdint>
#include <fw/channel_ref.hpp>
#include <hal/battery_charger.hpp>

namespace channels
{

/** @brief The Bluetooth service's state, published by ble_svc. */
struct BleState {
    bool connected; // a client (e.g. the Tindeq app) is connected
};

/** @brief Whether a measurement is running (the load cell is sampling for the client). */
struct MeasurementState {
    bool measuring;
};

/** @brief Someone pulling on the load cell during a measurement, as a load of @p kg (either sign). */
struct Pull {
    float kg;
};

/** @brief A configuration request from the client (the JustKeepPulling service), already validated. */
struct ConfigCommand {
    enum class Type : std::uint8_t {
        add_calibration_point,
        reset_calibration,
        set_sample_rate,
    };

    Type type;
    float calibration_kg;             // add_calibration_point
    std::uint16_t samples_per_second; // set_sample_rate: one of hal::all_sample_rates
};

/** @brief How the last calibration request went. The values are on the wire (JustKeepPulling service). */
enum class CalibrationStatus : std::uint8_t {
    ok = 0,
    measuring = 1,    // a point is being measured (1.25 s)
    full = 2,         // 20 points already; reset to start over
    fit_rejected = 3, // the points gave an implausible factor: cleared, the factor kept
    failed = 4,       // the load cell or saving the factor failed
};

/** @brief The calibration as the measurement manager last left it. */
struct CalibrationState {
    CalibrationStatus status;
    std::uint8_t points;     // in RAM, since boot or the last reset
    float factor_g_per_code; // grams per ADC code
};

/** @brief How a tare is going: from the button, the app, boot or unplugging. */
enum class TareStatus : std::uint8_t {
    running,
    tared,
    failed, // no steady reading in time, a calibration point, or the load cell failed
};

struct TareState {
    TareStatus status;
};

/** @brief A button gesture, published by button_svc. */
struct Button {
    gesture::Gesture gesture;
};

struct Battery {
    hal::BatteryStatus status;
    std::uint8_t percent; // state of charge, from the fuel gauge
};

/** @brief What the display shows: the mean force over the last 100 ms or so, and the peak of the pulls. */
struct Force {
    float kg;
    float peak_kg;
};

/** @brief What the power manager is about to do, for the device and the display. */
enum class PowerStatus : std::uint8_t {
    on,               // at boot, when activity cancels the warning, and when USB stops a power-off
    auto_off_warning, // auto-off in auto_off_warning_time, unless there's activity
    powering_off,     // by the button or auto-off: ship mode in power_off_grace or more
    battery_low,      // ship mode in battery_low_grace or more
    power_off_failed, // ship mode failed: still on
};

struct PowerState {
    PowerStatus status;
};

inline constexpr std::chrono::seconds auto_off_warning_time{ 10 };
/** @brief Time for the display's last screens before ship mode. */
inline constexpr std::chrono::milliseconds power_off_grace{ 600 };
inline constexpr std::chrono::milliseconds battery_low_grace{ 3'100 };

/** @brief The device's mode, published by the device manager when it changes. */
struct DeviceMode {
    device_model::Mode mode;
};

/** @brief Something the device does, published by the device manager as it happens. */
struct DeviceAction {
    device_model::Action action;
};

} // namespace channels

ZBUS_CHAN_DECLARE( progressor_command_chan, ble_chan, measurement_state_chan, battery_chan, config_command_chan, calibration_state_chan, pull_chan,
                   button_chan, device_mode_chan, device_action_chan, force_chan, tare_state_chan, power_state_chan, update_chan );

namespace channels
{

/**
 * @brief How long a thread waits for a channel another thread is publishing on
 *        or reading: zbus holds it for microseconds, but the holder may be
 *        preempted. ISRs and listeners use K_NO_WAIT instead.
 */
inline constexpr k_timeout_t lock_timeout = K_MSEC( 10 );

/** @brief Commands the client wrote to the Progressor control point, decoded. */
inline constexpr fw::ChannelRef<progressor::Command> progressor_command{ progressor_command_chan };
inline constexpr fw::ChannelRef<BleState> ble{ ble_chan };
/** @brief Published by the measurement manager when a measurement starts or stops. */
inline constexpr fw::ChannelRef<MeasurementState> measurement_state{ measurement_state_chan };
/** @brief The latest battery reading and state of charge, published by the power manager at boot and then periodically. */
inline constexpr fw::ChannelRef<Battery> battery{ battery_chan };
/** @brief Configuration requests for the measurement manager, which owns the load cell. */
inline constexpr fw::ChannelRef<ConfigCommand> config_command{ config_command_chan };
/** @brief Published by the measurement manager at start and after each calibration request. */
inline constexpr fw::ChannelRef<CalibrationState> calibration_state{ calibration_state_chan };
/** @brief Published by the measurement manager as a tare starts and ends. */
inline constexpr fw::ChannelRef<TareState> tare_state{ tare_state_chan };
/** @brief Published by the measurement manager while the load shows a pull, at most every few seconds: activity for the power manager. */
inline constexpr fw::ChannelRef<Pull> pull{ pull_chan };
/** @brief Each button gesture as it happens. */
inline constexpr fw::ChannelRef<Button> button{ button_chan };
inline constexpr fw::ChannelRef<DeviceMode> device_mode{ device_mode_chan };
/** @brief Published by the measurement manager while sampling, about every 100 ms, and at 0 after a tare. */
inline constexpr fw::ChannelRef<Force> force{ force_chan };
/** @brief tare for the measurement manager, toggle_unit and the hold for the display, power_off for the power manager. */
inline constexpr fw::ChannelRef<DeviceAction> device_action{ device_action_chan };
/** @brief Published by the power manager as its state changes. */
inline constexpr fw::ChannelRef<PowerState> power_state{ power_state_chan };
/** @brief Published by update_svc as a firmware upload goes: at most once per percent. */
inline constexpr fw::ChannelRef<firmware_update::State> update{ update_chan };

} // namespace channels
