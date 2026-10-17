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

TEST(AgentQueriesTest, GrappleCordHiddenWhenDetachedAndNoMissLine) {
    PlayerState const s;
    EXPECT_FALSE(grappleCordVisible(s));
}

TEST(AgentQueriesTest, GrappleCordVisibleWhileAttached) {
    for (GrappleTargetKind kind :
         {GrappleTargetKind::k_world, GrappleTargetKind::k_agent, GrappleTargetKind::k_flag}) {
        PlayerState s;
        s.live.grapple.target = kind;
        EXPECT_TRUE(grappleCordVisible(s));
    }
}

TEST(AgentQueriesTest, GrappleCordVisibleWhileMissLineRemains) {
    PlayerState s;
    s.live.grapple.remaining_ns = 1 * ns;
    EXPECT_TRUE(grappleCordVisible(s));
    s.live.grapple.remaining_ns = 0 * ns;
    EXPECT_FALSE(grappleCordVisible(s));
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
