/**
 * @file message_screen.hpp
 * @brief A two-line message under the status bar (UI spec: Two-line message).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "status_bar.hpp"

#include <lvgl.h>

namespace ui_manager
{

class MessageScreen
{
public:
    MessageScreen( lv_obj_t *screen, const char *first, const char *second );

    [[nodiscard]] StatusBar &status() noexcept
    {
        return status_;
    }

private:
    StatusBar status_;
};

} // namespace ui_manager
