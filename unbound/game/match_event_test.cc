/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/match_event.hpp"

#include <cstdint>

#include "gtest/gtest.h"
#include "unbound/common/weapon/weapon_type.hpp"

// match_event.hpp: the defaults and the k_kill detail sentinels' relations (never their values).
namespace unbound {
namespace {

TEST(MatchEventDataTest, ADefaultEventCarriesNoDistance) {
    EXPECT_EQ(MatchEventData{}.distance_mm, 0);
}

TEST(KillDetailSentinelTest, TheCraterSentinelIsAboveEveryWeaponByte) {
    // k_count sits after the last weapon, so every WeaponType byte is below it.
    EXPECT_GE(k_kill_detail_crater, static_cast<std::uint8_t>(weapon::WeaponType::k_count));
}

TEST(KillDetailSentinelTest, TheCraterSentinelDiffersFromTheOtherSentinels) {
    EXPECT_NE(k_kill_detail_crater, k_kill_detail_melee);
    EXPECT_NE(k_kill_detail_crater, k_kill_detail_environment);
    EXPECT_NE(k_kill_detail_crater, k_kill_detail_collision);
}

}  // namespace
}  // namespace unbound
