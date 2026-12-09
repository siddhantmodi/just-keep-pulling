# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(test_power_manager)

target_compile_options(app PRIVATE -Werror)

# The Power, Activity, Shutdown, Indicator and Gauge classes with a mocked PMIC, LED, client
# and fuel gauge (each component's or the HAL's own mock), the app's real zbus channels
# and settings, and the real progressor encoding.
target_include_directories(app PRIVATE
    ../inc
    ../src
    ../../../channels/inc
    ../../../modules/device_model/inc
    ../../../modules/firmware_update/inc
    ../../../modules/gesture/inc
    ../../../modules/progressor/inc
    ../../../services/ble_svc/inc
    ../../../services/ble_svc/mocks
    ../../../services/led_svc/inc
    ../../../services/led_svc/mocks
    ../../../services/pmic_svc/inc
    ../../../services/pmic_svc/mocks
)

target_sources(app PRIVATE
    ../../../channels/src/channels.cpp
    ../../../modules/progressor/src/progressor.cpp
    ../src/activity.cpp
    ../src/gauge.cpp
    ../src/indicator.cpp
    ../src/power.cpp
    ../src/shutdown.cpp
    src/power_states.cpp
    src/test_activity.cpp
    src/test_curve_gauge.cpp
    src/test_gauge.cpp
    src/test_indicator.cpp
    src/test_power.cpp
    src/test_shutdown.cpp
)
