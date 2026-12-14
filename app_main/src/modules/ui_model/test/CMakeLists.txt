# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(test_ui_model)

target_compile_options(app PRIVATE -Werror)

target_include_directories(app PRIVATE ../inc ../../device_model/inc ../../gesture/inc ../../number_format/inc)

target_sources(app PRIVATE
    ../src/ui_band.cpp
    ../src/ui_flow.cpp
    ../src/ui_status.cpp
    src/test_ui_band.cpp
    src/test_ui_flow.cpp
    src/test_ui_status.cpp
)
