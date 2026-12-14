/**
 * @file updating_screen.hpp
 * @brief The updating screen: the status bar, the upload's progress and
 *        "keep phone close" (UI spec: Firmware update).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "status_bar.hpp"

#include <cstdint>
#include <lvgl.h>

namespace ui_manager
{

class UpdatingScreen
{
public:
    explicit UpdatingScreen( lv_obj_t *screen );

    void set_percent( std::uint8_t percent );

    [[nodiscard]] StatusBar &status() noexcept
    {
        return status_;
    }

private:
    StatusBar status_;
    lv_obj_t *bar_;
    lv_obj_t *percent_;
};

} // namespace ui_manager
