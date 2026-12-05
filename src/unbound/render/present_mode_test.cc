/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/present_mode.hpp"

#include "gtest/gtest.h"

namespace unbound::render {
namespace {

static_assert(presentModeFor(true, true, true) == PresentMode::k_vsync);
static_assert(presentModeFor(false, false, false) == PresentMode::k_vsync);

TEST(PresentModeTest, VsyncOnIsVsyncWhateverIsSupported) {
    for (bool const mailbox : {false, true}) {
        for (bool const immediate : {false, true}) {
            EXPECT_EQ(presentModeFor(true, mailbox, immediate), PresentMode::k_vsync)
                << mailbox << immediate;
        }
    }
}

TEST(PresentModeTest, VsyncOffPrefersMailboxWhenSupported) {
    EXPECT_EQ(presentModeFor(false, true, true), PresentMode::k_mailbox);
    EXPECT_EQ(presentModeFor(false, true, false), PresentMode::k_mailbox);
}

TEST(PresentModeTest, VsyncOffFallsBackToImmediateWithoutMailbox) {
    EXPECT_EQ(presentModeFor(false, false, true), PresentMode::k_immediate);
}

TEST(PresentModeTest, VsyncOffWithNeitherSupportedFallsBackToVsync) {
    EXPECT_EQ(presentModeFor(false, false, false), PresentMode::k_vsync);
}

}  // namespace
}  // namespace unbound::render
