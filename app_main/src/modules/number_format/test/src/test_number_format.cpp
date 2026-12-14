/**
 * @file test_number_format.cpp
 * @brief Unit tests for how the display writes a force (UI spec: Number format).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "number_format.hpp"

#include <gtest/gtest.h>
#include <string_view>

using number_format::format;
using number_format::symbol;
using number_format::Unit;
using namespace std::string_view_literals;

namespace
{

TEST( FormatTest, OneDecimalBelowHundred )
{
    EXPECT_EQ( format( 0.0F, Unit::kg ).view(), "0.0"sv );
    EXPECT_EQ( format( 9.94F, Unit::kg ).view(), "9.9"sv );
    EXPECT_EQ( format( 42.3F, Unit::kg ).view(), "42.3"sv );
    EXPECT_EQ( format( 99.94F, Unit::kg ).view(), "99.9"sv );
}

TEST( FormatTest, WholeNumbersFromHundred )
{
    EXPECT_EQ( format( 100.0F, Unit::kg ).view(), "100"sv );
    EXPECT_EQ( format( 104.6F, Unit::kg ).view(), "105"sv );
    EXPECT_EQ( format( 129.0F, Unit::kg ).view(), "129"sv );
    EXPECT_EQ( format( 330.7F, Unit::kg ).view(), "331"sv );
}

TEST( FormatTest, DecidesOnTheValueRoundedToOneDecimal )
{
    EXPECT_EQ( format( 99.96F, Unit::kg ).view(), "100"sv );
    EXPECT_EQ( format( -9.96F, Unit::kg ).view(), "-10"sv );
}

TEST( FormatTest, NegativeDriftKeepsOneDecimalDownToMinusTen )
{
    EXPECT_EQ( format( -0.3F, Unit::kg ).view(), "-0.3"sv );
    EXPECT_EQ( format( -9.94F, Unit::kg ).view(), "-9.9"sv );
}

TEST( FormatTest, WholeNumbersBelowMinusTen )
{
    EXPECT_EQ( format( -12.4F, Unit::kg ).view(), "-12"sv );
    EXPECT_EQ( format( -104.6F, Unit::kg ).view(), "-105"sv );
}

TEST( FormatTest, NeverNegativeZero )
{
    EXPECT_EQ( format( -0.0F, Unit::kg ).view(), "0.0"sv );
    EXPECT_EQ( format( -0.04F, Unit::kg ).view(), "0.0"sv );
}

TEST( FormatTest, PoundsUseTheSameRule )
{
    EXPECT_EQ( format( 42.3F, Unit::lb ).view(), "93.3"sv ); // 93.26 lb
    EXPECT_EQ( format( 50.0F, Unit::lb ).view(), "110"sv );  // 110.23 lb: whole, though 50 kg isn't
    EXPECT_EQ( format( 150.0F, Unit::lb ).view(), "331"sv ); // capacity, 330.69 lb
    EXPECT_EQ( format( -0.3F, Unit::lb ).view(), "-0.7"sv ); // -0.66 lb
}

TEST( SymbolTest, KilogramsAndPounds )
{
    EXPECT_EQ( symbol( Unit::kg ), "kg"sv );
    EXPECT_EQ( symbol( Unit::lb ), "lb"sv );
}

} // namespace
