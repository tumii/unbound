/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/hold_or_toggle.hpp"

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
    EXPECT_TRUE(updateHoldOrToggle(&key, true, true));
    EXPECT_TRUE(updateHoldOrToggle(&key, true, true));
    EXPECT_TRUE(updateHoldOrToggle(&key, false, true));
    EXPECT_TRUE(updateHoldOrToggle(&key, false, true));
    EXPECT_FALSE(updateHoldOrToggle(&key, true, true));
    EXPECT_FALSE(updateHoldOrToggle(&key, false, true));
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
    ASSERT_TRUE(updateHoldOrToggle(&key, true, false));
    // Still held, now toggle mode: no rising edge, so the stored active is kept.
    EXPECT_TRUE(updateHoldOrToggle(&key, true, true));
    // Release in toggle mode: kept.
    EXPECT_TRUE(updateHoldOrToggle(&key, false, true));
}

TEST(UpdateHoldOrToggleTest, SwitchingToHoldAppliesTheLevelOnTheNextUpdate) {
    HoldOrToggle key;
    ASSERT_TRUE(updateHoldOrToggle(&key, true, true));
    ASSERT_TRUE(updateHoldOrToggle(&key, false, true));
    // Hold mode with the key up: active follows the level.
    EXPECT_FALSE(updateHoldOrToggle(&key, false, false));
}

// --- updateLaserKey ---

TEST(UpdateLaserKeyTest, WithASmallerWeaponCurrentItIsTheHoldOrToggleKey) {
    for (bool const toggle : {false, true}) {
        HoldOrToggle a;
        HoldOrToggle b;
        for (bool const level : {true, true, false, true, false, false}) {
            EXPECT_EQ(updateLaserKey(&a, level, toggle, false),
                      updateHoldOrToggle(&b, level, toggle))
                << "toggle " << toggle;
            EXPECT_EQ(a.active, b.active);
            EXPECT_EQ(a.previous_level, b.previous_level);
        }
    }
}

TEST(UpdateLaserKeyTest, WithTheLargeCarrierCurrentTheRawLevelPassesInBothModes) {
    for (bool const toggle : {false, true}) {
        HoldOrToggle key;
        for (bool const level : {true, true, false, true, false}) {
            EXPECT_EQ(updateLaserKey(&key, level, toggle, true), level) << "toggle " << toggle;
            EXPECT_EQ(key.previous_level, level);
        }
    }
}

TEST(UpdateLaserKeyTest, TheLargeCarrierKeepsTheSmallWeaponsToggledStateForLater) {
    HoldOrToggle key;
    ASSERT_TRUE(updateLaserKey(&key, true, true, false));
    ASSERT_TRUE(updateLaserKey(&key, false, true, false));
    // Large weapon current: presses pass raw and leave the small laser's toggle alone.
    (void)updateLaserKey(&key, true, true, true);
    (void)updateLaserKey(&key, false, true, true);
    EXPECT_TRUE(key.active);
    // Back on the small weapon with the key up: still on.
    EXPECT_TRUE(updateLaserKey(&key, false, true, false));
}

}  // namespace
}  // namespace unbound::app
