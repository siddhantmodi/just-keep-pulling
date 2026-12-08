# SPDX-License-Identifier: Apache-2.0

target_include_directories(app PRIVATE inc)

target_sources(app PRIVATE
    src/live_screen.cpp
    src/screens.cpp
    src/status_bar.cpp
    src/ui_manager.cpp
    src/widgets.cpp
)
