// layout_search.hpp: firingScore, hangScore and readyScore against their documented formulas on
// hand-made layouts, the root start (admissible, highest then foremost on its grid), and the light
// search and ready runs: deterministic, their counts the recounts of the predicates on their
// results, admissible. Never pins a searched value.

#include "tools/arm_layout/layout_search.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/thruster_layout_check.hpp"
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
    return (2 * l1(layout.right_shoulder, tools::rightShoulderAnchor(type))) +
           l1(layout.root, armRootStart(type));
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
        layout.root.up = layout.root.up - 25 * mm;
        EXPECT_EQ(firingScore(type, layout), expectedFiringScore(type, layout));
    }
}

/// \brief From the anchor and the root start, an offset move costs twice its size, a root move
///   once, and the segment length nothing.
TEST(FiringScoreTest, AnOffsetMoveCostsTwiceItsSizeARootMoveOnceAndALengthMoveNothing) {
    ArmLayout base = suitArmLayout(k_light);
    base.right_shoulder = rightShoulderAnchor(k_light);
    base.root = armRootStart(k_light);
    EXPECT_EQ(firingScore(k_light, base), 0);
    for (I32 const delta : {-40, -5, 10, 40}) {
        ArmLayout moved = base;
        moved.right_shoulder.forward = moved.right_shoulder.forward + delta * mm;
        EXPECT_EQ(firingScore(k_light, moved), 2 * std::llabs(delta)) << delta;
        ArmLayout rooted = base;
        rooted.root.up = rooted.root.up + delta * mm;
        EXPECT_EQ(firingScore(k_light, rooted), std::llabs(delta)) << delta;
        ArmLayout longer = base;
        longer.segment_length = longer.segment_length + delta * mm;
        EXPECT_EQ(firingScore(k_light, longer), 0) << delta;
    }
}

double expectedHangScore(suit::SuitType type, ArmLayout const& layout) {
    BodyLandmarks const land = bodyLandmarks(suitGeometry(type).body_proportions);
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
            EXPECT_LE(std::abs(static_cast<double>(hangScore(type, layout)) - want), 0.5 + 1e-6)
                << suit::name(type);
        }
    }
}

// --- the root start ---

TEST(ArmRootStartAdmissibleTest, RejectsARootThatBreaksAConstexprRuleOrSitsInTheHelmet) {
    for (suit::SuitType const type :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        FrameOffsetMm const start = armRootStart(type);
        FrameOffsetMm odd = start;
        odd.up = odd.up + 1 * mm;
        EXPECT_FALSE(armRootStartAdmissible(type, odd)) << suit::name(type);
        FrameOffsetMm helmet = bodyLandmarks(suitGeometry(type).body_proportions).head_center;
        helmet.right = start.right;
        EXPECT_FALSE(armRootStartAdmissible(type, helmet)) << suit::name(type);
    }
}

// The start is admissible, on the centre plane without a large carrier, and at its `right` no
// admissible root lies higher, nor at its height further forward.
TEST(ArmRootStartTest, IsAdmissibleAndTheHighestThenForemostAtItsRight) {
    I64 const r = mmOf(k_utility_arm_segment_radius);
    for (suit::SuitType const type :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        SCOPED_TRACE(suit::name(type));
        FrameOffsetMm const s = armRootStart(type);
        EXPECT_TRUE(armRootStartAdmissible(type, s));
        EXPECT_EQ(mmOf(s.right) % 5, 0);
        EXPECT_EQ(mmOf(s.forward) % 5, 0);
        EXPECT_EQ(mmOf(s.up) % 5, 0);
        if (suit::describe(type).capacity.large == 0) {
            EXPECT_EQ(s.right, 0 * mm);
        } else {
            EXPECT_GT(s.right, 0 * mm);
        }
        EXPECT_EQ(armRootStart(type), s);
        BodyProportions const& p = suitGeometry(type).body_proportions;
        I64 const top = mmOf(p.yoke_bottom_up + (2 * p.yoke_half.up) + (p.inflation / 2)) + r;
        I64 const back = -mmOf(p.neck_radius + (p.inflation / 2)) - r;
        auto const probe = [&](I64 forward, I64 up) {
            return FrameOffsetMm{.right = s.right,
                                 .forward = static_cast<I32>(forward) * mm,
                                 .up = static_cast<I32>(up) * mm};
        };
        for (I64 up = mmOf(s.up) + 5; up <= top; up += 5) {
            for (I64 f = back - (back % 5 + 5) % 5; f >= back - 400; f -= 5) {
                EXPECT_FALSE(armRootStartAdmissible(type, probe(f, up))) << f << " " << up;
            }
        }
        for (I64 f = mmOf(s.forward) + 5; f <= back; f += 5) {
            EXPECT_FALSE(armRootStartAdmissible(type, probe(f, mmOf(s.up)))) << f;
        }
    }
}

