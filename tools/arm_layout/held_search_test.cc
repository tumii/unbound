// layout_search.hpp's held-arm searches on the light suit and its baked joint-limit table:
// rightHandViolations is the right-arm count of the report without steadying; searchSteadyIntervals
// gives one interval per steadied gun that holds level aim fully and clears the left arm, the
// intervals pasted in k_steady_pitch_intervals; searchHeldMounts is deterministic, admissible,
// never further right than the row and never worse than its start. Never pins a searched value.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <tuple>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/held_arm_model.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "src/unbound/core/units.hpp"
#include "tools/arm_layout/layout_search.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/steady_pitch.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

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

I64 mmOf(MilliMeterI32 v) { return v.numerical_value_in(mm); }

I64 l1(FrameOffsetMm a, FrameOffsetMm b) {
    return std::llabs(mmOf(a.right - b.right)) + std::llabs(mmOf(a.forward - b.forward)) +
           std::llabs(mmOf(a.up - b.up));
}

FrameOffsetMm rowHand() { return firingOffset(k_light, FiringMount::k_hand); }
FrameOffsetMm rowSidearm() { return firingOffset(k_light, FiringMount::k_sidearm); }

bool onLayoutPitch(int deg) {
    return std::find(k_arm_layout_pitches.begin(), k_arm_layout_pitches.end(), deg) !=
           k_arm_layout_pitches.end();
}

TEST(RightHandViolationsTest, IsTheRightArmCountOfTheReportWithoutSteadying) {
    for (auto const& [hand, sidearm] :
         {std::make_pair(rowHand(), rowSidearm()),
          std::make_pair(
              FrameOffsetMm{
                  .right = -rowHand().right, .forward = rowHand().forward, .up = rowHand().up},
              FrameOffsetMm{.right = -rowSidearm().right,
                            .forward = rowSidearm().forward,
                            .up = rowSidearm().up})}) {
        HeldArmReport const report =
            heldArmReportFor(bakedLight(), k_light, HeldCaseSet::k_full, hand, sidearm, {});
        auto const right = static_cast<std::size_t>(
            std::count_if(report.violations.begin(), report.violations.end(),
                          [](HeldArmViolation const& v) { return v.arm == BodySide::k_right; }));
        EXPECT_EQ(rightHandViolations(bakedLight(), k_light, hand, sidearm), right);
    }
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
        if (c.carrier != weapon::WeaponCategoryType::k_small &&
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

// DD-7: a non-empty interval runs between layout pitches, contains level aim and steadies fully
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
    HeldArmReport const report = heldArmReportFor(bakedLight(), k_light, HeldCaseSet::k_full,
                                                  rowHand(), rowSidearm(), *result);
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

std::tuple<std::size_t, I64, I64> objective(JointLimitTable const& table, FrameOffsetMm hand,
                                            FrameOffsetMm sidearm) {
    std::size_t const count =
        handMountViolations(k_light, suitGeometry(k_light).body_proportions, hand, sidearm).size() +
        rightHandViolations(table, k_light, hand, sidearm);
    return {count, mmOf(hand.right) + mmOf(sidearm.right),
            l1(hand, rowHand()) + l1(sidearm, rowSidearm())};
}

class LightHeldMountSearchTest : public ::testing::Test {
   protected:
    static void SetUpTestSuite() {
        result = new HeldMountSearchResult(searchHeldMounts(k_light, bakedLight()));
    }
    static void TearDownTestSuite() {
        delete result;
        result = nullptr;
    }
    static HeldMountSearchResult* result;
};

HeldMountSearchResult* LightHeldMountSearchTest::result = nullptr;

TEST_F(LightHeldMountSearchTest, IsDeterministic) {
    HeldMountSearchResult const again = searchHeldMounts(k_light, bakedLight());
    EXPECT_EQ(again.hand, result->hand);
    EXPECT_EQ(again.sidearm, result->sidearm);
    EXPECT_EQ(again.mount_violations, result->mount_violations);
    EXPECT_EQ(again.held_violations, result->held_violations);
    EXPECT_EQ(again.distance, result->distance);
}

TEST_F(LightHeldMountSearchTest, CountsAndDistanceAreTheRecountsOnTheResult) {
    FrameOffsetMm const hand = result->hand;
    FrameOffsetMm const sidearm = result->sidearm;
    EXPECT_EQ(
        result->mount_violations,
        handMountViolations(k_light, suitGeometry(k_light).body_proportions, hand, sidearm).size());
    EXPECT_EQ(result->held_violations, rightHandViolations(bakedLight(), k_light, hand, sidearm));
    EXPECT_EQ(result->distance, l1(hand, rowHand()) + l1(sidearm, rowSidearm()));
}

// Admissible, never further right than the row (DD-4), and never worse than the row's pair
// (count, then the smaller right offsets, then the distance from the row).
TEST_F(LightHeldMountSearchTest, ResultIsAdmissibleNoFurtherRightAndNoWorseThanTheRow) {
    FrameOffsetMm const hand = result->hand;
    FrameOffsetMm const sidearm = result->sidearm;
    I64 const radius = mmOf(suit::describe(k_light).radius);
    EXPECT_GT(mmOf(hand.right), 0);
    EXPECT_LT(mmOf(hand.up), 0);
    EXPECT_GT(mmOf(hand.forward), 0);
    EXPECT_LT(std::llabs(mmOf(hand.right)), radius);
    EXPECT_GT(mmOf(sidearm.right), 0);
    EXPECT_LT(mmOf(sidearm.up), 0);
    EXPECT_GT(mmOf(sidearm.forward), mmOf(hand.forward));
    EXPECT_LT(std::llabs(mmOf(sidearm.right)), radius);
    EXPECT_LE(mmOf(hand.right), mmOf(rowHand().right));
    EXPECT_LE(mmOf(sidearm.right), mmOf(rowSidearm().right));
    // Every move is a multiple of 5 mm from the row.
    for (I64 const d :
         {mmOf(hand.right - rowHand().right), mmOf(hand.forward - rowHand().forward),
          mmOf(hand.up - rowHand().up), mmOf(sidearm.right - rowSidearm().right),
          mmOf(sidearm.forward - rowSidearm().forward), mmOf(sidearm.up - rowSidearm().up)}) {
        EXPECT_EQ(d % 5, 0);
    }
    EXPECT_LE(objective(bakedLight(), hand, sidearm),
              objective(bakedLight(), rowHand(), rowSidearm()));
}

}  // namespace
}  // namespace unbound::tools
