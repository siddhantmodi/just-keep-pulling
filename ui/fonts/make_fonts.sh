#!/bin/sh
# Generate the LVGL fonts. Needs Node; npx fetches lv_font_conv.
set -e
cd "$(dirname "$0")"
npx lv_font_conv --font BarlowCondensedTNUM-Bold.ttf --size 55 --bpp 1 \
    --range 0x30-0x39 --symbols ".-kglbOVER%" --no-kern \
    --format lvgl --lv-font-name jkp_font_big_55 -o ../lvgl/jkp_font_big_55.c
npx lv_font_conv --font BarlowTNUM-SemiBold.ttf --size 16 --bpp 1 \
    --range 0x20-0x7E \
    --format lvgl --lv-font-name jkp_font_text_16 -o ../lvgl/jkp_font_text_16.c
npx lv_font_conv --font BarlowTNUM-SemiBold.ttf --size 12 --bpp 1 \
    --range 0x20,0x2B,0x2D-0x2E,0x30-0x39,0x61-0x7A \
    --format lvgl --lv-font-name jkp_font_text_12 -o ../lvgl/jkp_font_text_12.c
