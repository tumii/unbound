/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/agent_queries.hpp"

#include <gtest/gtest.h>

namespace unbound {
namespace {

TEST(AgentQueriesTest, CurrentWeaponIsTheLoadoutEntryOfTheCurrentSlot) {
    PlayerState s;
    s.spawn.loadout.weapons[0] = weapon::WeaponType::k_ball_launcher;
    s.spawn.loadout.weapons[1] = weapon::WeaponType::k_mortar;
    s.live.slots.current = 0;
    EXPECT_EQ(currentWeapon(s), weapon::WeaponType::k_ball_launcher);
    s.live.slots.current = 1;
    EXPECT_EQ(currentWeapon(s), weapon::WeaponType::k_mortar);
}

TEST(AgentQueriesTest, GrappleCordHiddenWhileIdle) {
    PlayerState s;
    s.live.grapple.remaining_ns = 1 * ns;
    EXPECT_FALSE(grappleCordVisible(s));
}

TEST(AgentQueriesTest, GrappleCordVisibleInEveryOtherPhase) {
    for (GrapplePhase const phase :
         {GrapplePhase::k_flying, GrapplePhase::k_attached, GrapplePhase::k_retracting}) {
        PlayerState s;
        s.live.grapple.phase = phase;
        EXPECT_TRUE(grappleCordVisible(s));
    }
}

TEST(AgentQueriesTest, OverchargedExactlyWhileRemainingIsPositive) {
    PlayerState s;
    EXPECT_FALSE(isOvercharged(s));
    s.live.vitals.overcharge_remaining_ns = 1 * ns;
    EXPECT_TRUE(isOvercharged(s));
    s.live.vitals.overcharge_remaining_ns = 0 * ns;
    EXPECT_FALSE(isOvercharged(s));
}

}  // namespace
}  // namespace unbound
