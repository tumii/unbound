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
#include <string>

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
           (2 * l1(layout.right_shoulder, tools::rightShoulderAnchor(type)));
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

/// \brief From a length 60 mm below half the arm, so `2 l` stays below the arm length after
///   every move.
TEST(FiringScoreTest, AnOffsetMoveCostsTwiceItsSizeAndALengthMoveEightTimes) {
    ArmLayout base = suitArmLayout(k_light);
    I64 const arm = mmOf(base.body.upper_arm_length) + mmOf(base.body.forearm_length);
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
            EXPECT_LE(std::abs(static_cast<double>(hangScore(type, layout)) - want), 0.5 + 1e-6)
                << suit::name(type);
        }
    }
}

/// \brief The light run, searched once for the whole suite (the plan requires it in the test).
class LightSearchTest : public ::testing::Test {
   protected:
    static ArmSearchResult const& result() {
        static ArmSearchResult const k_searched = searchArmLayout(k_light);
        return k_searched;
    }
};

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

void expectReproducesTheRow(suit::SuitType type, ArmSearchResult const& r) {
    SuitGeometryInputs const& row = k_suit_geometry_inputs[static_cast<std::size_t>(type)];
    std::string const n(suit::name(type));
    EXPECT_EQ(r.layout.root.right, row.arm_root_right) << n;
    EXPECT_EQ(r.layout.segment_length, row.weapon_arm_segment_length) << n;
    EXPECT_EQ(r.layout.hang, row.arm_hang) << n;
    EXPECT_EQ(r.layout.fire_hint, row.arm_fire_hint) << n;
    EXPECT_EQ(r.layout.idle_tilt_back, row.idle_tilt_back) << n;
    EXPECT_EQ(r.layout.body.backpack_top_half_right, row.body_proportions.backpack_top_half_right)
        << n;
    for (std::size_t m = 0; m < r.firing.size(); ++m)
        EXPECT_EQ(r.firing[m], row.firing[m]) << n << " " << m;
    std::printf("[measured] %s search: firing %zu, hang %zu, idle %zu, hand %zu\n", n.c_str(),
                r.firing_violations, r.hang_violations, r.idle_violations, r.hand_violations);
}

/// \brief Reproducibility: the light row is the search's output.
TEST_F(LightSearchTest, ReproducesTheLightRow) { expectReproducesTheRow(k_light, result()); }

/// \brief Reproducibility: the medium and heavy rows are the search's output.
TEST(SearchReproducibilityTest, ReproducesTheMediumAndHeavyRows) {
    for (suit::SuitType const type : {suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        expectReproducesTheRow(type, searchArmLayout(type));
    }
}

// --- the ready stage (PLAN-arm-weapon-ready Design §4) ---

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

/// \brief The light ready run, searched once for the whole suite (the plan requires it).
class LightReadySearchTest : public ::testing::Test {
   protected:
    static ArmReadySearchResult const& result() {
        static ArmReadySearchResult const k_searched = searchArmReady(k_light);
        return k_searched;
    }
};

TEST_F(LightReadySearchTest, IsDeterministic) {
    ArmReadySearchResult const again = searchArmReady(k_light);
    EXPECT_EQ(again.ready, result().ready);
    EXPECT_EQ(again.violations, result().violations);
    EXPECT_EQ(again.score_r, result().score_r);
}

TEST_F(LightReadySearchTest, CountAndScoreAreTheRecountsOnTheRowWithTheResult) {
    ArmLayout layout = suitArmLayout(k_light);
    layout.ready = result().ready;
    EXPECT_EQ(result().violations, armReadyViolations(layout, k_light).size());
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

/// \brief Reproducibility (suit_geometry.hpp: the row's `arm_ready` is `search --ready`'s output):
///   the light row's ready path is the search's result.
TEST_F(LightReadySearchTest, ReproducesTheLightRowsReadyPath) {
    EXPECT_EQ(result().ready, suitGeometry(k_light).arm.ready);
    std::printf("[measured] light ready search: %zu violations, score %lld\n", result().violations,
                static_cast<long long>(result().score_r));
}

}  // namespace
}  // namespace unbound::tools