/// \brief The light run at the shortest segment length (its stages end early, so the run stays
///   short), searched once for the whole suite.
class LightSearchTest : public ::testing::Test {
   protected:
    static ArmSearchResult const& result() {
        static ArmSearchResult const k_searched =
            searchArmLayoutAt(k_light, k_segment_length_min_mm * mm);
        return k_searched;
    }
};

TEST_F(LightSearchTest, IsDeterministic) {
    ArmSearchResult const again = searchArmLayoutAt(k_light, k_segment_length_min_mm * mm);
    ArmSearchResult const& a = result();
    EXPECT_EQ(again.layout.root, a.layout.root);
    EXPECT_EQ(again.layout.segment_length, a.layout.segment_length);
    EXPECT_EQ(again.layout.fire_hint, a.layout.fire_hint);
    EXPECT_EQ(again.layout.hang, a.layout.hang);
    EXPECT_EQ(again.layout.idle_tilt_back, a.layout.idle_tilt_back);
    EXPECT_EQ(again.layout.right_shoulder, a.layout.right_shoulder);
    EXPECT_EQ(again.layout.ready, a.layout.ready);
    EXPECT_EQ(again.firing, a.firing);
    EXPECT_EQ(again.found, a.found);
    EXPECT_EQ(again.firing_asserted, a.firing_asserted);
    EXPECT_EQ(again.firing_total, a.firing_total);
    EXPECT_EQ(again.hang_violations, a.hang_violations);
    EXPECT_EQ(again.idle_violations, a.idle_violations);
    EXPECT_EQ(again.ready_asserted, a.ready_asserted);
    EXPECT_EQ(again.ready_total, a.ready_total);
    EXPECT_EQ(again.hand_violations, a.hand_violations);
    EXPECT_EQ(again.score_f, a.score_f);
    EXPECT_EQ(again.score_h, a.score_h);
    EXPECT_EQ(again.score_r, a.score_r);
}

TEST_F(LightSearchTest, CountsAndScoresAreTheRecountsOnTheResult) {
    ArmSearchResult const& r = result();
    auto const at = [&](FiringMount m) { return r.firing[static_cast<std::size_t>(m)]; };
    std::vector<ArmViolation> const firing = armFiringViolations(r.layout, k_light);
    std::vector<ArmViolation> const ready = armReadyViolations(r.layout, k_light);
    EXPECT_EQ(r.firing_total, firing.size());
    EXPECT_EQ(r.firing_asserted, static_cast<std::size_t>(std::count_if(
                                     firing.begin(), firing.end(), armViolationAsserted)));
    EXPECT_EQ(r.hang_violations, armHangViolations(r.layout, k_light).size());
    EXPECT_EQ(r.idle_violations, idleTiltViolations(r.layout, k_light).size());
    EXPECT_EQ(r.ready_total, ready.size());
    EXPECT_EQ(r.ready_asserted,
              static_cast<std::size_t>(std::count_if(ready.begin(), ready.end(), [](auto const& v) {
                  return armReadyViolationAsserted(k_light, v);
              })));
    EXPECT_EQ(r.score_r, readyScore(k_light, r.layout));
    EXPECT_EQ(r.hand_violations,
              handMountViolations(k_light, suitGeometry(k_light).body_proportions,
                                  at(FiringMount::k_hand), at(FiringMount::k_sidearm))
                  .size());
    EXPECT_EQ(r.score_f, firingScore(k_light, r.layout));
    EXPECT_EQ(r.score_h, hangScore(k_light, r.layout));
    EXPECT_EQ(at(FiringMount::k_right_shoulder), r.layout.right_shoulder);
    EXPECT_EQ(at(FiringMount::k_throw), FrameOffsetMm{});
}

