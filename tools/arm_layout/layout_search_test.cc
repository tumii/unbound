// layout_search.hpp (PLAN-utility-arm-layout Design §5): firingScore and hangScore against their
// documented formulas on hand-made layouts, and the light search run: deterministic, its counts
// the recounts of the predicates on its result, admissible, and no worse than the row it starts
// from. Never pins a searched value.

#include "tools/arm_layout/layout_search.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/core/units.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound::tools {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr suit::SuitType k_light = suit::SuitType::k_light;

I64 mmOf(MilliMeterI32 v) { return v.numerical_value_in(mm); }

I64 l1(FrameOffsetMm a, FrameOffsetMm b) {
    return std::llabs(mmOf(a.right - b.right)) + std::llabs(mmOf(a.forward - b.forward)) +
           std::llabs(mmOf(a.up - b.up));
}

I64 expectedFiringScore(suit::SuitType type, ArmLayout const& layout) {
    I64 const arm = mmOf(layout.body.upper_arm_length) + mmOf(layout.body.forearm_length);
    return (4 * std::llabs((2 * mmOf(layout.segment_length)) - arm)) +
           (2 * l1(layout.right_shoulder, firingOffset(type, FiringMount::k_right_shoulder)));
}

TEST(FiringScoreTest, IsTheDocumentedFormulaOnHandMadeLayouts) {
    for (suit::SuitType const type :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        ArmLayout layout = suitArmLayout(type);
        EXPECT_EQ(firingScore(type, layout), expectedFiringScore(type, layout));
        layout.segment_length = 170 * mm;
        layout.right_shoulder.right = layout.right_shoulder.right + 35 * mm;
        layout.right_shoulder.up = layout.right_shoulder.up - 15 * mm;
        EXPECT_EQ(firingScore(type, layout), expectedFiringScore(type, layout));
        layout.segment_length = 440 * mm;
        layout.right_shoulder.forward = layout.right_shoulder.forward + 120 * mm;
        EXPECT_EQ(firingScore(type, layout), expectedFiringScore(type, layout));
    }
}

TEST(FiringScoreTest, AnOffsetMoveCostsTwiceItsSizeAndALengthMoveEightTimes) {
    ArmLayout base = suitArmLayout(k_light);
    I64 const arm = mmOf(base.body.upper_arm_length) + mmOf(base.body.forearm_length);
    // A length well below half the arm, so 2 l stays below the arm length after the move.
    base.segment_length = MilliMeterI32{(arm / 2 - 60) * mm};
    I64 const s0 = firingScore(k_light, base);
    for (I32 const delta : {-40, -5, 10, 40}) {
        ArmLayout moved = base;
        moved.right_shoulder.forward = moved.right_shoulder.forward + delta * mm;
        EXPECT_EQ(std::llabs(firingScore(k_light, moved) - s0), 2 * std::llabs(delta)) << delta;
        ArmLayout longer = base;
        longer.segment_length = longer.segment_length + delta * mm;
        ASSERT_LT(2 * mmOf(longer.segment_length), arm);
        EXPECT_EQ(std::llabs(firingScore(k_light, longer) - s0), 8 * std::llabs(delta)) << delta;
    }
}

double expectedHangScore(suit::SuitType type, ArmLayout const& layout) {
    BodyLandmarks const land = bodyLandmarks(layout.body);
    double const height = static_cast<double>(suit::describe(type).height.numerical_value_in(mm));
    double sum = 0.0;
    for (double const side : {1.0, -1.0}) {
        for (weapon::WeaponType const w : armGunSet(type, side)) {
            WeaponBoxPose const box = armLayoutHang(layout, type, w, side).gun;
            double top = -std::numeric_limits<double>::infinity();
            double bottom = std::numeric_limits<double>::infinity();
            double rear = std::numeric_limits<double>::infinity();
            for (double const a : {-1.0, 1.0}) {
                for (double const b : {-1.0, 1.0}) {
                    for (double const c : {-1.0, 1.0}) {
                        Vec3<Length> const p = box.center + box.right * (box.half_extents.x * a) +
                                               box.up * (box.half_extents.y * b) +
                                               box.forward * (box.half_extents.z * c);
                        top = std::max(top, p.z.numerical_value_in(mm));
                        bottom = std::min(bottom, p.z.numerical_value_in(mm));
                        rear = std::min(rear, p.y.numerical_value_in(mm));
                    }
                }
            }
            sum += std::max(0.0, top - static_cast<double>(mmOf(land.backpack_top))) +
                   (2.0 * std::max(0.0, top - height)) +
                   std::max(0.0, static_cast<double>(mmOf(land.backpack_bottom)) - bottom) +
                   (static_cast<double>(mmOf(land.backpack_rear)) - rear);
        }
    }
    return sum;
}

