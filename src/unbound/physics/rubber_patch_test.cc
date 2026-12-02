/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/rubber_patch.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <vector>

#include "unbound/game/rubber_patch.hpp"
#include "unbound/kinematics/rubber_patch.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// touchesRubberPatch's contact rule and rubberBounce's mirror against their Doxygen. Distances are
// fractions of the patch radius read from the row, never literals.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::int64_t k_spawn_ns = 3'000'000'000;
TickPoint const k_now = tickFromNanos(k_spawn_ns + k_physics_tick_ns);

RubberPatch patchAt(double x_mm, double y_mm, double z_mm) {
    RubberPatch p;
    p.center = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                      exactLengthFromMm(std::llround(y_mm)),
                                      exactLengthFromMm(std::llround(z_mm))};
    p.source_weapon = weapon::WeaponType::k_grenade_impact_rubber;
    p.spawn_tick = tickFromNanos(k_spawn_ns);
    return p;
}

double radiusMm() { return rubberPatchRadius(patchAt(0, 0, 0)).numerical_value_in(mm); }

Vec3<Length> pt(double x_mm, double y_mm, double z_mm) {
    return Vec3<Length>{x_mm * mm, y_mm * mm, z_mm * mm};
}

Vec3<double> const k_up{0.0, 0.0, 1.0};
Vec3<double> const k_plus_x{1.0, 0.0, 0.0};

bool touches(std::vector<RubberPatch> const& patches, Vec3<Length> const& a, Vec3<Length> const& b,
             double radius_mm, Vec3<double> const& n, TickPoint now = k_now) {
    return touchesRubberPatch(patches, now, a, b, radius_mm * mm, n);
}

// --- touchesRubberPatch ---

TEST(TouchesRubberPatchTest, EmptySpanTouchesNothing) {
    EXPECT_FALSE(touches({}, pt(0, 0, 0), pt(0, 0, 0), 0.0, k_up));
}

TEST(TouchesRubberPatchTest, InactivePatchTouchesNothing) {
    std::vector<RubberPatch> const patches{patchAt(0, 0, 100)};
    TickPoint const spawn = tickFromNanos(k_spawn_ns);
    EXPECT_FALSE(touches(patches, pt(0, 0, 0), pt(0, 0, 0), 0.0, k_up, spawn));
    EXPECT_FALSE(
        touches(patches, pt(0, 0, 0), pt(0, 0, 0), 0.0, k_up, spawn + k_rubber_patch_lifetime_ns));
    EXPECT_TRUE(touches(patches, pt(0, 0, 0), pt(0, 0, 0), 0.0, k_up));
}

TEST(TouchesRubberPatchTest, FloorContactOneMillimetreInsideTheRadiusTouches) {
    double const r = radiusMm();
    EXPECT_TRUE(touches({patchAt(0, 0, r - 1.0)}, pt(0, 0, 0), pt(0, 0, 0), 0.0, k_up));
}

TEST(TouchesRubberPatchTest, FloorContactOneMillimetreOutsideTheRadiusDoesNot) {
    double const r = radiusMm();
    EXPECT_FALSE(touches({patchAt(0, 0, r + 1.0)}, pt(0, 0, 0), pt(0, 0, 0), 0.0, k_up));
}

TEST(TouchesRubberPatchTest, ContactPointIsTheBodyMovedAgainstTheNormalByItsRadius) {
    double const r = radiusMm();
    // A sphere of 300 mm resting on the floor: its centre 300 mm up, its contact point on the
    // floor, so the 1 mm boundary is measured from the floor point.
    EXPECT_TRUE(touches({patchAt(0, 0, r - 1.0)}, pt(0, 0, 300), pt(0, 0, 300), 300.0, k_up));
    EXPECT_FALSE(touches({patchAt(0, 0, r + 1.0)}, pt(0, 0, 300), pt(0, 0, 300), 300.0, k_up));
}

TEST(TouchesRubberPatchTest, FaceLookingAwayFromTheBurstIsNotTouched) {
    double const r = radiusMm();
    // A floor with the burst below it.
    EXPECT_FALSE(touches({patchAt(0, 0, -0.25 * r)}, pt(0, 0, 0), pt(0, 0, 0), 0.0, k_up));
    // A slab's underside (normal down) with the burst above the slab.
    EXPECT_FALSE(touches({patchAt(0, 0, 0.25 * r)}, pt(0, 0, -100), pt(0, 0, -100), 0.0,
                         Vec3<double>{0.0, 0.0, -1.0}));
    // The far side of a thin wall: the burst on the +x side, the face looking -x.
    EXPECT_FALSE(touches({patchAt(0.25 * r, 0, 0)}, pt(-100, 0, 0), pt(-100, 0, 0), 0.0,
                         Vec3<double>{-1.0, 0.0, 0.0}));
}

