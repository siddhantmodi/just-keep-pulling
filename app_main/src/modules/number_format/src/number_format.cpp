/**
 * @file number_format.cpp
 * @brief How the display writes a force.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "number_format.hpp"

#include <charconv>
#include <cmath>
#include <cstdlib>

namespace number_format
{

namespace
{

constexpr float lb_per_kg = 2.20462262F;

// In tenths of the unit shown: one decimal from -9.9 to 99.9.
constexpr long one_decimal_min = -99;
constexpr long one_decimal_max = 999;

} // namespace

Text format( float kg, Unit unit ) noexcept
{
    float const value = unit == Unit::lb ? kg * lb_per_kg : kg;
    long const tenths = std::lround( value * 10.0F );

    Text text;
    char *const first = text.chars_.data();
    char *const last = first + text.chars_.size();
    char *end = first;

    if( tenths < one_decimal_min || tenths > one_decimal_max ) {
        end = std::to_chars( first, last, std::lround( value ) ).ptr;
    } else {
        // Built from the magnitude, so a value that rounds to zero never shows "-0.0".
        if( tenths < 0 ) {
            *end++ = '-';
        }

        long const magnitude = std::labs( tenths );
        end = std::to_chars( end, last, magnitude / 10 ).ptr;
        *end++ = '.';
        *end++ = static_cast<char>( '0' + ( magnitude % 10 ) );
    }

    text.size_ = static_cast<std::size_t>( end - first );
    return text;
}

std::string_view symbol( Unit unit ) noexcept
{
    return unit == Unit::lb ? "lb" : "kg";
}

} // namespace number_format
