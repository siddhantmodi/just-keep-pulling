/**
 * @file ui_band.hpp
 * @brief The band at the bottom of the live screen: tare, calibration and the
 *        auto-off warning (UI spec: Tare, Calibration, Auto-off).
 *
 * Pure, no Zephyr, timed like gesture::Recognizer. It says what the band shows;
 * the view animates it: sliding in and out, and the bar from bar->started_at.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

namespace ui_model
{

struct BandTiming {
    std::chrono::milliseconds tare; // the tare's longest wait: the bar's length
    std::chrono::milliseconds hold_still;
    std::chrono::milliseconds zeroed_hold;
    std::chrono::milliseconds not_steady_hold;
    std::chrono::milliseconds calibration_point;
    std::chrono::milliseconds calibration_linger; // after the last point
    std::chrono::milliseconds auto_off_warning;
};

enum class BandText : std::uint8_t {
    taring,
    hold_still,
    zeroed,
    not_steady,
    calibrating,
    turning_off,
};

struct BandBar {
    enum class Motion : std::uint8_t {
        shrinks,
        grows
    };

    Motion motion;
    std::chrono::milliseconds started_at;
    std::chrono::milliseconds length;

    bool operator==( const BandBar & ) const = default;
};

/** @brief How much of the bar shows at @p now: 0 is empty, 1 is full. */
[[nodiscard]] float bar_fraction( BandBar bar, std::chrono::milliseconds now ) noexcept;

struct BandView {
    BandText text;
    std::optional<BandBar> bar;

    bool operator==( const BandView & ) const = default;
};

class Band
{
public:
    explicit Band( BandTiming timing ) noexcept;

    /** @brief Ignored during a tare; during a result's hold, the band is reused. */
    void on_tare_started( std::chrono::milliseconds now ) noexcept;
    void on_tare_finished( bool tared, std::chrono::milliseconds now ) noexcept;

    /** @brief One calibration point, measured between started and finished. */
    void on_calibration_started( std::chrono::milliseconds now ) noexcept;
    void on_calibration_finished( std::chrono::milliseconds now ) noexcept;

    void on_auto_off_warning( std::chrono::milliseconds now ) noexcept;
    void on_auto_off_cancelled() noexcept;

    /** @brief Drop the band at once, whatever it shows. */
    void clear() noexcept;

    void on_deadline( std::chrono::milliseconds now ) noexcept;
    [[nodiscard]] std::optional<std::chrono::milliseconds> deadline() const noexcept;

    /** @return Nothing while the band is out. */
    [[nodiscard]] std::optional<BandView> view() const noexcept;

    /** @brief A tare has started and has no result yet. */
    [[nodiscard]] bool taring() const noexcept;

private:
    BandTiming timing_;
    std::optional<BandView> view_;
    std::optional<std::chrono::milliseconds> deadline_;
};

} // namespace ui_model
