/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/window_mode_apply.hpp"

#include <gtest/gtest.h>

#include "src/unbound/config/window_mode.hpp"

namespace unbound::app {
namespace {

TEST(ConfinesCursor, FullscreenConfines) { EXPECT_TRUE(confinesCursor(WindowMode::k_fullscreen)); }

TEST(ConfinesCursor, BorderlessConfines) { EXPECT_TRUE(confinesCursor(WindowMode::k_borderless)); }

TEST(ConfinesCursor, WindowedDoesNotConfine) {
    EXPECT_FALSE(confinesCursor(WindowMode::k_windowed));
}

TEST(ConfinesCursor, IsUsableAtCompileTime) {
    static_assert(confinesCursor(WindowMode::k_fullscreen));
    static_assert(confinesCursor(WindowMode::k_borderless));
    static_assert(!confinesCursor(WindowMode::k_windowed));
}

}  // namespace
}  // namespace unbound::app
