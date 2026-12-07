/**
 * @file led.cpp
 * @brief led_svc::Led implementation.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "led.hpp"

#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include <expected>
#include <initializer_list>
#include <system_error>
#include <utility>

LOG_MODULE_REGISTER( led_svc, CONFIG_APP_LED_SVC_LOG_LEVEL );

namespace led_svc
{

namespace
{

/** @brief Holds the mutex for the scope; K_FOREVER as the LED's calls are short. */
class Locked
{
public:
    explicit Locked( k_mutex &mutex )
        : mutex_{ mutex }
    {
        k_mutex_lock( &mutex_, K_FOREVER );
    }
    ~Locked()
    {
        k_mutex_unlock( &mutex_ );
    }
    Locked( const Locked & ) = delete;
    Locked &operator=( const Locked & ) = delete;

private:
    k_mutex &mutex_;
};

} // namespace

fw::Result<> Led::init()
{
    for( const led_dt_spec *led : { &red_, &green_, &blue_ } ) {
        if( !led_is_ready_dt( led ) ) {
            LOG_ERR( "LED not ready" );
            return std::unexpected( std::errc::no_such_device );
        }
    }
    k_mutex_init( &lock_ );
    ticker_.owner = this;
    k_work_init_delayable( &ticker_.work, on_tick );
    Locked const locked{ lock_ };
    look_ = {};
    intro_ = false;
    written_valid_ = false;
    return render();
}

fw::Result<> Led::show( const Look &look )
{
    Locked const locked{ lock_ };
    bool const ends_intro = intro_ && look.color == Color::off;
    if( look == look_ && written_valid_ && !ends_intro ) {
        return {};
    }

    look_ = look;
    look_start_ms_ = k_uptime_get();
    if( ends_intro ) {
        intro_ = false;
    }

    return render();
}

fw::Result<> Led::play_intro( std::uint8_t percent )
{
    Locked const locked{ lock_ };
    intro_ = true;
    intro_percent_ = percent;
    intro_start_ms_ = k_uptime_get();
    return render();
}

Look Led::look() const
{
    return look_;
}

void Led::on_tick( k_work *work )
{
    auto *ticker = CONTAINER_OF( k_work_delayable_from_work( work ), Ticker, work );
    Led &led = *ticker->owner;
    Locked const locked{ led.lock_ };
    if( auto ret = led.render(); !ret ) {
        LOG_WRN( "LED frame not written: %d", fw::err::to_zephyr( ret.error() ) );
    }
}

fw::Result<> Led::render()
{
    std::int64_t const now = k_uptime_get();
    Rgb rgb{};
    if( intro_ ) {
        std::chrono::milliseconds const since{ now - intro_start_ms_ };
        if( since < rainbow_duration + intro_fade ) {
            rgb = intro_frame( since, intro_percent_, look_ );
        } else {
            intro_ = false;
            look_start_ms_ = intro_start_ms_ + ( rainbow_duration + intro_fade ).count();
        }
    }

    if( !intro_ ) {
        rgb = frame( look_, std::chrono::milliseconds{ now - look_start_ms_ } );
    }

    if( intro_ || animated( look_ ) ) {
        k_work_reschedule( &ticker_.work, K_MSEC( frame_interval.count() ) );
    } else {
        k_work_cancel_delayable( &ticker_.work );
    }

    return write( rgb );
}

fw::Result<> Led::write( Rgb rgb )
{
    if( written_valid_ && rgb == written_ ) {
        return {};
    }

    // All three are set; the first failure is returned.
    fw::Result<> result{};
    for( auto [led, level] : { std::pair{ &red_, rgb.red }, std::pair{ &green_, rgb.green }, std::pair{ &blue_, rgb.blue } } ) {
        if( auto ret = fw::err::check( led_set_brightness_dt( led, level ) ); !ret && result ) {
            result = ret;
        }
    }
    written_ = rgb;
    written_valid_ = static_cast<bool>( result );
    return result;
}

} // namespace led_svc
