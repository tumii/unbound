/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// layout_search.hpp's support and steady search on the suits' baked joint-limit tables: the
// entries searchSteadyIntervals gives are the rows k_steady_pitch_intervals holds for them (no
// row, k_no_steady_pitch, when the search finds no support or steady pitch), on the medium and
// heavy side arms and, as the table guard, on every gun of every suit; and every non-empty row
// holds from -30 to 30 degrees. Never pins a searched value.

#include <gtest/gtest.h>

#include <algorithm>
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

TEST(SupportSearchTest, TheMediumSideArmRowsAreWhatTheSearchPrints) {
    expectSideArmRowsAreTheSearchs(suit::SuitType::k_medium);
}

TEST(SupportSearchTest, TheHeavySideArmRowsAreWhatTheSearchPrints) {
    expectSideArmRowsAreTheSearchs(suit::SuitType::k_heavy);
}

// The table guard: for every suit, every entry of the search (every gun, every carrier) is the
// table's interval for it, and every table row of the suit is a gun the search lists.
TEST(SupportSearchTest, EverySuitsRowsAreWhatTheSearchPrints) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::vector<SteadyPitchEntry> const result = searchSteadyIntervals(suit, baked(suit));
        EXPECT_FALSE(result.empty()) << suit::name(suit);
        for (SteadyPitchEntry const& e : result) {
            EXPECT_EQ(e.suit, suit);
            EXPECT_EQ(steadyPitchInterval(suit, e.weapon), e.interval)
                << suit::name(suit) << " " << weapon::name(e.weapon);
        }
        for (SteadyPitchEntry const& row : k_steady_pitch_intervals) {
            if (row.suit != suit) continue;
            EXPECT_TRUE(std::ranges::any_of(
                result, [&](SteadyPitchEntry const& e) { return e.weapon == row.weapon; }))
                << suit::name(suit) << " " << weapon::name(row.weapon);
        }
    }
}

// steady_pitch.hpp: every non-empty interval contains [-30, 30].
TEST(SupportSearchTest, EveryNonEmptyRowHoldsFromMinusThirtyToThirty) {
    for (SteadyPitchEntry const& row : k_steady_pitch_intervals) {
        if (row.interval.min_deg > row.interval.max_deg) continue;
        EXPECT_LE(row.interval.min_deg, -30)
            << suit::name(row.suit) << " " << weapon::name(row.weapon);
        EXPECT_GE(row.interval.max_deg, 30)
            << suit::name(row.suit) << " " << weapon::name(row.weapon);
    }
}

// steady_pitch.hpp: the heavy holds its impaler S, imploder S and grenade launcher S one-handed.
TEST(SupportSearchTest, TheHeavyHoldsItsThreeSmallGunsOneHanded) {
    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_impaler_s, weapon::WeaponType::k_imploder_s,
          weapon::WeaponType::k_grenade_launcher_s}) {
        EXPECT_EQ(steadyPitchInterval(suit::SuitType::k_heavy, w), k_no_steady_pitch)
            << weapon::name(w);
    }
}

}  // namespace
}  // namespace unbound::tools
