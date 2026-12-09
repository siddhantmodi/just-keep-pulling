# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(app_main)

# Application code builds warning-free; dependencies keep their own flags.
# -Wno-psabi: GCC's note that Arm argument passing for some types (e.g. std::span)
# changed in GCC 7.1. It only matters when linking objects built by GCC 6 or older.
target_compile_options(app PRIVATE -Werror -Wno-psabi)

target_sources(app PRIVATE src/main.cpp)

# zbus channels: the contracts shared by every layer
add_subdirectory_ifdef(CONFIG_ZBUS src/channels)

# Modules: pure logic, no Zephyr
add_subdirectory(src/modules/calibration)
add_subdirectory(src/modules/device_model)
add_subdirectory(src/modules/firmware_update)
add_subdirectory(src/modules/gesture)
add_subdirectory(src/modules/number_format)
add_subdirectory(src/modules/progressor)
add_subdirectory(src/modules/pull_tracker)
add_subdirectory(src/modules/sampling)
add_subdirectory(src/modules/tare)
add_subdirectory(src/modules/ui_model)

# Services: one subsystem or peripheral each, no thread of their own
add_subdirectory_ifdef(CONFIG_APP_IDENTITY_SVC src/services/identity_svc)
add_subdirectory_ifdef(CONFIG_APP_LOAD_CELL_SVC src/services/load_cell_svc)
add_subdirectory_ifdef(CONFIG_APP_BLE_SVC src/services/ble_svc)
add_subdirectory_ifdef(CONFIG_APP_PMIC_SVC src/services/pmic_svc)
add_subdirectory_ifdef(CONFIG_APP_LED_SVC src/services/led_svc)
add_subdirectory_ifdef(CONFIG_APP_BUTTON_SVC src/services/button_svc)
add_subdirectory_ifdef(CONFIG_APP_UPDATE_SVC src/services/update_svc)

# Managers: own a thread and an event queue; the only callers of single-threaded services
add_subdirectory_ifdef(CONFIG_APP_DEVICE_MANAGER src/managers/device_manager)
add_subdirectory_ifdef(CONFIG_APP_MEASUREMENT_MANAGER src/managers/measurement_manager)
add_subdirectory_ifdef(CONFIG_APP_POWER_MANAGER src/managers/power_manager)
add_subdirectory_ifdef(CONFIG_APP_UI_MANAGER src/managers/ui_manager)

# Debug builds only (debug.conf)
add_subdirectory_ifdef(CONFIG_APP_DEBUG_SHELL src/debug_shell)
add_subdirectory_ifdef(CONFIG_APP_EMULATED_LOAD src/emulated_load)
