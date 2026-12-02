/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// layout_search.hpp's support search on every suit and its baked joint-limit table: the entries
// searchSteadyIntervals gives for the guns of the side-arm carrier are the rows
// k_steady_pitch_intervals holds for them (no row, k_no_steady_pitch, when the search finds no
// support pitch). Never pins a searched value.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/animation/held_arm_model.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "tools/arm_layout/layout_search.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/modelling/suit/steady_pitch.hpp"

namespace unbound::tools {
namespace {

JointLimitTable baked(suit::SuitType suit) {
    std::ifstream in("src/unbound/animation/joint_limits_" + std::string(suit::name(suit)) + ".jlt",
                     std::ios::binary);
    EXPECT_TRUE(in.good()) << suit::name(suit);
    std::vector<char> chars((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::vector<std::byte> bytes(chars.size());
    std::memcpy(bytes.data(), chars.data(), chars.size());
    std::optional<JointLimitTable> const table =
        parseJointLimitTable(std::span<std::byte const>(bytes));
    EXPECT_TRUE(table.has_value()) << suit::name(suit);
    return *table;
}

// Every side arm the suit's side-arm carrier holds in heldCases has a search entry equal to the
// table's interval for it.
void expectSideArmRowsAreTheSearchs(suit::SuitType suit) {
    std::vector<SteadyPitchEntry> const result = searchSteadyIntervals(suit, baked(suit));
    int side_arms = 0;
    for (HeldArmCase const& c : heldCases(suit, HeldCaseSet::k_full)) {
        if (c.carrier != weapon::WeaponCategoryType::k_side_arm) continue;
        bool found = false;
        for (SteadyPitchEntry const& e : result) {
            if (e.weapon != c.weapon) continue;
            found = true;
            EXPECT_EQ(e.suit, suit);
            EXPECT_EQ(steadyPitchInterval(suit, e.weapon), e.interval) << weapon::name(e.weapon);
        }
        EXPECT_TRUE(found) << weapon::name(c.weapon);
        ++side_arms;
    }
    EXPECT_GT(side_arms, 0);
}

TEST(SupportSearchTest, TheLightSideArmRowsAreWhatTheSearchPrints) {
    expectSideArmRowsAreTheSearchs(suit::SuitType::k_light);
}

TEST(SupportSearchTest, TheMediumSideArmRowsAreWhatTheSearchPrints) {
    expectSideArmRowsAreTheSearchs(suit::SuitType::k_medium);
}

TEST(SupportSearchTest, TheHeavySideArmRowsAreWhatTheSearchPrints) {
    expectSideArmRowsAreTheSearchs(suit::SuitType::k_heavy);
}

}  // namespace
}  // namespace unbound::tools
