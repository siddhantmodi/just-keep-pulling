# SPDX-License-Identifier: Apache-2.0

target_include_directories(app PRIVATE inc)

target_sources(app PRIVATE
    src/charging_screen.cpp
    src/live_screen.cpp
    src/message_screen.cpp
    src/screens.cpp
    src/status_bar.cpp
    src/ui.cpp
    src/ui_manager.cpp
    src/unit_splash_screen.cpp
    src/updating_screen.cpp
    src/widgets.cpp
)
