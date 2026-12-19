/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/capture_frame.hpp"

#include <gtest/gtest.h>

#include <memory>

namespace {

TEST(CaptureFrameTest, DefaultsToAnEmptyUntaggedRgbaFrame) {
    unbound::CaptureFrame const frame;
    EXPECT_EQ(frame.tag, 0U);
    EXPECT_EQ(frame.width, 0);
    EXPECT_EQ(frame.height, 0);
    EXPECT_FALSE(frame.bgra);
    EXPECT_TRUE(frame.data.empty());
}

TEST(CaptureFrameTest, ThePtrOwnsAndHandsOverTheFrame) {
    unbound::CaptureFramePtr frame = std::make_unique<unbound::CaptureFrame>();
    frame->tag = 7;
    unbound::CaptureFramePtr const moved = std::move(frame);
    EXPECT_EQ(frame, nullptr);
    EXPECT_EQ(moved->tag, 7U);
}

}  // namespace
