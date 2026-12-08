# SPDX-License-Identifier: Apache-2.0

if(CONFIG_JKP_UI_ASSETS)
    zephyr_include_directories(lvgl)
    zephyr_library_named(jkp_ui_assets)
    zephyr_library_sources(
        lvgl/jkp_font_big_55.c
        lvgl/jkp_font_text_12.c
        lvgl/jkp_font_text_16.c
        lvgl/jkp_ui_icons.c
    )
    zephyr_library_compile_definitions(LV_LVGL_H_INCLUDE_SIMPLE)
endif()
