# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(test_button_svc)

target_compile_options(app PRIVATE -Werror)

# The service with the real gesture recognizer and zbus channels, fed by
# gpio-keys on one of native_sim's emulated GPIOs.
target_include_directories(app PRIVATE
    ../../../channels/inc
    ../../../modules/device_model/inc
    ../../../modules/firmware_update/inc
    ../../../modules/gesture/inc
    ../../../modules/progressor/inc
)

target_sources(app PRIVATE
    ../src/button_svc.cpp
    ../../../channels/src/channels.cpp
    ../../../modules/gesture/src/gesture.cpp
    ../../../modules/progressor/src/progressor.cpp
    src/test_button_svc.cpp
)
