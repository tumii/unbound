/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/role_points.hpp"

#include <cstddef>
#include <cstdint>

#include "gtest/gtest.h"
#include "src/unbound/rules/speed_class.hpp"
#include "unbound/game/player_role.hpp"

// The role share rule, the grab multiplier and rolePointsMilli from the header. Expected points
// come from k_role_actions (the developer's table), never as literals; the share percentages and
// multipliers are the documented contract.
namespace unbound {
namespace {

using R = PlayerRole;

constexpr R k_roles[] = {R::k_flex, R::k_capper, R::k_offense, R::k_defense, R::k_on_flag};

RoleActionRow const& rowOf(RoleAction action) {
    return k_role_actions[static_cast<std::size_t>(action)];
}

// The expected share from the header's rule, written as a table: [holder][owner].
std::int64_t expectedShare(R holder, R owner) {
    constexpr std::int64_t k_table[5][5] = {
        //  flex capper offense defense on_flag   (owner)
        {100, 30, 30, 30, 30},  // flex holder
        {0, 100, 60, 0, 0},     // capper holder
        {0, 60, 100, 0, 0},     // offense holder
        {0, 0, 0, 100, 60},     // defense holder
        {0, 0, 0, 60, 100},     // on-flag holder
    };
    return k_table[static_cast<std::size_t>(holder)][static_cast<std::size_t>(owner)];
}

TEST(RoleSharePercentTest, AllTwentyFivePairsFollowTheShareRule) {
    for (R const holder : k_roles) {
        for (R const owner : k_roles) {
            EXPECT_EQ(roleSharePercent(holder, owner), expectedShare(holder, owner))
                << "holder " << static_cast<int>(holder) << " owner " << static_cast<int>(owner);
        }
    }
}

TEST(RoleSharePercentTest, TheOwnRoleEarnsInFull) {
    for (R const r : k_roles) EXPECT_EQ(roleSharePercent(r, r), 100);
}

TEST(RoleSharePercentTest, ThePartnerPairsShareSixtyBothWays) {
    EXPECT_EQ(roleSharePercent(R::k_capper, R::k_offense), 60);
    EXPECT_EQ(roleSharePercent(R::k_offense, R::k_capper), 60);
    EXPECT_EQ(roleSharePercent(R::k_defense, R::k_on_flag), 60);
    EXPECT_EQ(roleSharePercent(R::k_on_flag, R::k_defense), 60);
}

TEST(RoleSharePercentTest, AFlexOwnerRowPaysOnlyAFlexHolder) {
    EXPECT_EQ(roleSharePercent(R::k_flex, R::k_flex), 100);
    for (R const holder : {R::k_capper, R::k_offense, R::k_defense, R::k_on_flag}) {
        EXPECT_EQ(roleSharePercent(holder, R::k_flex), 0) << static_cast<int>(holder);
    }
}

TEST(RoleSharePercentTest, AnUnrelatedRoleEarnsNothing) {
    EXPECT_EQ(roleSharePercent(R::k_offense, R::k_defense), 0);
    EXPECT_EQ(roleSharePercent(R::k_capper, R::k_on_flag), 0);
    EXPECT_EQ(roleSharePercent(R::k_defense, R::k_capper), 0);
}

TEST(RoleSharePercentTest, TheTableHasNoFlexOwnedRow) {
    for (RoleActionRow const& row : k_role_actions) EXPECT_NE(row.owner, R::k_flex);
}

TEST(GrabSpeedMultiplierTest, EachClassHasItsMultiplier) {
    EXPECT_EQ(grabSpeedMultiplier(SpeedClass::k_still), 1);
    EXPECT_EQ(grabSpeedMultiplier(SpeedClass::k_slow), 1);
    EXPECT_EQ(grabSpeedMultiplier(SpeedClass::k_fast), 2);
    EXPECT_EQ(grabSpeedMultiplier(SpeedClass::k_very_fast), 3);
    EXPECT_EQ(grabSpeedMultiplier(SpeedClass::k_ludicrous), 4);
}

TEST(RolePointsMilliTest, TheOwnerEarnsTheRowTimesUnits) {
    for (std::size_t i = 0; i < k_role_actions.size(); ++i) {
        auto const action = static_cast<RoleAction>(i);
        EXPECT_EQ(rolePointsMilli(action, 3, rowOf(action).owner), rowOf(action).milli_per_unit * 3)
            << i;
    }
}

TEST(RolePointsMilliTest, APartnerEarnsSixtyPercent) {
    RoleAction const a = RoleAction::k_stand_grab;  // capper-owned
    ASSERT_EQ(rowOf(a).owner, R::k_capper);
    EXPECT_EQ(rolePointsMilli(a, 1, R::k_offense), rowOf(a).milli_per_unit * 60 / 100);
    RoleAction const d = RoleAction::k_kill_enemy_capper;  // defense-owned
    ASSERT_EQ(rowOf(d).owner, R::k_defense);
    EXPECT_EQ(rolePointsMilli(d, 1, R::k_on_flag), rowOf(d).milli_per_unit * 60 / 100);
}

TEST(RolePointsMilliTest, FlexEarnsThirtyPercent) {
    RoleAction const a = RoleAction::k_kill_near_enemy_flag;
    EXPECT_EQ(rolePointsMilli(a, 2, R::k_flex), rowOf(a).milli_per_unit * 2 * 30 / 100);
}

TEST(RolePointsMilliTest, AnUnrelatedRoleEarnsZero) {
    RoleAction const a = RoleAction::k_kill_enemy_offense;  // defense-owned
    ASSERT_EQ(rowOf(a).owner, R::k_defense);
    EXPECT_EQ(rolePointsMilli(a, 5, R::k_offense), 0);
    EXPECT_EQ(rolePointsMilli(a, 5, R::k_capper), 0);
}

TEST(RolePointsMilliTest, ZeroUnitsEarnZero) {
    for (std::size_t i = 0; i < k_role_actions.size(); ++i) {
        for (R const holder : k_roles) {
            EXPECT_EQ(rolePointsMilli(static_cast<RoleAction>(i), 0, holder), 0) << i;
        }
    }
}

TEST(RolePointsMilliTest, ADamageRowWithAnOddAmountStaysExactForEveryShare) {
    for (RoleAction const a :
         {RoleAction::k_damage_near_enemy_flag, RoleAction::k_damage_near_own_flag}) {
        std::int64_t const per = rowOf(a).milli_per_unit;
        for (R const holder : k_roles) {
            std::int64_t const share = roleSharePercent(holder, rowOf(a).owner);
            std::int64_t const got = rolePointsMilli(a, 37, holder);
            EXPECT_EQ(got * 100, per * 37 * share) << static_cast<int>(holder);
        }
    }
}

TEST(RolePointsMilliTest, IsLinearInUnits) {
    for (std::size_t i = 0; i < k_role_actions.size(); ++i) {
        auto const a = static_cast<RoleAction>(i);
        for (R const holder : k_roles) {
            EXPECT_EQ(rolePointsMilli(a, 7, holder),
                      rolePointsMilli(a, 3, holder) + rolePointsMilli(a, 4, holder))
                << i;
        }
    }
}

}  // namespace
}  // namespace unbound
