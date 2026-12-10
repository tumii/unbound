/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/config/server_clamp.hpp"

#include <gtest/gtest.h>

namespace unbound {
namespace {

TEST(ServerClampTest, SliceViewAllowedByClampIsFalseOnlyForNoSlice) {
    EXPECT_TRUE(sliceViewAllowedByClamp("none"));
    EXPECT_TRUE(sliceViewAllowedByClamp("y0"));
    EXPECT_FALSE(sliceViewAllowedByClamp("no_slice"));
    EXPECT_TRUE(sliceViewAllowedByClamp("sometimes"));
    EXPECT_TRUE(sliceViewAllowedByClamp(""));
}

TEST(ServerClampTest, ListenHostRefusesNoSliceOnlyWithoutA3dBackend) {
    EXPECT_FALSE(listenHostAllowed("no_slice", false));
    EXPECT_TRUE(listenHostAllowed("no_slice", true));
    for (std::string_view const clamp : {"none", "y0"}) {
        EXPECT_TRUE(listenHostAllowed(clamp, false)) << clamp;
        EXPECT_TRUE(listenHostAllowed(clamp, true)) << clamp;
    }
}

}  // namespace
}  // namespace unbound