TEST(HangScoreTest, IsTheDocumentedFormulaOnHandMadeLayouts) {
    for (suit::SuitType const type :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        ArmLayout layout = suitArmLayout(type);
        for (ArmHang const hang :
             {layout.hang,
              ArmHang{.segment1_back = 0 * deg, .segment2_back = 0 * deg, .rear_drop = 0 * mm},
              ArmHang{
                  .segment1_back = 45 * deg, .segment2_back = 150 * deg, .rear_drop = 600 * mm}}) {
            layout.hang = hang;
            double const want = expectedHangScore(type, layout);
            // Rounded to the nearest integer; allow for the corner sum's own rounding.
            EXPECT_LE(std::abs(static_cast<double>(hangScore(type, layout)) - want), 0.5 + 1e-6)
                << suit::name(type);
        }
    }
}

// The light run (the plan requires it in the test; medium and heavy are covered by A3 to A5 on
// the rows).
class LightSearchTest : public ::testing::Test {
   protected:
    static void SetUpTestSuite() { result = new ArmSearchResult(searchArmLayout(k_light)); }
    static void TearDownTestSuite() {
        delete result;
        result = nullptr;
    }
    static ArmSearchResult const& result() { return *result; }

   private:
    static ArmSearchResult* result;
};

ArmSearchResult* LightSearchTest::result = nullptr;

TEST_F(LightSearchTest, IsDeterministic) {
    ArmSearchResult const again = searchArmLayout(k_light);
    ArmSearchResult const& a = result();
    EXPECT_EQ(again.layout.root, a.layout.root);
    EXPECT_EQ(again.layout.segment_length, a.layout.segment_length);
    EXPECT_EQ(again.layout.fire_hint, a.layout.fire_hint);
    EXPECT_EQ(again.layout.hang, a.layout.hang);
    EXPECT_EQ(again.layout.idle_tilt_back, a.layout.idle_tilt_back);
    EXPECT_EQ(again.layout.right_shoulder, a.layout.right_shoulder);
    EXPECT_EQ(again.layout.body.backpack_top_half_right, a.layout.body.backpack_top_half_right);
    EXPECT_EQ(again.firing, a.firing);
    EXPECT_EQ(again.firing_violations, a.firing_violations);
    EXPECT_EQ(again.hang_violations, a.hang_violations);
    EXPECT_EQ(again.idle_violations, a.idle_violations);
    EXPECT_EQ(again.hand_violations, a.hand_violations);
    EXPECT_EQ(again.score_f, a.score_f);
    EXPECT_EQ(again.score_h, a.score_h);
}

TEST_F(LightSearchTest, CountsAndScoresAreTheRecountsOnTheResult) {
    ArmSearchResult const& r = result();
    auto const at = [&](FiringMount m) { return r.firing[static_cast<std::size_t>(m)]; };
    EXPECT_EQ(r.firing_violations, armFiringViolations(r.layout, k_light).size());
    EXPECT_EQ(r.hang_violations, armHangViolations(r.layout, k_light).size());
    EXPECT_EQ(r.idle_violations, idleTiltViolations(r.layout, k_light).size());
    EXPECT_EQ(r.hand_violations,
              handMountViolations(k_light, r.layout.body, at(FiringMount::k_hand),
                                  at(FiringMount::k_sidearm))
                  .size());
    EXPECT_EQ(r.score_f, firingScore(k_light, r.layout));
    EXPECT_EQ(r.score_h, hangScore(k_light, r.layout));
    EXPECT_EQ(at(FiringMount::k_right_shoulder), r.layout.right_shoulder);
    EXPECT_EQ(at(FiringMount::k_throw), FrameOffsetMm{});
}

