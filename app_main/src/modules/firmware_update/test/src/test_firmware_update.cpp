/**
 * @file test_firmware_update.cpp
 * @brief Unit tests for an upload's progress (UI spec: Firmware update).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "firmware_update.hpp"

#include <cstddef>
#include <gtest/gtest.h>
#include <optional>

using firmware_update::State;
using firmware_update::Status;
using firmware_update::Tracker;

namespace
{

constexpr std::size_t image_size = 100'000;

class FirmwareUpdateTest : public ::testing::Test
{
protected:
    Tracker tracker_;
};

class FirmwareUpdateRunningTest : public FirmwareUpdateTest
{
protected:
    void SetUp() override
    {
        ASSERT_EQ( tracker_.on_chunk( 50'000, image_size ), ( State{ .status = Status::running, .percent = 50 } ) );
    }
};

TEST_F( FirmwareUpdateTest, TheFirstChunkStartsAtZero )
{
    EXPECT_EQ( tracker_.on_chunk( 256, image_size ), ( State{ .status = Status::running, .percent = 0 } ) );
}

TEST_F( FirmwareUpdateTest, TheStartAfterTheFirstChunkChangesNothing )
{
    ASSERT_EQ( tracker_.on_chunk( 256, image_size ), ( State{ .status = Status::running, .percent = 0 } ) );

    EXPECT_EQ( tracker_.on_started(), std::nullopt );
}

TEST_F( FirmwareUpdateTest, ProgressIsReportedOncePerPercent )
{
    ASSERT_EQ( tracker_.on_chunk( 1'000, image_size ), ( State{ .status = Status::running, .percent = 1 } ) );

    EXPECT_EQ( tracker_.on_chunk( 1'500, image_size ), std::nullopt );
    EXPECT_EQ( tracker_.on_chunk( 2'000, image_size ), ( State{ .status = Status::running, .percent = 2 } ) );
}

TEST_F( FirmwareUpdateTest, TheLastChunkIsAHundred )
{
    EXPECT_EQ( tracker_.on_chunk( image_size, image_size ), ( State{ .status = Status::running, .percent = 100 } ) );
}

TEST_F( FirmwareUpdateTest, AnImageOfNoSizeIsAtZero )
{
    EXPECT_EQ( tracker_.on_chunk( 0, 0 ), ( State{ .status = Status::running, .percent = 0 } ) );
}

TEST_F( FirmwareUpdateTest, NothingFailsWithoutAnUpload )
{
    EXPECT_EQ( tracker_.on_stopped(), std::nullopt );
    EXPECT_EQ( tracker_.on_disconnected(), std::nullopt );
}

TEST_F( FirmwareUpdateRunningTest, AnUploadedImageRestarts )
{
    EXPECT_EQ( tracker_.on_uploaded(), ( State{ .status = Status::restarting, .percent = 100 } ) );
}

TEST_F( FirmwareUpdateRunningTest, RestartingIgnoresTheRest )
{
    ASSERT_EQ( tracker_.on_uploaded(), ( State{ .status = Status::restarting, .percent = 100 } ) );

    EXPECT_EQ( tracker_.on_started(), std::nullopt );
    EXPECT_EQ( tracker_.on_chunk( 256, image_size ), std::nullopt );
    EXPECT_EQ( tracker_.on_stopped(), std::nullopt );
    EXPECT_EQ( tracker_.on_disconnected(), std::nullopt );
}

TEST_F( FirmwareUpdateRunningTest, AStoppedUploadFailsOnce )
{
    EXPECT_EQ( tracker_.on_stopped(), ( State{ .status = Status::failed, .percent = 50 } ) );
    EXPECT_EQ( tracker_.on_stopped(), std::nullopt );
}

TEST_F( FirmwareUpdateRunningTest, LeavingHalfwayFails )
{
    EXPECT_EQ( tracker_.on_disconnected(), ( State{ .status = Status::failed, .percent = 50 } ) );
}

TEST_F( FirmwareUpdateRunningTest, AResumedUploadRunsAgain )
{
    ASSERT_EQ( tracker_.on_disconnected(), ( State{ .status = Status::failed, .percent = 50 } ) );

    EXPECT_EQ( tracker_.on_chunk( 60'000, image_size ), ( State{ .status = Status::running, .percent = 60 } ) );
}

TEST_F( FirmwareUpdateRunningTest, ANewUploadStartsAtZero )
{
    EXPECT_EQ( tracker_.on_started(), ( State{ .status = Status::running, .percent = 0 } ) );
}

} // namespace
