/**
 * @file ui.hpp
 * @brief ui_manager::Ui: what each event does to the display.
 *
 * Owns the screen flow and the screen showing, and turns the models' output
 * into drawing and animations. Only the UI thread calls it: LVGL is single
 * threaded.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "charging_screen.hpp"
#include "device_model.hpp"
#include "live_screen.hpp"
#include "message_screen.hpp"
#include "ui_band.hpp"
#include "ui_flow.hpp"
#include "ui_status.hpp"
#include "unit_splash_screen.hpp"
#include "updating_screen.hpp"

#include <chrono>
#include <cstdint>
#include <lvgl.h>
#include <optional>

namespace ui_manager
{

/** @brief The UI spec's timings. */
inline constexpr ui_model::FlowTiming flow_timing{ .update_complete = std::chrono::milliseconds{ 2000 },
                                                   .unit_splash = std::chrono::milliseconds{ 800 },
                                                   .gg = std::chrono::milliseconds{ 500 },
                                                   .battery_low = std::chrono::milliseconds{ 3000 },
                                                   .update_failed = std::chrono::milliseconds{ 3000 },
                                                   .power_off_failed = std::chrono::milliseconds{ 3000 } };
inline constexpr ui_model::BandTiming band_timing{ .tare = std::chrono::milliseconds{ 2000 },
                                                   .hold_still = std::chrono::milliseconds{ 500 },
                                                   .zeroed_hold = std::chrono::milliseconds{ 1000 },
                                                   .not_steady_hold = std::chrono::milliseconds{ 1500 },
                                                   .calibration_point = std::chrono::milliseconds{ 1250 },
                                                   .calibration_linger = std::chrono::milliseconds{ 200 },
                                                   .auto_off_warning = std::chrono::milliseconds{ 10000 } };
inline constexpr std::uint32_t blink_half_period_ms = 500;
inline constexpr std::uint32_t unit_push_ms = 200;
/** @brief From the hold screen to powering off: the button's long press, from started to completed. */
inline constexpr std::chrono::milliseconds hold_fill{ 2000 };

/** @brief The unit shown, saved as 1 for lb. */
inline constexpr const char *unit_key = "ui/unit";

struct Battery {
    std::uint8_t percent;
    bool external_power;
    bool charged;
};

class Ui
{
public:
    /** @param version The firmware's, for the intro and update complete: a string that outlives the Ui. */
    explicit Ui( const char *version ) noexcept;
    ~Ui();
    Ui( const Ui & ) = delete;
    Ui &operator=( const Ui & ) = delete;
    Ui( Ui && ) = delete;
    Ui &operator=( Ui && ) = delete;

    /** @brief Take the saved unit, and draw the intro on a new screen; @p after_update: update complete follows it. */
    void start( bool after_update );

    void on_mode( device_model::Mode mode, std::chrono::milliseconds now );
    void on_action( device_model::Action action, std::chrono::milliseconds now );
    void on_ble( bool connected );
    void on_battery( Battery battery );
    void on_calibrating( bool measuring, std::chrono::milliseconds now );
    void on_tare_started( std::chrono::milliseconds now );
    void on_tare_finished( bool tared, std::chrono::milliseconds now );
    void on_auto_off_warning( std::chrono::milliseconds now );
    void on_auto_off_cancelled( std::chrono::milliseconds now );
    void on_power_off( std::chrono::milliseconds now );
    void on_battery_low( std::chrono::milliseconds now );
    void on_power_off_failed( std::chrono::milliseconds now );
    void on_update_progress( std::uint8_t percent );
    /** @param ok The upload is in, and the device restarts into it. */
    void on_update_finished( bool ok, std::chrono::milliseconds now );
    /** @brief Show a reading; a peak that falls has reset, and counts down. */
    void on_force( float kg, float peak_kg );

    void on_deadline( std::chrono::milliseconds now );
    [[nodiscard]] std::optional<std::chrono::milliseconds> deadline() const noexcept;

private:
    static void on_blink( lv_timer_t *timer );

    /** @brief Draw the flow's screen if it changed, and the band's view. */
    void show( std::chrono::milliseconds now );
    void show_band( std::chrono::milliseconds now );
    void show_status();
    void save_unit() const;
    lv_obj_t *replace_screen( lv_screen_load_anim_t anim );
    [[nodiscard]] StatusBar *status_bar() noexcept;

    const char *version_;
    ui_model::Flow flow_{ flow_timing, band_timing };
    std::optional<ui_model::Screen> shown_;
    std::optional<LiveScreen> live_;
    std::optional<ChargingScreen> charging_;
    std::optional<UnitSplashScreen> splash_;
    std::optional<MessageScreen> message_;
    std::optional<UpdatingScreen> updating_;
    std::optional<ui_model::BandView> band_shown_;
    lv_timer_t *blink_{ nullptr };
    bool blink_on_{ true };
    bool connected_{ false };
    Battery battery_{};
    bool calibrating_{ false };
    float kg_{ 0.0F };
    float peak_kg_{ 0.0F };
    std::uint8_t update_percent_{ 0 };
};

} // namespace ui_manager
