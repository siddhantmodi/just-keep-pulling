/**
 * @file measurement.hpp
 * @brief measurement_manager::Measurement: the measurement manager's logic, with no thread of its own.
 *
 * The manager thread (measurement_manager.cpp) takes Events off its queue and
 * calls handle(); between events, it calls sample() as mode() says: at full
 * rate at once, idle every idle_interval. Tests call both directly.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "ble_svc.hpp"
#include "channels.hpp"
#include "load_cell_svc.hpp"
#include "progressor.hpp"
#include "pull_tracker.hpp"
#include "sample_stats.hpp"
#include "sampling.hpp"
#include "tare.hpp"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <fw/error.hpp>
#include <hal/load_cell_adc.hpp>
#include <optional>
#include <string_view>
#include <type_traits>

namespace measurement_manager
{

/** @brief The version reported to the client (Kconfig; Crimpdeq's by default). */
inline constexpr std::string_view app_version = CONFIG_APP_MEASUREMENT_MANAGER_APP_VERSION;

/** @brief Longest time a batch collects samples, so low rates still update the client often (Crimpdeq's). */
inline constexpr std::chrono::milliseconds max_batch_duration{ 50 };

/** @brief The UI spec's pull: from above 2 kg until below 1 kg for 300 ms; the peak resets 5 s after it. */
inline constexpr pull_tracker::Config pull_config{
    .start_kg = 2.0F, .end_kg = 1.0F, .end_hold = std::chrono::milliseconds{ 300 }, .peak_hold = std::chrono::seconds{ 5 } };
/** @brief The most a reading varies and still holds steady for a tare: tune on hardware, above the load cell's noise. */
inline constexpr float tare_steady_kg = 0.020F;
/** @brief The UI spec's tare: a reading steady for 200 ms, within 2 s. */
inline constexpr tare::Config tare_config{
    .steady_kg = tare_steady_kg, .steady_for = std::chrono::milliseconds{ 200 }, .timeout = std::chrono::seconds{ 2 } };
/** @brief The display's reading is the mean over this long, so its last digit doesn't flicker (UI spec). */
inline constexpr std::chrono::milliseconds display_interval{ 100 };
/** @brief With nothing going on, the live screen gets a reading this often (UI spec: 4-5 a second). */
inline constexpr std::chrono::milliseconds idle_interval{ 200 };
/** @brief The UI spec's: full rate on a move of more than 0.3 kg, back to idle after 10 s without one. */
inline constexpr sampling::Config sampling_config{ .change_kg = 0.3F, .quiet_for = std::chrono::seconds{ 10 } };
/** @brief A pull is reported at most this often: the power manager only checks for activity every 10 s. */
inline constexpr std::chrono::seconds pull_report_interval{ 10 };
/** @brief Consecutive failed reads after which the measurement stops, rather than retrying forever. */
inline constexpr unsigned max_read_failures = 5;
/**
 * @brief How long a reply to a command waits for room in the notification
 *        queue, which a calibration (a factor and up to 20 points) fills on a
 *        slow link; streamed samples are dropped instead.
 */
inline constexpr std::chrono::milliseconds reply_timeout{ 1000 };
inline constexpr std::chrono::milliseconds reply_retry_interval{ 5 };

/**
 * @brief One thing for the manager to handle: a tag and its payload. A plain
 *        tagged union rather than std::variant, whose std::visit costs code size.
 */
struct Event {
    enum class Type : std::uint8_t {
        command,
        ble,
        config_command,
        tare_request, // from the device: the button, boot or unplugging
        device_mode,
    };

    Type type;
    union {
        progressor::Command command;
        channels::BleState ble;
        channels::ConfigCommand config_command;
        channels::DeviceMode device_mode;
    };

    [[nodiscard]] static Event from( const progressor::Command &command ) noexcept
    {
        Event event{};
        event.type = Type::command;
        event.command = command;
        return event;
    }

    [[nodiscard]] static Event from( const channels::BleState &state ) noexcept
    {
        Event event{};
        event.type = Type::ble;
        event.ble = state;
        return event;
    }

    [[nodiscard]] static Event from( const channels::ConfigCommand &command ) noexcept
    {
        Event event{};
        event.type = Type::config_command;
        event.config_command = command;
        return event;
    }

    [[nodiscard]] static Event from( const channels::DeviceMode &mode ) noexcept
    {
        Event event{};
        event.type = Type::device_mode;
        event.device_mode = mode;
        return event;
    }

    [[nodiscard]] static Event tare_request() noexcept
    {
        Event event{};
        event.type = Type::tare_request;
        return event;
    }
};

static_assert( std::is_trivially_copyable_v<Event>, "events are copied through a k_msgq" );

class Measurement
{
public:
    constexpr Measurement( load_cell_svc::ILoadCell &load_cell, ble_svc::IClient &client, const progressor::ProgressorId &id ) noexcept
        : load_cell_{ load_cell }
        , client_{ client }
        , id_{ id }
    {
    }

    /** @brief Publish the calibration state. The device asks for the boot tare once the load cell settles. */
    void start();

    [[nodiscard]] fw::Result<> handle( const Event &event );

    [[nodiscard]] bool measuring() const noexcept
    {
        return measuring_;
    }

    /** @brief How the load cell samples: not at all, one idle reading per sample(), or continuously. */
    [[nodiscard]] sampling::Mode mode() const noexcept
    {
        return mode_;
    }

