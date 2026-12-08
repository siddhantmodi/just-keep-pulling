/**
 * @file screenshot.cpp
 * @brief The Screenshot fixture: a 128 x 128, 1 bit per pixel LVGL display, and PNGs through lodepng.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "screenshot.hpp"

#include "host_files.h"

#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <libs/lodepng/lodepng.h>
#include <memory>
#include <string>

namespace
{

constexpr std::uint32_t size = 128;
constexpr std::size_t stride = size / 8;
// An I1 draw buffer starts with its two-colour palette.
constexpr std::size_t palette_size = 8;

std::array<std::uint8_t, palette_size + ( stride * size )> buffer{};
std::array<std::uint8_t, stride * size> frame{};
lv_display_t *display = nullptr;
std::chrono::milliseconds test_clock{ 0 };

std::uint32_t tick()
{
    return static_cast<std::uint32_t>( test_clock.count() );
}

struct LvFree {
    void operator()( unsigned char *ptr ) const
    {
        lv_free( ptr );
    }
};
using LvBytes = std::unique_ptr<unsigned char, LvFree>;

struct DrawBufDestroy {
    void operator()( lv_draw_buf_t *buf ) const
    {
        lv_draw_buf_destroy( buf );
    }
};
using DrawBuf = std::unique_ptr<lv_draw_buf_t, DrawBufDestroy>;

void flush( lv_display_t *disp, lv_area_t const * /*area*/, std::uint8_t *px_map )
{
    std::memcpy( frame.data(), px_map + palette_size, frame.size() );
    lv_display_flush_ready( disp );
}

void render()
{
    lv_obj_invalidate( lv_screen_active() );
    lv_refr_now( display );
}

std::string path( char const *dir, std::string_view name )
{
    return std::string( dir ) + "/" + std::string( name ) + ".png";
}

bool write( std::string const &file )
{
    unsigned char *png = nullptr;
    std::size_t png_size = 0;
    unsigned const error = lodepng_encode_memory( &png, &png_size, frame.data(), size, size, LCT_GREY, 1 );
    LvBytes const owned( png );
    return error == 0 && jkp_host_write_file( file.c_str(), png, png_size ) == 0;
}

/** @brief The number of pixels that differ from the PNG @p file, or -1 if it can't be read. */
long differences( std::string const &file )
{
    static std::array<std::uint8_t, 64 * 1024> png{};
    long const png_size = jkp_host_read_file( file.c_str(), png.data(), png.size() );
    if( png_size <= 0 ) {
        return -1;
    }

    // LVGL's lodepng decodes into an lv_draw_buf_t: here, rows of 1 bit per pixel.
    unsigned char *decoded = nullptr;
    unsigned width = 0;
    unsigned height = 0;
    unsigned const error = lodepng_decode_memory( &decoded, &width, &height, png.data(), png_size, LCT_GREY, 1 );
    DrawBuf const pixels( reinterpret_cast<lv_draw_buf_t *>( decoded ) );
    if( error != 0 || width != size || height != size ) {
        return -1;
    }

    long count = 0;
    for( std::size_t i = 0; i < frame.size(); ++i ) {
        count += std::popcount( static_cast<std::uint8_t>( frame[i] ^ pixels->data[i] ) );
    }

    return count;
}

} // namespace

void Screenshot::SetUp()
{
    if( display == nullptr ) {
        lv_init();
        lv_tick_set_cb( tick );
        display = lv_display_create( size, size );
        lv_display_set_color_format( display, LV_COLOR_FORMAT_I1 );
        lv_display_set_buffers( display, buffer.data(), nullptr, buffer.size(), LV_DISPLAY_RENDER_MODE_FULL );
        lv_display_set_flush_cb( display, flush );
    }

    // LVGL deletes the previous screen, even one a test left mid-push.
    lv_screen_load_anim( lv_obj_create( nullptr ), LV_SCREEN_LOAD_ANIM_NONE, 0, 0, true );
}

lv_obj_t *Screenshot::screen()
{
    return lv_screen_active();
}

std::chrono::milliseconds Screenshot::now()
{
    return test_clock;
}

void Screenshot::advance( std::chrono::milliseconds by )
{
    test_clock += by;
    lv_timer_handler();
}

::testing::AssertionResult Screenshot::matches( std::string_view name )
{
    render();
    std::string const golden = path( JKP_SCREENS_DIR, name );
    if( jkp_host_env_set( "JKP_UPDATE_SCREENS" ) != 0 ) {
        return write( golden ) ? ::testing::AssertionSuccess() << "updated " << golden : ::testing::AssertionFailure() << "can't write " << golden;
    }

    long const count = differences( golden );
    if( count == 0 ) {
        return ::testing::AssertionSuccess();
    }

    std::string const actual = path( JKP_ACTUAL_DIR, name );
    auto failure = ::testing::AssertionFailure();
    if( count < 0 ) {
        failure << "can't read " << golden << " (JKP_UPDATE_SCREENS=1 writes it)";
    } else {
        failure << name << ": " << count << " pixels differ from " << golden;
    }

    if( write( actual ) ) {
        failure << "; rendered: " << actual;
    }

    return failure;
}