TEST(TouchesRubberPatchTest, CornerBurstCoversTheWallAndTheFloor) {
    double const r = radiusMm();
    // Wall x = 0 facing +x, floor z = 0 facing up, burst a quarter radius from both.
    std::vector<RubberPatch> const patches{patchAt(0.25 * r, 0, 0.25 * r)};
    EXPECT_TRUE(touches(patches, pt(0, 0, 0.5 * r), pt(0, 0, 0.5 * r), 0.0, k_plus_x));
    EXPECT_TRUE(touches(patches, pt(0.5 * r, 0, 0), pt(0.5 * r, 0, 0), 0.0, k_up));
}

TEST(TouchesRubberPatchTest, CapsuleAxisUsesItsPointClosestToTheCentre) {
    double const r = radiusMm();
    // A tall capsule of 300 mm against the wall x = 0: both axis ends lie farther than the radius
    // from the centre, its middle does not.
    double const half = 2.0 * r;
    std::vector<RubberPatch> const patches{patchAt(0.25 * r, 0, 0)};
    EXPECT_TRUE(touches(patches, pt(300, 0, -half), pt(300, 0, half), 300.0, k_plus_x));
    EXPECT_FALSE(touches(patches, pt(300, 0, half), pt(300, 0, half), 300.0, k_plus_x));
}

TEST(TouchesRubberPatchTest, AnyMatchingPatchOfSeveralTouches) {
    double const r = radiusMm();
    std::vector<RubberPatch> const patches{patchAt(10.0 * r, 0, 100), patchAt(0, 0, 100)};
    EXPECT_TRUE(touches(patches, pt(0, 0, 0), pt(0, 0, 0), 0.0, k_up));
    EXPECT_FALSE(touches({patchAt(10.0 * r, 0, 100)}, pt(0, 0, 0), pt(0, 0, 0), 0.0, k_up));
}

// --- rubberBounce ---

double minMs() { return k_rubber_min_bounce_speed.numerical_value_in(m / s); }

Vec3<Speed> vel(double x, double y, double z) {
    return Vec3<Speed>{x * m / s, y * m / s, z * m / s};
}

TEST(RubberBounceTest, AboveTheMinimumMirrorsTheNormalAndKeepsTheRest) {
    double const c = std::numbers::sqrt2 / 2.0;
    for (Vec3<double> const& n : {k_up, Vec3<double>{-1.0, 0.0, 0.0}, Vec3<double>{c, 0.0, c}}) {
        Vec3<double> const t{n.z, 0.0, -n.x};  // unit and orthogonal to n for these normals
        double const into = 5.0 * minMs();
        double const along = 7.0;
        Vec3<Speed> const v = vel(along * t.x - into * n.x, 3.0, along * t.z - into * n.z);
        std::optional<Vec3<Speed>> const out = rubberBounce(v, n);
        ASSERT_TRUE(out.has_value());
        Speed const before = magnitude(v);
        EXPECT_QUANTITY_NEAR(magnitude(*out), before, 1e-9 * before);
        EXPECT_QUANTITY_NEAR(dot(*out, t), dot(v, t), 1e-9 * m / s);
        EXPECT_QUANTITY_NEAR(out->y, v.y, 1e-9 * m / s);
        EXPECT_QUANTITY_NEAR(dot(*out, n), -dot(v, n), 1e-9 * m / s);
    }
}

TEST(RubberBounceTest, BelowTheMinimumGivesNothing) {
    EXPECT_FALSE(rubberBounce(vel(4.0, 0.0, -0.5 * minMs()), k_up).has_value());
}

TEST(RubberBounceTest, MovingAwayOrAlongGivesNothing) {
    EXPECT_FALSE(rubberBounce(vel(0.0, 0.0, 10.0 * minMs()), k_up).has_value());
    EXPECT_FALSE(rubberBounce(vel(30.0, -5.0, 0.0), k_up).has_value());
}

TEST(RubberBounceTest, ExactlyTheMinimumBounces) {
    std::optional<Vec3<Speed>> const out = rubberBounce(vel(0.0, 0.0, -minMs()), k_up);
    ASSERT_TRUE(out.has_value());
    EXPECT_QUANTITY_NEAR(out->z, k_rubber_min_bounce_speed, 1e-9 * m / s);
}

}  // namespace
}  // namespace unbound
