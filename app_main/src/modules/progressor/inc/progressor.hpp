/**
 * @file progressor.hpp
 * @brief The Tindeq Progressor Bluetooth protocol: decoding commands and encoding responses.
 *
 * Pure functions, no Zephyr. Clients write commands to the control point
 * characteristic and receive responses as data point notifications. A
 * response is a 1-byte code, a 1-byte length and the value, the length 0 when
 * it has no value (e.g. the low-power warning, 04 00). A command is its
 * opcode, then its value: directly, as Crimpdeq and its app send it, or after
 * a length byte, as Tindeq documents it. Multi-byte values are little-endian.
 *
 * Covers Tindeq's public API (tare, start/stop measurement, shutdown, battery
 * voltage), the two commands the Tindeq app uses to identify a device (app
 * version, Progressor ID), and the Crimpdeq commands its app uses for a linear
 * calibration, the sample rate and the battery state. Anything else decodes as
 * not_supported, such as the undocumented peak-RFD commands and Crimpdeq's
 * calibration models (0x79-0x7B).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <fw/error.hpp>
#include <span>
#include <string_view>

namespace progressor
{

enum class Opcode : std::uint8_t {
    tare = 0x64,
    start_measurement = 0x65,
    stop_measurement = 0x66,
    add_calibration_point = 0x69, // Crimpdeq: f32 kg
    get_app_version = 0x6B,
    shutdown = 0x6E,
    sample_battery = 0x6F,
    get_progressor_id = 0x70,
    get_calibration = 0x72,          // Crimpdeq
    default_calibration = 0x74,      // Crimpdeq
    set_sample_rate = 0x75,          // Crimpdeq: u16 samples per second
    get_sample_rate = 0x76,          // Crimpdeq
    get_battery_status = 0x77,       // Crimpdeq
    remove_calibration_point = 0x78, // Crimpdeq: u8 index
};

enum class ResponseCode : std::uint8_t {
    command_response = 0x00, // battery voltage, app version, Progressor ID
    weight_measurement = 0x01,
    low_power_warning = 0x04,
    calibration_factor = 0x05,        // Crimpdeq: sent before the calibration points
    calibration_point = 0x06,         // Crimpdeq
    sample_rate = 0x07,               // Crimpdeq
    battery_status = 0x08,            // Crimpdeq
    calibration_point_removed = 0x09, // Crimpdeq
};

/** @brief A decoded command: its opcode and the value it carries, if any (zero otherwise). */
struct Command {
    Opcode opcode;
    float kg;                         // add_calibration_point
    std::uint16_t samples_per_second; // set_sample_rate
    std::uint8_t index;               // remove_calibration_point
};

/** @brief One weight sample: kilograms, and microseconds since the measurement started. */
struct Sample {
    float kg;
    std::uint32_t timestamp_us;
};

/** @brief The device's 6-byte Progressor ID, most significant byte first (as displayed). */
using ProgressorId = std::array<std::uint8_t, 6>;

inline constexpr std::size_t header_size = 2;
inline constexpr std::size_t sample_size = 8;
/** @brief Samples in one notification: as many as the largest ATT MTU (247) carries. */
inline constexpr std::size_t max_samples_per_packet = 30;
inline constexpr std::size_t max_packet_size = header_size + ( max_samples_per_packet * sample_size );

/** @brief A response, ready to send as a data point notification. */
struct Packet {
    std::array<std::uint8_t, max_packet_size> data{};
    std::size_t size{ 0 };

    [[nodiscard]] std::span<const std::uint8_t> bytes() const noexcept
    {
        return { data.data(), size };
    }
};

/**
 * @brief Samples that fit in one notification for a negotiated ATT MTU, between 1 and
 *        max_samples_per_packet. A notification costs 3 bytes of ATT header plus our 2-byte header.
 */
[[nodiscard]] constexpr std::size_t samples_per_packet( std::uint16_t att_mtu ) noexcept
{
    constexpr std::size_t overhead = 3 + header_size;
    std::size_t const fit = att_mtu > overhead ? ( att_mtu - overhead ) / sample_size : 0;
    if( fit == 0 ) {
        return 1;
    }

    return fit < max_samples_per_packet ? fit : max_samples_per_packet;
}

/**
 * @brief Decode a control point write.
 *
 * A command without a value ignores a length byte and any trailing bytes, as
 * Crimpdeq does. The value of one with a value is not checked (e.g. a
 * negative weight); its owner does that.
 *
 * Fails with not_supported for an unknown opcode and invalid_argument for an
 * empty write or a value of the wrong size.
 */
[[nodiscard]] fw::Result<Command> decode_command( std::span<const std::uint8_t> bytes ) noexcept;

[[nodiscard]] Packet encode_battery_voltage( std::uint32_t millivolts ) noexcept;

/** @brief The version as ASCII, truncated to the largest payload. */
[[nodiscard]] Packet encode_app_version( std::string_view version ) noexcept;

/** @brief The ID on the wire is least significant byte first. */
[[nodiscard]] Packet encode_progressor_id( const ProgressorId &id ) noexcept;

/** @brief Fails with invalid_argument for no samples or more than max_samples_per_packet. */
[[nodiscard]] fw::Result<Packet> encode_weight_measurements( std::span<const Sample> samples ) noexcept;

[[nodiscard]] Packet encode_low_power_warning() noexcept;

/** @brief The linear calibration factor, grams per ADC code. */
[[nodiscard]] Packet encode_calibration_factor( float grams_per_code ) noexcept;

/** @brief A calibration point: its averaged ADC code before the tare, and its load. */
[[nodiscard]] Packet encode_calibration_point( float raw, float kg ) noexcept;

[[nodiscard]] Packet encode_sample_rate( std::uint16_t samples_per_second ) noexcept;

/** @brief The state of charge in percent, and whether the battery is charging. */
[[nodiscard]] Packet encode_battery_status( std::uint8_t percent, bool charging ) noexcept;

/** @brief Whether a remove_calibration_point command removed the point. */
[[nodiscard]] Packet encode_calibration_point_removed( bool removed ) noexcept;

} // namespace progressor
