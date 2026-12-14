/**
 * @file number_format.hpp
 * @brief How the display writes a force: the live value and the peak use the same rule.
 *
 * Pure functions, no Zephyr. One decimal below 100 (and down to -9.9), whole
 * numbers beyond, decided on the value rounded to one decimal; never "-0.0".
 * The rule applies to the number in the unit shown.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <array>
#include <cstddef>
#include <string_view>

namespace number_format
{

/** @brief The units the display shows: the user toggles between them. */
enum class Unit {
    kg,
    lb,
};

/** @brief A formatted number, kept in place so formatting doesn't allocate. */
class Text
{
public:
    [[nodiscard]] std::string_view view() const noexcept
    {
        return { chars_.data(), size_ };
    }

private:
    friend Text format( float kg, Unit unit ) noexcept;

    std::array<char, 12> chars_{};
    std::size_t size_{ 0 };
};

/** @brief A force measured in kg, written in the unit shown: e.g. "42.3", "100", "-0.3", "-12". */
[[nodiscard]] Text format( float kg, Unit unit ) noexcept;

/** @brief "kg" or "lb". */
[[nodiscard]] std::string_view symbol( Unit unit ) noexcept;

} // namespace number_format
