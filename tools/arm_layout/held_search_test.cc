/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// layout_search.hpp's steady search on the light suit and its baked joint-limit table:
// searchSteadyIntervals gives one interval per steadied gun that holds level aim fully and clears
// the left arm, the intervals pasted in k_steady_pitch_intervals. Never pins a searched value.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/held_arm_model.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "tools/arm_layout/layout_search.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/modelling/suit/hold_table.hpp"
#include "unbound/modelling/suit/steady_pitch.hpp"

namespace unbound::tools {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr suit::SuitType k_light = suit::SuitType::k_light;

JointLimitTable const& bakedLight() {
    static std::optional<JointLimitTable> const k_table = [] {
        std::ifstream in("src/unbound/animation/joint_limits_light.jlt", std::ios::binary);
        EXPECT_TRUE(in.good());
        std::vector<char> chars((std::istreambuf_iterator<char>(in)),
                                std::istreambuf_iterator<char>());
        std::vector<std::byte> bytes(chars.size());
        std::memcpy(bytes.data(), chars.data(), chars.size());
        return parseJointLimitTable(std::span<std::byte const>(bytes));
    }();
    EXPECT_TRUE(k_table.has_value());
    return *k_table;
}

bool onLayoutPitch(int deg) {
    return std::find(k_arm_layout_pitches.begin(), k_arm_layout_pitches.end(), deg) !=
           k_arm_layout_pitches.end();
}

class LightSteadySearchTest : public ::testing::Test {
   protected:
    static void SetUpTestSuite() {
        result = new std::vector<SteadyPitchEntry>(searchSteadyIntervals(k_light, bakedLight()));
    }
    static void TearDownTestSuite() {
        delete result;
        result = nullptr;
    }
    static std::vector<SteadyPitchEntry>* result;
};

std::vector<SteadyPitchEntry>* LightSteadySearchTest::result = nullptr;

TEST_F(LightSteadySearchTest, OneEntryPerSteadiedGunAscending) {
    std::vector<weapon::WeaponType> guns;
    for (HeldArmCase const& c : heldCases(k_light, HeldCaseSet::k_full)) {
        if (c.carrier != weapon::WeaponCategoryType::k_side_arm &&
            c.carrier != weapon::WeaponCategoryType::k_small &&
            c.carrier != weapon::WeaponCategoryType::k_medium) {
            continue;
        }
        if (std::find(guns.begin(), guns.end(), c.weapon) == guns.end()) guns.push_back(c.weapon);
    }
    std::sort(guns.begin(), guns.end());
    ASSERT_EQ(result->size(), guns.size());
    for (std::size_t i = 0; i < guns.size(); ++i) {
        EXPECT_EQ((*result)[i].suit, k_light);
        EXPECT_EQ((*result)[i].weapon, guns[i]);
    }
}

// A non-empty interval runs between layout pitches, contains level aim and steadies fully
// there; an empty one is k_no_steady_pitch.
TEST_F(LightSteadySearchTest, EveryIntervalHoldsLevelAimFullyOrIsEmpty) {
    for (SteadyPitchEntry const& e : *result) {
        if (e.interval.min_deg > e.interval.max_deg) {
            EXPECT_EQ(e.interval, k_no_steady_pitch) << weapon::name(e.weapon);
            continue;
        }
        EXPECT_TRUE(onLayoutPitch(e.interval.min_deg)) << weapon::name(e.weapon);
        EXPECT_TRUE(onLayoutPitch(e.interval.max_deg)) << weapon::name(e.weapon);
        EXPECT_LE(e.interval.min_deg, 0);
        EXPECT_GE(e.interval.max_deg, 0);
        EXPECT_EQ(steadyPitchWeight(e.interval, 0.0), 1.0) << weapon::name(e.weapon);
    }
}

TEST_F(LightSteadySearchTest, TheLeftHandHasNoViolationWithTheResult) {
    HeldArmReport const report =
        heldArmReportFor(bakedLight(), k_light, HeldCaseSet::k_full,
                         k_hold_curves[static_cast<std::size_t>(k_light)], *result);
    for (HeldArmViolation const& v : report.violations) {
        EXPECT_NE(v.arm, BodySide::k_left)
            << weapon::name(v.where.weapon) << " " << v.where.driven.label;
    }
}

// steady_pitch.hpp: the table holds the search's output for the light suit.
TEST_F(LightSteadySearchTest, IsWhatTheTableHolds) {
    for (SteadyPitchEntry const& e : *result) {
        EXPECT_EQ(steadyPitchInterval(k_light, e.weapon), e.interval) << weapon::name(e.weapon);
    }
}

}  // namespace
}  // namespace unbound::tools
