/**
 * @file indicator.cpp
 * @brief power_manager::Indicator implementation.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "indicator.hpp"

namespace power_manager
{

using led_svc::Color;
using led_svc::Effect;

fw::Result<> Indicator::start()
{
    if( auto ret = led_.play_intro( led_percent ); !ret ) {
        return ret;
    }
    return show();
}

fw::Result<> Indicator::on_client_connection( bool connected )
{
    connected_ = connected;
    return show();
}

fw::Result<> Indicator::on_battery( std::uint8_t percent )
{
    low_battery_ = percent <= low_battery_led_percent;
    return show();
}

fw::Result<> Indicator::on_sleep( bool sleeping )
{
    sleeping_ = sleeping;
    return show();
}

fw::Result<> Indicator::show()
{
    led_svc::Look look{ .color = Color::blue, .effect = Effect::breathe, .percent = led_percent };
    if( sleeping_ ) {
        look = {};
    } else if( low_battery_ ) {
        look = { .color = Color::red, .effect = Effect::blink, .percent = led_percent };
    } else if( connected_ ) {
        look = { .color = Color::green, .effect = Effect::solid, .percent = led_percent };
    }
    return led_.show( look );
}

} // namespace power_manager
