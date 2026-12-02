/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/player_role.hpp"

#include <gtest/gtest.h>

#include "unbound/game/game_mode.hpp"

namespace unbound {
namespace {

TEST(PlayerRoleTest, NameIsTheProseWordOfEachRole) {
    EXPECT_EQ(playerRoleName(PlayerRole::k_flex), "Flex");
    EXPECT_EQ(playerRoleName(PlayerRole::k_capper), "Capper");
    EXPECT_EQ(playerRoleName(PlayerRole::k_offense), "Offense");
    EXPECT_EQ(playerRoleName(PlayerRole::k_defense), "Defense");
    EXPECT_EQ(playerRoleName(PlayerRole::k_on_flag), "On Flag");
}

TEST(PlayerRoleTest, LabelIsThePickerButtonTextOfEachRole) {
    EXPECT_EQ(playerRoleLabel(PlayerRole::k_flex), "AUTO/FLEX");
    EXPECT_EQ(playerRoleLabel(PlayerRole::k_capper), "CAPPER");
    EXPECT_EQ(playerRoleLabel(PlayerRole::k_offense), "OFFENSE");
    EXPECT_EQ(playerRoleLabel(PlayerRole::k_defense), "DEFENSE");
    EXPECT_EQ(playerRoleLabel(PlayerRole::k_on_flag), "ON FLAG");
}

TEST(PlayerRoleTest, AbbreviationIsTheThreeLetterCellOfEachRole) {
    EXPECT_EQ(playerRoleAbbreviation(PlayerRole::k_flex), "FLX");
    EXPECT_EQ(playerRoleAbbreviation(PlayerRole::k_capper), "CAP");
    EXPECT_EQ(playerRoleAbbreviation(PlayerRole::k_offense), "OFF");
    EXPECT_EQ(playerRoleAbbreviation(PlayerRole::k_defense), "DEF");
    EXPECT_EQ(playerRoleAbbreviation(PlayerRole::k_on_flag), "FLG");
}

TEST(PlayerRoleTest, OnlyCtfHasRoles) {
    for (ModeKind const mode : k_all_mode_kinds) {
        EXPECT_EQ(modeHasRoles(mode), mode == ModeKind::k_ctf) << static_cast<int>(mode);
    }
}

}  // namespace
}  // namespace unbound
