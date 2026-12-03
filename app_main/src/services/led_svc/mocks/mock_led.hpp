/**
 * @file mock_led.hpp
 * @brief led_svc::MockLed: GoogleMock of led_svc::ILed, for tests of its users.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "led_svc.hpp"

#include <cstdint>
#include <fw/error.hpp>
#include <gmock/gmock.h>

namespace led_svc
{

class MockLed : public ILed
{
public:
    MOCK_METHOD( fw::Result<>, init, (), ( override ) );
    MOCK_METHOD( fw::Result<>, show, ( const Look &look ), ( override ) );
    MOCK_METHOD( fw::Result<>, play_intro, ( std::uint8_t percent ), ( override ) );
    MOCK_METHOD( Look, look, (), ( const, override ) );
};

} // namespace led_svc
