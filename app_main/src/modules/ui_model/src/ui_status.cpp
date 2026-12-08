/**
 * @file ui_status.cpp
 * @brief The status bar's icons.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "ui_status.hpp"

namespace ui_model
{

namespace
{

constexpr std::uint8_t full_level = 16;
constexpr std::uint8_t blink_percent = 10;

std::uint8_t battery_level( StatusInput input ) noexcept
{
    if( input.charged ) {
        return full_level;
    }

    auto const level = static_cast<std::uint8_t>( ( full_level * input.percent + 50 ) / 100 );
    return input.percent > 0 && level == 0 ? std::uint8_t{ 1 } : level;
}

} // namespace

Status status( StatusInput input ) noexcept
{
    return { .bluetooth_blinks = !input.connected,
             .battery_level = battery_level( input ),
             .battery_blinks = input.percent <= blink_percent && !input.external_power,
             .bolt = input.external_power };
}

} // namespace ui_model
