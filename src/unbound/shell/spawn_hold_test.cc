/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/spawn_hold.hpp"

#include <gtest/gtest.h>

#include "unbound/common/units.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

TEST(SpawnHoldFromDelayTest, ZeroDelayGivesNoHold) {
    EXPECT_QUANTITY_EQ(0 * ns, spawnHoldFromDelay(0.0));
}

TEST(SpawnHoldFromDelayTest, NegativeDelayGivesNoHold) {
    EXPECT_QUANTITY_EQ(0 * ns, spawnHoldFromDelay(-2.5));
}

TEST(SpawnHoldFromDelayTest, PositiveDelayConvertsSecondsToNanoseconds) {
    EXPECT_QUANTITY_EQ(1'500'000'000 * ns, spawnHoldFromDelay(1.5));
}

TEST(SpawnHoldFromDelayTest, SubNanosecondDelayRoundsToNearest) {
    EXPECT_QUANTITY_EQ(1 * ns, spawnHoldFromDelay(0.6e-9));
    EXPECT_QUANTITY_EQ(0 * ns, spawnHoldFromDelay(0.4e-9));
}

// 0.0049 is deliberately not a tick multiple: the rounding to nanoseconds happens here, never a
// floor to the nearest 10ms tick (that floor is step()'s job, not this function's).
TEST(SpawnHoldFromDelayTest, SubTickDelayRoundsToTheNanosecondNotTheTick) {
    EXPECT_EQ(spawnHoldFromDelay(0.0049), 4'900'000 * ns);
}

TEST(SpawnHoldFromDelayTest, LongerDelayGivesLongerHold) {
    EXPECT_GT(spawnHoldFromDelay(3.0), spawnHoldFromDelay(2.0));
}

}  // namespace
}  // namespace unbound