    /**
     * @brief Take the next sample (idle: start, read once and stop; full rate:
     *        wait for the next), track it for the display and any tare, and
     *        while measuring add it to the batch, sending the batch once full.
     *        Fails with operation_not_permitted when off, and with the load
     *        cell's error when a read fails.
     *
     * Timestamps count microseconds from one sample period before the
     * measurement's first sample, as if sampling had started at 0.
     */
    [[nodiscard]] fw::Result<> sample();

    /** @brief Batches dropped since boot because the link was too slow. */
    [[nodiscard]] std::uint32_t dropped_batches() const noexcept
    {
        return dropped_batches_;
    }

private:
    fw::Result<> on_command( const progressor::Command &command );
    fw::Result<> on_ble( const channels::BleState &state );
    /** @brief The live screen is the normal mode: it wants readings, and brings them back after failed reads. */
    fw::Result<> on_device_mode( const channels::DeviceMode &mode );
    /** @brief Calibrate or set the sample rate, publishing the calibration state as it goes. */
    fw::Result<> on_config_command( const channels::ConfigCommand &command );
    fw::Result<> add_calibration_point( float kg );
    fw::Result<> reset_calibration();
    /** @brief Remove a point, then answer as Crimpdeq: the new calibration if it was removed, then whether it was. */
    fw::Result<> remove_calibration_point( std::uint8_t index );
    /** @brief Send the calibration as Crimpdeq does: the factor, then each point. */
    fw::Result<> send_calibration();
    /** @brief Set the sample rate if supported, then reply with the configured one, as Crimpdeq does. */
    fw::Result<> set_sample_rate( std::uint16_t samples_per_second );
    void publish_calibration( channels::CalibrationStatus status ) const;
    fw::Result<> start_measurement();
    /** @brief Stop measuring; send the pending samples first if @p send_pending. */
    fw::Result<> stop_measurement( bool send_pending );
    /** @brief Start the load cell at @p rate. */
    fw::Result<> start_load_cell( hal::SampleRate rate );
    /** @brief Run the load cell as the pacer says: continuously at full rate, otherwise stopped between idle readings. */
    fw::Result<> follow_mode();
    /** @brief The next conversion, starting the load cell if it could not start before. */
    fw::Result<load_cell_svc::ForceSample> read_next();
    /** @brief Start the load cell, read one conversion, and stop it. */
    fw::Result<load_cell_svc::ForceSample> read_once();
    /** @brief Log a failed read; after max_read_failures, stop sampling until something asks again. */
    void on_read_failure( std::errc error );
    /** @brief Add the sample, taken at @p rate, to the batch, sending it once full. */
    void stream( const load_cell_svc::ForceSample &sample, hal::SampleRate rate );
    /** @brief Look for a steady reading to zero at, sampling until one comes; a tare during a tare is ignored. */
    fw::Result<> start_tare();
    /** @brief Zero at the result if it was steady, publish how the tare went, and idle the load cell. */
    void finish_tare( const tare::Result &result );
    void cancel_tare();
    void publish_tare( channels::TareStatus status ) const;
    /**
     * @brief Send the pending samples, if any. A packet the link has no room for is
     *        dropped and counted; nobody listening is not an error; anything else is logged.
     */
    void send_batch();
    /** @brief Send a reply, waiting up to reply_timeout for room in the notification queue. */
    fw::Result<> reply( const progressor::Packet &packet );
    /** @brief Log the measurement's SampleStats, its lost samples and the batches dropped. */
    void log_stats() const;
    /** @brief Publish channels::measurement_state: a measurement starting or stopping is activity for the power manager. */
    void publish_state() const;
    /** @brief Feed the pull tracker, and report what it and the display need; @p idle readings show as they are. */
    void track( const load_cell_svc::ForceSample &sample, bool idle );
    /** @brief Publish channels::pull while a pull is on, at most every pull_report_interval. */
    void report_pull( const load_cell_svc::ForceSample &sample );
    /** @brief Publish channels::force once display_interval of samples is in, or at once for an @p idle reading. */
    void report_force( const load_cell_svc::ForceSample &sample, bool idle );
    /** @brief Publish channels::force now, starting a new mean. */
    void publish_force( float kg );
    /** @brief Samples per batch: what one notification carries, and no more than max_batch_duration of them. */
    [[nodiscard]] std::size_t batch_capacity() const;

    load_cell_svc::ILoadCell &load_cell_;
    ble_svc::IClient &client_;
    progressor::ProgressorId id_;
    std::optional<hal::SampleRate> rate_; // the load cell's; empty: stopped
    sampling::Pacer pacer_{ sampling_config };
    sampling::Mode mode_{ sampling::Mode::off };
    std::chrono::microseconds latest_{ 0 }; // the last sample's timestamp: the pacer's clock
    bool stalled_{ false };                 // reads kept failing
    bool measuring_{ false };
    std::optional<std::uint64_t> origin_us_;
    std::optional<std::uint64_t> last_pull_us_;
    pull_tracker::Tracker tracker_{ pull_config };
    tare::Search tare_{ tare_config };
    float display_sum_kg_{ 0.0F };
    unsigned display_count_{ 0 };
    std::optional<std::uint64_t> display_since_us_;
    std::array<progressor::Sample, progressor::max_samples_per_packet> batch_{};
    std::size_t batch_size_{ 0 };
    std::size_t batch_capacity_{ 1 };
    unsigned read_failures_{ 0 };
    std::uint32_t dropped_batches_{ 0 };
    SampleStats stats_{}; // logged when the measurement stops
};

} // namespace measurement_manager