TEST_F(LightSearchTest, ResultIsAdmissible) {
    ArmSearchResult const& r = result();
    SuitGeometry const& row = suitGeometry(k_light);
    I64 const radius = suit::describe(k_light).radius.numerical_value_in(mm);
    // The light has no large carrier: the row's root (right 0) and the row's body.
    EXPECT_EQ(r.layout.root.right, 0 * mm);
    EXPECT_EQ(r.layout.body.backpack_top_half_right, row.body_proportions.backpack_top_half_right);
    EXPECT_EQ(r.firing[static_cast<std::size_t>(FiringMount::k_left_shoulder)],
              firingOffset(k_light, FiringMount::k_left_shoulder));
    I64 const l = mmOf(r.layout.segment_length);
    EXPECT_GE(l, 150);
    EXPECT_LE(l, 450);
    FrameOffsetMm const o = r.layout.right_shoulder;
    FrameOffsetMm const o_row = firingOffset(k_light, FiringMount::k_right_shoulder);
    EXPECT_GT(o.up, 0 * mm);
    EXPECT_GT(o.forward, 0 * mm);
    EXPECT_LT(std::llabs(mmOf(o.right)), radius);
    EXPECT_LE(std::llabs(mmOf(o.right - o_row.right)), 400);
    EXPECT_LE(std::llabs(mmOf(o.forward - o_row.forward)), 400);
    EXPECT_LE(std::llabs(mmOf(o.up - o_row.up)), 400);
    I32 const polar = r.layout.fire_hint.polar.numerical_value_in(deg);
    I32 const azimuth = r.layout.fire_hint.azimuth.numerical_value_in(deg);
    EXPECT_GE(polar, 0);
    EXPECT_LE(polar, 180);
    EXPECT_GE(azimuth, -180);
    EXPECT_LE(azimuth, 180);
    I32 const tilt = r.layout.idle_tilt_back.numerical_value_in(deg);
    EXPECT_GE(tilt, 0);
    EXPECT_LE(tilt, 45);
    EXPECT_EQ(tilt % 5, 0);
    FrameOffsetMm const hand = r.firing[static_cast<std::size_t>(FiringMount::k_hand)];
    FrameOffsetMm const sidearm = r.firing[static_cast<std::size_t>(FiringMount::k_sidearm)];
    EXPECT_GT(hand.right, 0 * mm);
    EXPECT_LT(hand.up, 0 * mm);
    EXPECT_GT(hand.forward, 0 * mm);
    EXPECT_LT(std::llabs(mmOf(hand.right)), radius);
    EXPECT_GT(sidearm.right, 0 * mm);
    EXPECT_LT(sidearm.up, 0 * mm);
    EXPECT_GT(sidearm.forward, hand.forward);
    EXPECT_LT(std::llabs(mmOf(sidearm.right)), radius);
}

// The search never ends worse than the row's own layout it can start from.
TEST_F(LightSearchTest, CountsAreNotAboveTheRowsOwnLayouts) {
    ArmSearchResult const& r = result();
    ArmLayout const row = suitArmLayout(k_light);
    EXPECT_LE(r.firing_violations + r.hang_violations + r.idle_violations,
              armFiringViolations(row, k_light).size() + armHangViolations(row, k_light).size() +
                  idleTiltViolations(row, k_light).size());
    EXPECT_LE(r.hand_violations,
              handMountViolations(k_light, row.body, firingOffset(k_light, FiringMount::k_hand),
                                  firingOffset(k_light, FiringMount::k_sidearm))
                  .size());
    std::printf("[measured] light search: firing %zu, hang %zu, idle %zu, hand %zu\n",
                r.firing_violations, r.hang_violations, r.idle_violations, r.hand_violations);
    bool const same_as_row = r.layout.segment_length == row.segment_length &&
                             r.layout.fire_hint == row.fire_hint && r.layout.hang == row.hang &&
                             r.layout.idle_tilt_back == row.idle_tilt_back &&
                             r.layout.right_shoulder == row.right_shoulder;
    std::printf("[measured] light search result equals the row's layout: %s\n",
                same_as_row ? "yes" : "no");
}

}  // namespace
}  // namespace unbound::tools
