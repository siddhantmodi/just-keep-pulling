/**
 * @file test_screens.cpp
 * @brief The screens against their golden renders in screens/, checked by eye against ui/screens.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "screens.hpp"
#include "screenshot.hpp"

#include <gtest/gtest.h>

namespace
{

using Screens = Screenshot;

TEST_F( Screens, Intro )
{
    ui_manager::screens::intro( screen() );
    EXPECT_TRUE( matches( "01_intro" ) );
}

} // namespace
