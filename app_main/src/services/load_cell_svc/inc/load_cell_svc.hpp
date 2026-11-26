/**
 * @file load_cell_svc.hpp
 * @brief Load-cell service public API: the ILoadCell interface and the app's load cell.
 *
 * Samples the load cell and converts readings to kg (tare, calibration
 * factor). The factor, the calibration points and the configured sample rate
 * are saved in settings and loaded by init(), so a refit after a reboot still
 * uses the earlier points, as in Crimpdeq.
 *
 * Not thread-safe, apart from the configured sample rate: call from a single
 * thread (the measurement manager).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "calibration.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <fw/error.hpp>
#include <hal/load_cell_adc.hpp>
#include <span>

namespace load_cell_svc
{

struct ForceSample {
    float kg;
    /** Microseconds since boot when the ADC completed the conversion. */
    std::uint64_t timestamp_us;
    /** The ADC code it came from, before tare and calibration. */
    std::int32_t raw;
};

class ILoadCell
{
public:
    /** @brief Check the ADC and load the saved factor, points and rate (the defaults if none, or if unusable). */
    [[nodiscard]] virtual fw::Result<> init() = 0;

    /** @brief The configured sampling rate, saved in settings (default 175 SPS). */
    [[nodiscard]] virtual hal::SampleRate sample_rate() const = 0;

    /**
     * @brief Change and save the configured rate; it applies from the next
     *        start(). Safe to call from another thread (e.g. the debug shell).
     */
    [[nodiscard]] virtual fw::Result<> set_sample_rate( hal::SampleRate rate ) = 0;

    /** @brief Sample continuously at @p rate. */
    [[nodiscard]] virtual fw::Result<> start( hal::SampleRate rate ) = 0;

    /** @brief Wait up to @p timeout for the next sample, in kg. See hal::ILoadCellAdc::read for the errors. */
    [[nodiscard]] virtual fw::Result<ForceSample> read( std::chrono::microseconds timeout ) = 0;

    [[nodiscard]] virtual fw::Result<> stop() = 0;

    /** @brief Samples lost since the last start because reads fell behind. */
    [[nodiscard]] virtual std::uint32_t lost_samples() const = 0;

    /**
     * @brief Zero the scale: the average reading over 200 ms becomes the
     *        no-load offset. Samples at the running rate, or briefly at the
     *        configured rate when stopped: the zero differs slightly between rates.
     */
    [[nodiscard]] virtual fw::Result<> tare() = 0;

    /**
     * @brief Measure a calibration point under @p kg (average over 1.25 s at
     *        90 SPS), then restore the previous sampling. Once the points hold
     *        two different loads, refit the factor and save it. Returns the
     *        number of points. On any failure the points and factor are as
     *        before.
     *
     * Fails with invalid_argument for a negative or non-finite weight,
     * no_buffer_space after 20 points, and calibration::fit_factor's errors
     * when the new point makes the fit fail: the point is dropped, as Crimpdeq
     * does.
     */
    [[nodiscard]] virtual fw::Result<std::size_t> add_calibration_point( float kg ) = 0;

    /**
     * @brief Remove the point at @p index, then refit the factor from the rest
     *        and save it. Returns the number of points left. The removal is kept
     *        even when the rest cannot be fit (fewer than two loads, or a failed
     *        fit): the factor stays as it was, as Crimpdeq does.
     *
     * Fails with invalid_argument for an index past the points.
     */
    [[nodiscard]] virtual fw::Result<std::size_t> remove_calibration_point( std::size_t index ) = 0;

    /** @brief Erase the saved factor and points, and return to the default factor. */
    [[nodiscard]] virtual fw::Result<> reset_calibration() = 0;

    /** @brief The calibration points, in the order they were added; valid until the next change. */
    [[nodiscard]] virtual std::span<const calibration::Point> calibration_points() const = 0;

    /** @brief Grams per ADC code. */
    [[nodiscard]] virtual float calibration_factor() const = 0;

protected:
    // Never deleted through the interface: objects are static.
    ~ILoadCell() = default;
};

/** @brief The app's load cell (devicetree alias load-cell-adc). */
[[nodiscard]] ILoadCell &load_cell();

} // namespace load_cell_svc
