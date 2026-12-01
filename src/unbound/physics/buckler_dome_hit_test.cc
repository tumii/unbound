/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// buckler_dome_hit.hpp's sweptSphereDomeEntry: the first touch of a swept sphere on the front cap
// of a (possibly moving) dome, by its documented classes: head-on, tangent and near-tangent paths,
// the rim plane, a start inside the ball, a path from behind, a moving dome, and translation.
#include "src/unbound/physics/buckler_dome_hit.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <optional>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

constexpr double k_dome_mm = 1000.0;
constexpr double k_round_mm = 50.0;
constexpr double k_sum_mm = k_dome_mm + k_round_mm;
Vec3<double> const k_pole{1.0, 0.0, 0.0};

Vec3<Length> at(double x_mm, double y_mm, double z_mm) {
    return Vec3<Length>{Length{x_mm * mm}, Length{y_mm * mm}, Length{z_mm * mm}};
}

Vec3<Length> const k_origin = at(0.0, 0.0, 0.0);

// A dome of k_dome_mm at rest at the origin facing +x, a round of k_round_mm from `from` to `to`.
std::optional<DomeEntry> staticEntry(Vec3<Length> const& from, Vec3<Length> const& to) {
    return sweptSphereDomeEntry(from, to, Length{k_round_mm * mm}, k_origin, k_origin,
                                Length{k_dome_mm * mm}, k_pole);
}

void expectUnitNormal(DomeEntry const& e) {
    EXPECT_NEAR(std::sqrt(dot(e.normal, e.normal)), 1.0, 1e-9);
}

TEST(SweptSphereDomeEntryTest, HeadOnAlongMinusPoleTouchesAtTheSumWithThePoleAsNormal) {
    // The relative path runs 3000 mm -> 0 along -x: |q(t)| = sum at t = (3000 - sum) / 3000.
    std::optional<DomeEntry> const e = staticEntry(at(3000.0, 0.0, 0.0), k_origin);
    ASSERT_TRUE(e.has_value());
    EXPECT_NEAR(e->t, (3000.0 - k_sum_mm) / 3000.0, 1e-9);
    EXPECT_NEAR(e->normal.x, 1.0, 1e-9);
    EXPECT_NEAR(e->normal.y, 0.0, 1e-9);
    EXPECT_NEAR(e->normal.z, 0.0, 1e-9);
}

TEST(SweptSphereDomeEntryTest, ATangentPathTouchesAtTheTangentPoint) {
    // A line along +y at x = sum: the double root at y = 0, halfway along the segment.
    std::optional<DomeEntry> const e =
        staticEntry(at(k_sum_mm, -3000.0, 0.0), at(k_sum_mm, 3000.0, 0.0));
    ASSERT_TRUE(e.has_value());
    EXPECT_NEAR(e->t, 0.5, 1e-6);
    EXPECT_NEAR(e->normal.x, 1.0, 1e-6);
    expectUnitNormal(*e);
}

TEST(SweptSphereDomeEntryTest, APathOneMillimetreOutsideTheSumMisses) {
    EXPECT_FALSE(
        staticEntry(at(k_sum_mm + 1.0, -3000.0, 0.0), at(k_sum_mm + 1.0, 3000.0, 0.0)).has_value());
}

TEST(SweptSphereDomeEntryTest, APathOneMillimetreInsideTheSumHitsBeforeTheTangentPoint) {
    std::optional<DomeEntry> const e =
        staticEntry(at(k_sum_mm - 1.0, -3000.0, 0.0), at(k_sum_mm - 1.0, 3000.0, 0.0));
    ASSERT_TRUE(e.has_value());
    EXPECT_GE(e->t, 0.0);
    EXPECT_LT(e->t, 0.5);
    EXPECT_GT(e->normal.x, 0.0);
    EXPECT_LT(e->normal.y, 0.0) << "the touch is on the side the round comes from";
    expectUnitNormal(*e);
}

TEST(SweptSphereDomeEntryTest, ATouchExactlyOnTheRimPlaneIsNoHit) {
    // A line along +y in the plane x = 0: it first touches the ball where dot(q, pole) == 0.
    EXPECT_FALSE(staticEntry(at(0.0, -3000.0, 0.0), at(0.0, 3000.0, 0.0)).has_value());
}

TEST(SweptSphereDomeEntryTest, ATouchJustInFrontOfTheRimPlaneHits) {
    std::optional<DomeEntry> const e = staticEntry(at(1.0, -3000.0, 0.0), at(1.0, 3000.0, 0.0));
    ASSERT_TRUE(e.has_value());
    EXPECT_GT(e->normal.x, 0.0);
    expectUnitNormal(*e);
}

TEST(SweptSphereDomeEntryTest, AStartInsideTheBallIsNoHit) {
    EXPECT_FALSE(staticEntry(at(500.0, 0.0, 0.0), at(3000.0, 0.0, 0.0)).has_value());
    EXPECT_FALSE(staticEntry(at(500.0, 0.0, 0.0), at(-3000.0, 0.0, 0.0)).has_value());
    EXPECT_FALSE(staticEntry(k_origin, at(0.0, 3000.0, 0.0)).has_value());
}

TEST(SweptSphereDomeEntryTest, AStartTouchingTheBallIsNoHit) {
    // |q(0)| == dome + round exactly, moving inward.
    EXPECT_FALSE(staticEntry(at(1050.0, 0.0, 0.0), at(0.0, 0.0, 0.0)).has_value());
}

TEST(SweptSphereDomeEntryTest, APathThatNeverReachesTheSumIsNoHit) {
    EXPECT_FALSE(staticEntry(at(5000.0, 0.0, 0.0), at(2000.0, 0.0, 0.0)).has_value());
    EXPECT_FALSE(staticEntry(at(3000.0, 3000.0, 0.0), at(-3000.0, 3000.0, 0.0)).has_value());
}

