/**
 * @file ui_status.hpp
 * @brief The status bar's icons (UI spec: Status icons).
 *
 * Pure, no Zephyr. The view does the 1 Hz blinking.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <cstdint>

namespace ui_model
{

struct StatusInput {
    bool connected;
    std::uint8_t percent;
    bool external_power;
    bool charged; // charging complete
};

struct Status {
    bool bluetooth_blinks;
    std::uint8_t battery_level; // icon_batt_NN
    bool battery_blinks;
    bool bolt;

    bool operator==( const Status & ) const = default;
};

[[nodiscard]] Status status( StatusInput input ) noexcept;

} // namespace ui_model
