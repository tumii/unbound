/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/shootout_line.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "unbound/game/game_mode.hpp"

namespace unbound::ui {
namespace {

using Lines = std::array<std::vector<std::uint64_t>, k_max_teams + 1>;

// -- shootoutLinePosition ---------------------------------------------------

TEST(ShootoutLinePositionTest, FrontOfTheLineIsOne) {
    Lines lines{};
    lines[1] = {11, 12, 13};
    EXPECT_EQ(shootoutLinePosition(lines, 1, 11), 1);
}

TEST(ShootoutLinePositionTest, ThirdInTheLineIsThree) {
    Lines lines{};
    lines[1] = {11, 12, 13};
    EXPECT_EQ(shootoutLinePosition(lines, 1, 13), 3);
}

TEST(ShootoutLinePositionTest, AbsentIdIsZero) {
    Lines lines{};
    lines[1] = {11, 12, 13};
    EXPECT_EQ(shootoutLinePosition(lines, 1, 99), 0);
}

TEST(ShootoutLinePositionTest, IdInAnotherTeamsLineIsZero) {
    Lines lines{};
    lines[2] = {11};
    EXPECT_EQ(shootoutLinePosition(lines, 1, 11), 0);
}

TEST(ShootoutLinePositionTest, EmptyLineIsZero) {
    Lines const lines{};
    EXPECT_EQ(shootoutLinePosition(lines, 1, 11), 0);
}

TEST(ShootoutLinePositionTest, TeamZeroWithEmptyIndexZeroIsZero) {
    Lines lines{};
    lines[1] = {0, 11};
    EXPECT_EQ(shootoutLinePosition(lines, 0, 0), 0);
    EXPECT_EQ(shootoutLinePosition(lines, 0, 11), 0);
}

TEST(ShootoutLinePositionTest, TeamAboveMaxTeamsIsZero) {
    Lines lines{};
    for (auto& line : lines) line = {11};
    EXPECT_EQ(shootoutLinePosition(lines, static_cast<std::uint8_t>(k_max_teams + 1), 11), 0);
    EXPECT_EQ(shootoutLinePosition(lines, std::uint8_t{255}, 11), 0);
}

TEST(ShootoutLinePositionTest, HighestTeamIsStillLookedUp) {
    Lines lines{};
    lines[k_max_teams] = {11, 12};
    EXPECT_EQ(shootoutLinePosition(lines, k_max_teams, 12), 2);
}

TEST(ShootoutLinePositionTest, AgentIdZeroAtTheFrontIsOne) {
    Lines lines{};
    lines[2] = {0, 5};
    EXPECT_EQ(shootoutLinePosition(lines, 2, 0), 1);
}

// -- shootoutLineText -------------------------------------------------------

TEST(ShootoutLineTextTest, EmptyNamesGiveADash) {
    std::vector<std::string> const names;
    EXPECT_EQ(shootoutLineText("CORE", names), "CORE: -");
}

TEST(ShootoutLineTextTest, OneNameHasNoSeparatorOrSuffix) {
    std::vector<std::string> const names{"Ann"};
    EXPECT_EQ(shootoutLineText("CORE", names), "CORE: Ann");
}

TEST(ShootoutLineTextTest, TwoNamesJoinWithAnArrow) {
    std::vector<std::string> const names{"Ann", "Bob"};
    EXPECT_EQ(shootoutLineText("CORE", names), "CORE: Ann > Bob");
}

TEST(ShootoutLineTextTest, ThreeNamesJoinWithoutSuffix) {
    std::vector<std::string> const names{"a", "b", "c"};
    EXPECT_EQ(shootoutLineText("DEEP", names), "DEEP: a > b > c");
}

TEST(ShootoutLineTextTest, OneNameBeyondTheShownCountIsSummarised) {
    std::vector<std::string> const names{"a", "b", "c", "d"};
    EXPECT_EQ(shootoutLineText("DEEP", names), "DEEP: a > b > c +1");
}

TEST(ShootoutLineTextTest, SevenNamesSummariseTheRest) {
    std::vector<std::string> const names{"a", "b", "c", "d", "e", "f", "g"};
    EXPECT_EQ(shootoutLineText("DEEP", names), "DEEP: a > b > c +4");
}

TEST(ShootoutLineTextTest, NamesWithSpacesAreKeptAsGiven) {
    std::vector<std::string> const names{"Ann Lee", " Bob "};
    EXPECT_EQ(shootoutLineText("CORE", names), "CORE: Ann Lee >  Bob ");
}

}  // namespace
}  // namespace unbound::ui
