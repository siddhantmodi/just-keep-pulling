# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(test_ui_manager)

target_compile_options(app PRIVATE -Werror)

# The screens, rendered on a 1 bit per pixel test display and compared with the PNGs in screens/.
target_include_directories(app PRIVATE ../src)

target_sources(app PRIVATE
    ../src/screens.cpp
    ../src/text.cpp
    src/screenshot.cpp
    src/test_screens.cpp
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