TEST_F(LightSearchTest, ResultIsAdmissible) {
    ArmSearchResult const& r = result();
    I64 const radius = suit::describe(k_light).radius.numerical_value_in(mm);
    // armRootRelationsHold: without a large carrier the root's `right` is 0.
    EXPECT_EQ(r.layout.root.right, 0 * mm);
    EXPECT_TRUE(armRootStartAdmissible(k_light, r.layout.root));
    EXPECT_EQ(armSocketFlameHits(k_light, r.layout.root), 0u);
    EXPECT_EQ(r.firing[static_cast<std::size_t>(FiringMount::k_left_shoulder)],
              firingOffset(k_light, FiringMount::k_left_shoulder));
    EXPECT_EQ(r.layout.segment_length, k_segment_length_min_mm * mm);
    FrameOffsetMm const o = r.layout.right_shoulder;
    FrameOffsetMm const o_row = rightShoulderAnchor(k_light);
    EXPECT_GT(o.up, 0 * mm);
    EXPECT_GT(o.forward, 0 * mm);
    EXPECT_LT(std::llabs(mmOf(o.right)), radius);
    EXPECT_LE(std::llabs(mmOf(o.right - o_row.right)), k_firing_window_mm);
    EXPECT_LE(std::llabs(mmOf(o.forward - o_row.forward)), k_firing_window_mm);
    EXPECT_LE(std::llabs(mmOf(o.up - o_row.up)), k_firing_window_mm);
    I32 const polar = r.layout.fire_hint.polar.numerical_value_in(deg);
    I32 const azimuth = r.layout.fire_hint.azimuth.numerical_value_in(deg);
    EXPECT_GE(polar, 0);
    EXPECT_LE(polar, 180);
    EXPECT_GE(azimuth, -180);
    EXPECT_LE(azimuth, 180);
    I32 const tilt = r.layout.idle_tilt_back.numerical_value_in(deg);
    EXPECT_GE(tilt, 0);
    EXPECT_LE(tilt, 90);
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

// --- the ready stage ---

double pathMm(ArmLayout const& layout, suit::SuitType type, weapon::WeaponType w, double side,
              double pitch, bool gun) {
    double sum = 0.0;
    ArmReadyPose previous = armLayoutReady(layout, type, w, side, pitch, 0.0);
    for (int k = 1; k <= 100; ++k) {
        ArmReadyPose const next = armLayoutReady(layout, type, w, side, pitch, k / 100.0);
        Vec3<Length> const d =
            gun ? next.gun.center - previous.gun.center : next.joint[2] - previous.joint[2];
        sum += magnitude(d).numerical_value_in(mm);
        previous = next;
    }
    return sum;
}

I64 expectedReadyScore(suit::SuitType type, ArmLayout const& layout) {
    I64 sum = 0;
    for (double const side : {1.0, -1.0}) {
        for (weapon::WeaponType const w : armGunSet(type, side)) {
            for (I32 const p : k_arm_ready_pitches) {
                sum += std::llround(pathMm(layout, type, w, side, p, true));
                sum += std::llround(pathMm(layout, type, w, side, p, false));
            }
        }
    }
    return sum;
}

TEST(ReadyScoreTest, IsTheSumOfTheModelsRoundedPathLengthsOnHandMadeLayouts) {
    for (suit::SuitType const type :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        ArmLayout layout = suitArmLayout(type);
        EXPECT_EQ(readyScore(type, layout), expectedReadyScore(type, layout)) << suit::name(type);
        layout.ready.via_level = {.right = 100 * mm, .forward = -300 * mm, .up = 1700 * mm};
        layout.ready.via_pitch = {.right = 0 * mm, .forward = 50 * mm, .up = -200 * mm};
        EXPECT_EQ(readyScore(type, layout), expectedReadyScore(type, layout)) << suit::name(type);
    }
}

TEST(ReadyScoreTest, AViaFarOffThePathScoresHigher) {
    ArmLayout const row = suitArmLayout(k_light);
    ArmLayout far = row;
    far.ready.via_level = {.right = 1500 * mm, .forward = -1500 * mm, .up = 3000 * mm};
    far.ready.via_pitch = {};
    EXPECT_GT(readyScore(k_light, far), readyScore(k_light, row));
}

/// \brief The light ready run, searched once for the whole suite.
class LightReadySearchTest : public ::testing::Test {
   protected:
    static ArmReadySearchResult const& result() {
        static ArmReadySearchResult const k_searched =
            searchArmReady(k_light, suitArmLayout(k_light));
        return k_searched;
    }
};

TEST_F(LightReadySearchTest, IsDeterministic) {
    ArmReadySearchResult const again = searchArmReady(k_light, suitArmLayout(k_light));
    EXPECT_EQ(again.ready, result().ready);
    EXPECT_EQ(again.violations, result().violations);
    EXPECT_EQ(again.score_r, result().score_r);
}

TEST_F(LightReadySearchTest, CountAndScoreAreTheRecountsOnTheRowWithTheResult) {
    ArmLayout layout = suitArmLayout(k_light);
    layout.ready = result().ready;
    std::vector<ArmViolation> const v = armReadyViolations(layout, k_light);
    EXPECT_EQ(result().violations,
              static_cast<std::size_t>(std::count_if(v.begin(), v.end(), [](auto const& x) {
                  return armReadyViolationAsserted(k_light, x);
              })));
    EXPECT_EQ(result().score_r, readyScore(k_light, layout));
}

TEST_F(LightReadySearchTest, ResultIsAdmissible) {
    ArmReadyPath const& r = result().ready;
    auto const in = [](MilliMeterI32 v, I64 low, I64 high) {
        I64 const x = mmOf(v);
        return x % 10 == 0 && low <= x && x <= high;
    };
    I64 const lim = k_arm_ready_via_limit_mm;
    EXPECT_TRUE(in(r.via_level.right, -lim, lim));
    EXPECT_TRUE(in(r.via_level.forward, -lim, lim));
    EXPECT_TRUE(in(r.via_level.up, 0, k_arm_ready_via_height_limit_mm));
    EXPECT_TRUE(in(r.via_pitch.right, -lim, lim));
    EXPECT_TRUE(in(r.via_pitch.forward, -lim, lim));
    EXPECT_TRUE(in(r.via_pitch.up, -lim, lim));
    for (ArmFireHint const h : {r.via_hint, r.large_via_hint}) {
        I32 const polar = h.polar.numerical_value_in(deg);
        I32 const azimuth = h.azimuth.numerical_value_in(deg);
        EXPECT_EQ(polar % 5, 0);
        EXPECT_EQ(azimuth % 5, 0);
        EXPECT_GE(polar, 0);
        EXPECT_LE(polar, 180);
        EXPECT_GE(azimuth, -180);
        EXPECT_LE(azimuth, 180);
    }
}

}  // namespace
}  // namespace unbound::tools
