#include "unbound/modelling/suit/suit_geometry.hpp"

#include <gtest/gtest.h>

#include <span>

#include "unbound/common/suit/suits.hpp"

namespace unbound {
namespace {

int sumFlames(std::span<ThrusterGeometry const> thrusters) {
    int total = 0;
    for (ThrusterGeometry const& thruster : thrusters) total += thruster.flames;
    return total;
}

TEST(SuitThrustersTest, CountsMatchTheDocumentedTable) {
    EXPECT_EQ(suitThrusters(suit::SuitType::k_light).size(), 3u);
    EXPECT_EQ(suitThrusters(suit::SuitType::k_medium).size(), 5u);
    EXPECT_EQ(suitThrusters(suit::SuitType::k_heavy).size(), 5u);
}

static_assert(suitThrusters(suit::SuitType::k_heavy).size() == 5, "TablesAreConstexpr");

TEST(SuitThrustersTest, FlameSumIsTwiceEachSuitsOwnThrusterCount) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        EXPECT_EQ(sumFlames(suitThrusters(suit)), 2 * suit::describe(suit).thruster_count)
            << suit::name(suit);
    }
}

TEST(SuitThrustersTest, FirstEntryIsAlwaysTheBackThruster) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::span<ThrusterGeometry const> const thrusters = suitThrusters(suit);
        ASSERT_FALSE(thrusters.empty());
        EXPECT_EQ(thrusters.front().side, ThrusterSide::k_none);
    }
}

TEST(IdleMountTest, IdleMountMatchesTheMountsTable) {
    EXPECT_EQ(idleMount(weapon::WeaponCategoryType::k_melee), IdleMount::k_left_side);
    EXPECT_EQ(idleMount(weapon::WeaponCategoryType::k_side_arm), IdleMount::k_right_side);
    EXPECT_EQ(idleMount(weapon::WeaponCategoryType::k_small), IdleMount::k_back);
    EXPECT_EQ(idleMount(weapon::WeaponCategoryType::k_medium), IdleMount::k_back);
    EXPECT_EQ(idleMount(weapon::WeaponCategoryType::k_large), IdleMount::k_left_shoulder_stowed);
}

}  // namespace
}  // namespace unbound
