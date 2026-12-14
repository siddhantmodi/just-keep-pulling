/**
 * @file screenshot.hpp
 * @brief A fixture that renders the active screen as the panel shows it and compares it with a golden PNG.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <chrono>
#include <gtest/gtest.h>
#include <lvgl.h>
#include <string_view>

class Screenshot : public ::testing::Test
{
protected:
    /** @brief Load a new, empty screen. */
    void SetUp() override;

    [[nodiscard]] static lv_obj_t *screen();

    /** @brief The test's clock, which LVGL's tick follows: it only moves on advance(). */
    [[nodiscard]] static std::chrono::milliseconds now();

    /** @brief Move the clock on and run LVGL's timers: animations step to the new time. */
    static void advance( std::chrono::milliseconds by );

    /**
     * @brief Render the screen and compare it with test/screens/<name>.png: white ink on black.
     *
     * A mismatch writes the rendered frame to <build>/screens/<name>.png. With
     * JKP_UPDATE_SCREENS set, the golden is rewritten instead.
     */
    [[nodiscard]] static ::testing::AssertionResult matches( std::string_view name );
};