TEST(SweptSphereDomeEntryTest, APathFromBehindIsNoHitEvenThroughTheFlatFace) {
    // Head-on from behind, and on a lateral line that would cross the flat face into the cap.
    EXPECT_FALSE(staticEntry(at(-3000.0, 0.0, 0.0), k_origin).has_value());
    EXPECT_FALSE(staticEntry(at(-3000.0, 500.0, 0.0), at(3000.0, 500.0, 0.0)).has_value());
    EXPECT_FALSE(staticEntry(at(-3000.0, 0.0, 500.0), at(3000.0, 0.0, 500.0)).has_value());
}

TEST(SweptSphereDomeEntryTest, TheSameLateralLineFromTheFrontHitsTheCap) {
    std::optional<DomeEntry> const e = staticEntry(at(3000.0, 500.0, 0.0), at(-3000.0, 500.0, 0.0));
    ASSERT_TRUE(e.has_value());
    EXPECT_GT(e->normal.x, 0.0);
    EXPECT_GT(e->normal.y, 0.0);
    expectUnitNormal(*e);
}

TEST(SweptSphereDomeEntryTest, AMovingDomeMeetsARoundAtRestAtTheRelativeMotionT) {
    // The round rests at x = 2000; the centre moves 0 -> 2000: |q(t)| = 2000 - 2000 t = sum.
    Vec3<Length> const round = at(2000.0, 0.0, 0.0);
    std::optional<DomeEntry> const e =
        sweptSphereDomeEntry(round, round, Length{k_round_mm * mm}, k_origin, at(2000.0, 0.0, 0.0),
                             Length{k_dome_mm * mm}, k_pole);
    ASSERT_TRUE(e.has_value());
    EXPECT_NEAR(e->t, (2000.0 - k_sum_mm) / 2000.0, 1e-9);
    EXPECT_NEAR(e->normal.x, 1.0, 1e-9);
}

TEST(SweptSphereDomeEntryTest, ADomeMovingAlongWithTheRoundIsNoHit) {
    // Both move by the same vector: q is constant outside the ball.
    EXPECT_FALSE(sweptSphereDomeEntry(at(3000.0, 0.0, 0.0), at(0.0, 0.0, 0.0),
                                      Length{k_round_mm * mm}, k_origin, at(-3000.0, 0.0, 0.0),
                                      Length{k_dome_mm * mm}, k_pole)
                     .has_value());
}

TEST(SweptSphereDomeEntryTest, ShiftingAllFourPointsByOneVectorGivesTheSameResult) {
    Vec3<Length> const shift = at(12'345.0, -678.0, 910.0);
    struct Case {
        Vec3<Length> from, to, c0, c1;
    };
    Case const cases[] = {
        {at(3000.0, 0.0, 0.0), k_origin, k_origin, k_origin},
        {at(3000.0, 500.0, 200.0), at(-3000.0, 500.0, 200.0), k_origin, at(100.0, 50.0, 0.0)},
        {at(-3000.0, 500.0, 0.0), at(3000.0, 500.0, 0.0), k_origin, k_origin},
        {at(2000.0, 0.0, 0.0), at(2000.0, 0.0, 0.0), k_origin, at(2000.0, 0.0, 0.0)},
    };
    for (Case const& c : cases) {
        std::optional<DomeEntry> const a = sweptSphereDomeEntry(
            c.from, c.to, Length{k_round_mm * mm}, c.c0, c.c1, Length{k_dome_mm * mm}, k_pole);
        std::optional<DomeEntry> const b =
            sweptSphereDomeEntry(c.from + shift, c.to + shift, Length{k_round_mm * mm},
                                 c.c0 + shift, c.c1 + shift, Length{k_dome_mm * mm}, k_pole);
        ASSERT_EQ(a.has_value(), b.has_value());
        if (!a) continue;
        EXPECT_NEAR(a->t, b->t, 1e-6);
        EXPECT_NEAR(a->normal.x, b->normal.x, 1e-6);
        EXPECT_NEAR(a->normal.y, b->normal.y, 1e-6);
        EXPECT_NEAR(a->normal.z, b->normal.z, 1e-6);
    }
}

TEST(SweptSphereDomeEntryTest, TheNormalPointsFromTheCentreToTheRoundAtTheTouch) {
    // A diagonal path toward a tilted pole: the touch point q(t) lies at the sum along the normal.
    Vec3<double> const pole{std::sqrt(0.5), std::sqrt(0.5), 0.0};
    Vec3<Length> const from = at(2500.0, 1500.0, 300.0);
    Vec3<Length> const to = at(-500.0, 200.0, -100.0);
    std::optional<DomeEntry> const e = sweptSphereDomeEntry(
        from, to, Length{k_round_mm * mm}, k_origin, k_origin, Length{k_dome_mm * mm}, pole);
    ASSERT_TRUE(e.has_value());
    EXPECT_GE(e->t, 0.0);
    EXPECT_LE(e->t, 1.0);
    expectUnitNormal(*e);
    EXPECT_GT(dot(e->normal, pole), 0.0);
    Vec3<Length> const q = from + (to - from) * e->t;
    EXPECT_QUANTITY_NEAR(q.x, Length{e->normal.x * k_sum_mm * mm}, Length{1e-3 * mm});
    EXPECT_QUANTITY_NEAR(q.y, Length{e->normal.y * k_sum_mm * mm}, Length{1e-3 * mm});
    EXPECT_QUANTITY_NEAR(q.z, Length{e->normal.z * k_sum_mm * mm}, Length{1e-3 * mm});
}

}  // namespace
}  // namespace unbound
