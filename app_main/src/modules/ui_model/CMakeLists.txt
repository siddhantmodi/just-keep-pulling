# SPDX-License-Identifier: Apache-2.0

target_include_directories(app PRIVATE inc)

target_sources(app PRIVATE
    src/ui_band.cpp
    src/ui_flow.cpp
    src/ui_status.cpp
)
