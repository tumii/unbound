#include "src/unbound/app/hold_or_toggle.hpp"

#include <gtest/gtest.h>

namespace unbound::app {
namespace {

TEST(UpdateHoldOrToggleTest, HoldModeFollowsTheLevel) {
    HoldOrToggle key;
    EXPECT_FALSE(updateHoldOrToggle(&key, false, false));
    EXPECT_TRUE(updateHoldOrToggle(&key, true, false));
    EXPECT_TRUE(updateHoldOrToggle(&key, true, false));
    EXPECT_FALSE(updateHoldOrToggle(&key, false, false));
    EXPECT_FALSE(key.active);
}

TEST(UpdateHoldOrToggleTest, ToggleModeFlipsOnTheRisingEdgeOnly) {
    HoldOrToggle key;
    EXPECT_TRUE(updateHoldOrToggle(&key, true, true));    // press: on
    EXPECT_TRUE(updateHoldOrToggle(&key, true, true));    // still held: kept
    EXPECT_TRUE(updateHoldOrToggle(&key, false, true));   // release: kept
    EXPECT_TRUE(updateHoldOrToggle(&key, false, true));   // released: kept
    EXPECT_FALSE(updateHoldOrToggle(&key, true, true));   // next press: off
    EXPECT_FALSE(updateHoldOrToggle(&key, false, true));  // release: kept off
    EXPECT_FALSE(key.active);
}

TEST(UpdateHoldOrToggleTest, PreviousLevelIsTheLastLevelInBothModes) {
    HoldOrToggle key;
    (void)updateHoldOrToggle(&key, true, false);
    EXPECT_TRUE(key.previous_level);
    (void)updateHoldOrToggle(&key, false, true);
    EXPECT_FALSE(key.previous_level);
}

TEST(UpdateHoldOrToggleTest, SwitchingToToggleMidHoldKeepsActiveWithoutAnEdge) {
    HoldOrToggle key;
    ASSERT_TRUE(updateHoldOrToggle(&key, true, false));  // held in hold mode
    // Still held, now toggle mode: no rising edge, so the stored active is kept.
    EXPECT_TRUE(updateHoldOrToggle(&key, true, true));
    // Release in toggle mode: kept.
    EXPECT_TRUE(updateHoldOrToggle(&key, false, true));
}

TEST(UpdateHoldOrToggleTest, SwitchingToHoldAppliesTheLevelOnTheNextUpdate) {
    HoldOrToggle key;
    ASSERT_TRUE(updateHoldOrToggle(&key, true, true));
    ASSERT_TRUE(updateHoldOrToggle(&key, false, true));  // toggled on, key up
    // Hold mode with the key up: active follows the level.
    EXPECT_FALSE(updateHoldOrToggle(&key, false, false));
}

}  // namespace
}  // namespace unbound::app
