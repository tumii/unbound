/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/wire_time.hpp"

#include <cstdint>
#include <limits>

#include "gtest/gtest.h"

namespace unbound {
namespace {

TEST(WireTimeTest, TheRangeIsZeroToTwoToTheSixtyTwoInclusive) {
    constexpr std::int64_t k_top = std::int64_t{1} << 62;
    EXPECT_EQ(k_max_wire_time_ns, k_top);
    EXPECT_TRUE(isWireTime(0));
    EXPECT_TRUE(isWireTime(k_top));
    EXPECT_FALSE(isWireTime(-1));
    EXPECT_FALSE(isWireTime(k_top + 1));
    EXPECT_FALSE(isWireTime(std::numeric_limits<std::int64_t>::min()));
    EXPECT_FALSE(isWireTime(std::numeric_limits<std::int64_t>::max()));
}

}  // namespace
}  // namespace unbound
