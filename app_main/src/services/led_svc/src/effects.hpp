/**
 * @file effects.hpp
 * @brief led_svc's frames: the RGB brightness of a Look or the intro at a time.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "led_svc.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace led_svc
{

/** @brief Brightness per channel, in percent. */
struct Rgb {
    std::uint8_t red{ 0 };
    std::uint8_t green{ 0 };
    std::uint8_t blue{ 0 };

    constexpr bool operator==( const Rgb & ) const = default;
};

[[nodiscard]] inline std::uint8_t scaled( float fraction, std::uint8_t percent ) noexcept
{
    return static_cast<std::uint8_t>( std::lround( std::clamp( fraction, 0.0F, 1.0F ) * static_cast<float>( percent ) ) );
}

[[nodiscard]] inline Rgb colored( Color color, std::uint8_t level ) noexcept
{
    switch( color ) {
    case Color::red:
        return { .red = level };
    case Color::green:
        return { .green = level };
    case Color::blue:
        return { .blue = level };
    case Color::off:
        break;
    }

    return {};
}

/** @brief Whether the Look changes over time. */
[[nodiscard]] inline bool animated( const Look &look ) noexcept
{
    return look.color != Color::off && look.effect != Effect::solid;
}

[[nodiscard]] inline Rgb frame( const Look &look, std::chrono::milliseconds since_start ) noexcept
{
    float fraction = 1.0F;
    if( look.effect == Effect::breathe ) {
        auto const phase = static_cast<float>( since_start.count() % breathe_period.count() ) / static_cast<float>( breathe_period.count() );
        float const wave = ( 1.0F + std::cos( 2.0F * std::numbers::pi_v<float> * phase ) ) / 2.0F;
        fraction = wave * wave; // longer near off, as a breath
    } else if( look.effect == Effect::blink ) {
        fraction = since_start.count() % blink_period.count() < blink_on.count() ? 1.0F : 0.0F;
    }

    return colored( look.color, scaled( fraction, look.percent ) );
}

/** @brief The hue from red (0) through green (1/3) to blue (2/3), at full saturation. */
[[nodiscard]] inline Rgb hue( float position, std::uint8_t percent ) noexcept
{
    float const sector = std::clamp( position, 0.0F, 2.0F / 3.0F ) * 6.0F; // 0..4
    auto const rise = [sector]( float start ) { return std::clamp( sector - start, 0.0F, 1.0F ); };
    float const red = 1.0F - rise( 1.0F );
    float const green = std::min( rise( 0.0F ), 1.0F - rise( 3.0F ) );
    float const blue = rise( 2.0F );
    return { .red = scaled( red, percent ), .green = scaled( green, percent ), .blue = scaled( blue, percent ) };
}

[[nodiscard]] inline Rgb blend( Rgb from, Rgb to, float fraction ) noexcept
{
    auto const mix = [fraction]( std::uint8_t a, std::uint8_t b )
    {
        return static_cast<std::uint8_t>( std::lround( static_cast<float>( a ) + ( static_cast<float>( b ) - static_cast<float>( a ) ) * fraction ) );
    };
    return { .red = mix( from.red, to.red ), .green = mix( from.green, to.green ), .blue = mix( from.blue, to.blue ) };
}

/** @brief The intro's frame at @p since_start: the rainbow, then a fade into @p next's first frame. */
[[nodiscard]] inline Rgb intro_frame( std::chrono::milliseconds since_start, std::uint8_t percent, const Look &next ) noexcept
{
    if( since_start < rainbow_duration ) {
        float const position = static_cast<float>( since_start.count() ) / static_cast<float>( rainbow_duration.count() ) * ( 2.0F / 3.0F );
        return hue( position, percent );
    }

    float const fade = static_cast<float>( ( since_start - rainbow_duration ).count() ) / static_cast<float>( intro_fade.count() );
    return blend( hue( 2.0F / 3.0F, percent ), frame( next, std::chrono::milliseconds{ 0 } ), std::min( fade, 1.0F ) );
}

} // namespace led_svc
