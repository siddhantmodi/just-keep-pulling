# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(test_ui_manager)

target_compile_options(app PRIVATE -Werror)

# The screens, rendered on a 1 bit per pixel test display and compared with the PNGs in screens/.
set(modules ${CMAKE_CURRENT_SOURCE_DIR}/../../../modules)
target_include_directories(app PRIVATE
    ../src
    ${modules}/device_model/inc
    ${modules}/gesture/inc
    ${modules}/number_format/inc
    ${modules}/ui_model/inc
)

target_sources(app PRIVATE
    ../src/charging_screen.cpp
    ../src/live_screen.cpp
    ../src/message_screen.cpp
    ../src/screens.cpp
    ../src/status_bar.cpp
    ../src/ui.cpp
    ../src/unit_splash_screen.cpp
    ../src/updating_screen.cpp
    ../src/widgets.cpp
    ${modules}/number_format/src/number_format.cpp
    ${modules}/ui_model/src/ui_band.cpp
    ${modules}/ui_model/src/ui_flow.cpp
    ${modules}/ui_model/src/ui_status.cpp
    src/screenshot.cpp
    src/test_screens.cpp
    src/test_ui.cpp
)

set(actual_dir ${CMAKE_BINARY_DIR}/screens)
file(MAKE_DIRECTORY ${actual_dir})
target_compile_definitions(app PRIVATE
    JKP_SCREENS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/screens"
    JKP_ACTUAL_DIR="${actual_dir}"
    LODEPNG_NO_COMPILE_CPP
)

# Reads and writes the PNGs with the host's C library.
target_sources(native_simulator INTERFACE src/host_files_bottom.c)
