/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/grapple_step.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_frame.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/rope.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/rope.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The solid capsule (StructureKind::k_capsule) from its public contract: capsuleCapsuleSolidOverlap
// and its dispatch (physics/collision.hpp), its rope axis (kinematics/rope.hpp ropePivotAxis) and
// the rope wrapping round it (physics/grapple_step.hpp updateRopePivots).
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

Vec3<Length> mmVec(double x, double y, double z) { return Vec3<Length>{x * mm, y * mm, z * mm}; }

StructurePrimitive capsuleAt(double cx, double cy, double cz, double radius, double half_z,
                             double yaw = 0.0, double pitch = 0.0, double roll = 0.0) {
    StructurePrimitive c;
    c.kind = StructureKind::k_capsule;
    c.center_x_mm = cx;
    c.center_y_mm = cy;
    c.center_z_mm = cz;
    c.radius_mm = radius;
    c.half_z_mm = half_z;
    c.yaw_rad = yaw;
    c.pitch_rad = pitch;
    c.roll_rad = roll;
    return c;
}

// An upright solid capsule: axis from z = 500 to z = 3500 mm on the z axis, radius 1000 mm.
StructurePrimitive upright() { return capsuleAt(0.0, 0.0, 2000.0, 1000.0, 1500.0); }

// The solid's axis end P- (sign -1) or P+ (sign +1).
Vec3<Length> axisEnd(StructurePrimitive const& s, double sign) {
    Vec3<double> const a = structureAxes(s).z;
    return mmVec(s.center_x_mm, s.center_y_mm, s.center_z_mm) + a * (sign * s.half_z_mm * mm);
}

// Distance from `p` to the segment [a, b].
Length distanceToSegment(Vec3<Length> const& p, Vec3<Length> const& a, Vec3<Length> const& b) {
    Vec3<Length> const ab = b - a;
    double const len2 = dot(ab, ab).numerical_value_in(mm * mm);
    double t = len2 > 0.0 ? dot(p - a, ab).numerical_value_in(mm * mm) / len2 : 0.0;
    t = std::clamp(t, 0.0, 1.0);
    return magnitude(p - (a + ab * t));
}

struct Body {
    Vec3<Length> bottom;
    Vec3<Length> top;
    Length radius;
};

struct Hit {
    bool overlaps = false;
    Vec3<double> normal{};
    Length penetration{};
    Vec3<Length> contact{};
};

Hit solidOverlap(Body const& b, StructurePrimitive const& s) {
    Hit h;
    h.overlaps = capsuleCapsuleSolidOverlap(b.bottom, b.top, b.radius, s, &h.normal, &h.penetration,
                                            &h.contact);
    return h;
}

Body moved(Body const& b, Vec3<Length> const& by) {
    return Body{b.bottom + by, b.top + by, b.radius};
}

// The contract's relations for any overlap: unit normal, contact on the solid's surface, and the
// body pushed out along the normal by the penetration plus 1e-3 mm no longer overlapping.
void expectOverlapRelations(Body const& b, StructurePrimitive const& s, std::string const& what) {
    SCOPED_TRACE(what);
    Hit const h = solidOverlap(b, s);
    ASSERT_TRUE(h.overlaps);
    EXPECT_NEAR(magnitude(h.normal), 1.0, 1e-12);
    EXPECT_GT(h.penetration, 0.0 * mm);
    EXPECT_QUANTITY_NEAR(distanceToSegment(h.contact, axisEnd(s, -1.0), axisEnd(s, 1.0)),
                         s.radius_mm * mm, 1e-6 * mm);
    Body const out = moved(b, h.normal * (h.penetration + 1e-3 * mm));
    EXPECT_FALSE(solidOverlap(out, s).overlaps);
}

void expectNormalNear(Vec3<double> const& n, Vec3<double> const& want, double tol) {
    EXPECT_NEAR(n.x, want.x, tol);
    EXPECT_NEAR(n.y, want.y, tol);
    EXPECT_NEAR(n.z, want.z, tol);
}

// --- capsuleCapsuleSolidOverlap: classes ---

TEST(CapsuleCapsuleSolidOverlapTest, ABodyBesideTheSideIsPushedOutSideways) {
    StructurePrimitive const s = upright();
    Body const b{mmVec(1300, 0, 1000), mmVec(1300, 0, 3000), 400.0 * mm};
    Hit const h = solidOverlap(b, s);
    ASSERT_TRUE(h.overlaps);
    expectNormalNear(h.normal, {1.0, 0.0, 0.0}, 1e-9);
    EXPECT_QUANTITY_NEAR(h.penetration, 100.0 * mm, 1e-6 * mm);
    expectOverlapRelations(b, s, "beside the side");
}

TEST(CapsuleCapsuleSolidOverlapTest, ABodyAboveTheTopCapIsPushedUp) {
    StructurePrimitive const s = upright();
    Body const b{mmVec(0, 0, 3500 + 1000 + 300), mmVec(0, 0, 6000), 400.0 * mm};
    Hit const h = solidOverlap(b, s);
    ASSERT_TRUE(h.overlaps);
    expectNormalNear(h.normal, {0.0, 0.0, 1.0}, 1e-9);
    EXPECT_QUANTITY_NEAR(h.penetration, 100.0 * mm, 1e-6 * mm);
    expectOverlapRelations(b, s, "above the top cap");
}

TEST(CapsuleCapsuleSolidOverlapTest, ABodyBelowTheBottomCapIsPushedDown) {
    StructurePrimitive const s = upright();
    Body const b{mmVec(0, 0, -3000), mmVec(0, 0, 500 - 1000 - 300), 400.0 * mm};
    Hit const h = solidOverlap(b, s);
    ASSERT_TRUE(h.overlaps);
    expectNormalNear(h.normal, {0.0, 0.0, -1.0}, 1e-9);
    EXPECT_QUANTITY_NEAR(h.penetration, 100.0 * mm, 1e-6 * mm);
    expectOverlapRelations(b, s, "below the bottom cap");
}

TEST(CapsuleCapsuleSolidOverlapTest, ABodyBesideAPitchedCapsuleOverlapsWithTheRelations) {
    for (double const pitch : {0.6, -0.6}) {
        StructurePrimitive const s = capsuleAt(2000.0, -1000.0, 3000.0, 800.0, 1200.0, 1.0, pitch);
        StructureAxes const ax = structureAxes(s);
        // An upright body whose axis passes 1000 mm off the solid's centre along a direction
        // perpendicular to the solid's axis: its axis comes within 1000 mm < 800 + 400 mm.
        Vec3<Length> const mid =
            mmVec(s.center_x_mm, s.center_y_mm, s.center_z_mm) + ax.x * (1000.0 * mm);
        Body const b{mid - mmVec(0, 0, 900), mid + mmVec(0, 0, 900), 400.0 * mm};
        expectOverlapRelations(b, s, "pitch " + std::to_string(pitch));
    }
}

TEST(CapsuleCapsuleSolidOverlapTest, ABodyStandingOnALyingCapsuleIsPushedUp) {
    StructurePrimitive const s =
        capsuleAt(0.0, 0.0, 1000.0, 1000.0, 2000.0, 0.3, std::numbers::pi / 2.0);
    Body const b{mmVec(0, 0, 1000 + 1000 + 400 - 50), mmVec(0, 0, 4000), 400.0 * mm};
    Hit const h = solidOverlap(b, s);
    ASSERT_TRUE(h.overlaps);
    expectNormalNear(h.normal, {0.0, 0.0, 1.0}, 1e-9);
    EXPECT_QUANTITY_NEAR(h.penetration, 50.0 * mm, 1e-6 * mm);
    expectOverlapRelations(b, s, "on a lying capsule");
}

TEST(CapsuleCapsuleSolidOverlapTest, ABodyWhoseAxisIsInsideIsPushedOutByRadiusPlusDepth) {
    StructurePrimitive const s = upright();
    Body const b{mmVec(300, 0, 1500), mmVec(300, 0, 2500), 400.0 * mm};
    Hit const h = solidOverlap(b, s);
    ASSERT_TRUE(h.overlaps);
    expectNormalNear(h.normal, {1.0, 0.0, 0.0}, 1e-9);
    EXPECT_QUANTITY_NEAR(h.penetration, (400.0 + 1000.0 - 300.0) * mm, 1e-6 * mm);
    expectOverlapRelations(b, s, "axis inside");
}

TEST(CapsuleCapsuleSolidOverlapTest, ABodyAxisCrossingTheSolidsAxisIsPushedUp) {
    StructurePrimitive const s = upright();
    Body const b{mmVec(-500, 0, 2000), mmVec(500, 0, 2000), 400.0 * mm};
    Hit const h = solidOverlap(b, s);
    ASSERT_TRUE(h.overlaps);
    expectNormalNear(h.normal, {0.0, 0.0, 1.0}, 0.0);
    EXPECT_QUANTITY_NEAR(h.penetration, 1400.0 * mm, 1e-6 * mm);
    // Axes meeting (d <= 1e-9 mm): contact B + R * z, which need not lie on the surface.
    EXPECT_QUANTITY_NEAR(h.contact.x, 0.0 * mm, 1e-9 * mm);
    EXPECT_QUANTITY_NEAR(h.contact.y, 0.0 * mm, 1e-9 * mm);
    EXPECT_QUANTITY_NEAR(h.contact.z, 3000.0 * mm, 1e-9 * mm);
}

TEST(CapsuleCapsuleSolidOverlapTest, AxesWithinTheMeetThresholdTakeThePlusZStandIn) {
    StructurePrimitive const s = upright();
    for (double const off : {5e-10, 1e-9}) {
        SCOPED_TRACE(off);
        Body const b{mmVec(off, 0, 1500), mmVec(off, 0, 2500), 400.0 * mm};
        Hit const h = solidOverlap(b, s);
        ASSERT_TRUE(h.overlaps);
        expectNormalNear(h.normal, {0.0, 0.0, 1.0}, 0.0);
        EXPECT_QUANTITY_NEAR(h.penetration, 1400.0 * mm, 1e-6 * mm);
        // B lies on the solid's axis below the body's axis point; contact is R above it.
        EXPECT_QUANTITY_NEAR(h.contact.x, 0.0 * mm, 1e-6 * mm);
        EXPECT_QUANTITY_NEAR(h.contact.y, 0.0 * mm, 1e-6 * mm);
        EXPECT_GE(h.contact.z, 1500.0 * mm + 1000.0 * mm);
        EXPECT_LE(h.contact.z, 2500.0 * mm + 1000.0 * mm);
    }
    // Just past the threshold the normal is (A - B) / d again: horizontal.
    Body const past{mmVec(1e-3, 0, 1500), mmVec(1e-3, 0, 2500), 400.0 * mm};
    Hit const h = solidOverlap(past, s);
    ASSERT_TRUE(h.overlaps);
    expectNormalNear(h.normal, {1.0, 0.0, 0.0}, 1e-9);
}

TEST(CapsuleCapsuleSolidOverlapTest, ZeroHalfHeightMatchesTheSphereWithinTheMeetThreshold) {
    StructurePrimitive const cap = capsuleAt(500.0, -300.0, 2000.0, 900.0, 0.0);
    StructurePrimitive ball;
    ball.kind = StructureKind::k_sphere;
    ball.center_x_mm = 500.0;
    ball.center_y_mm = -300.0;
    ball.center_z_mm = 2000.0;
    ball.radius_mm = 900.0;
    for (double const off : {0.0, 5e-10, 1e-9}) {
        SCOPED_TRACE(off);
        Body const b{mmVec(500.0 + off, -300, 1500), mmVec(500.0 + off, -300, 2500), 400.0 * mm};
        Hit const c = solidOverlap(b, cap);
        Hit sp;
        sp.overlaps = capsuleSphereOverlap(b.bottom, b.top, b.radius, ball, &sp.normal,
                                           &sp.penetration, &sp.contact);
        ASSERT_TRUE(sp.overlaps);
        ASSERT_TRUE(c.overlaps);
        expectNormalNear(c.normal, sp.normal, 1e-12);
        EXPECT_QUANTITY_NEAR(c.penetration, sp.penetration, 1e-9 * mm);
        EXPECT_QUANTITY_NEAR(c.contact.x, sp.contact.x, 1e-9 * mm);
        EXPECT_QUANTITY_NEAR(c.contact.y, sp.contact.y, 1e-9 * mm);
        EXPECT_QUANTITY_NEAR(c.contact.z, sp.contact.z, 1e-9 * mm);
    }
}

TEST(CapsuleCapsuleSolidOverlapTest, ASphereBodyBesideTheSideOverlaps) {
    StructurePrimitive const s = upright();
    Body const b{mmVec(1300, 0, 2000), mmVec(1300, 0, 2000), 400.0 * mm};
    Hit const h = solidOverlap(b, s);
    ASSERT_TRUE(h.overlaps);
    expectNormalNear(h.normal, {1.0, 0.0, 0.0}, 1e-9);
    EXPECT_QUANTITY_NEAR(h.penetration, 100.0 * mm, 1e-6 * mm);
    expectOverlapRelations(b, s, "sphere body");
}

// --- boundary ---

TEST(CapsuleCapsuleSolidOverlapTest, TheSumOfRadiiIsAStrictBound) {
    StructurePrimitive const s = upright();
    double const sum = 400.0 + 1000.0;
    Body const inside{mmVec(sum - 1e-3, 0, 1500), mmVec(sum - 1e-3, 0, 2500), 400.0 * mm};
    Body const outside{mmVec(sum + 1e-3, 0, 1500), mmVec(sum + 1e-3, 0, 2500), 400.0 * mm};
    EXPECT_TRUE(solidOverlap(inside, s).overlaps);
    EXPECT_FALSE(solidOverlap(outside, s).overlaps);
}

TEST(CapsuleCapsuleSolidOverlapTest, OutputsAreUntouchedWhenThereIsNoOverlap) {
    StructurePrimitive const s = upright();
    Body const far{mmVec(5000, 0, 1500), mmVec(5000, 0, 2500), 400.0 * mm};
    Vec3<double> n{7.0, 8.0, 9.0};
    Length pen = 42.0 * mm;
    Vec3<Length> c = mmVec(1, 2, 3);
    EXPECT_FALSE(capsuleCapsuleSolidOverlap(far.bottom, far.top, far.radius, s, &n, &pen, &c));
    EXPECT_EQ(n.x, 7.0);
    EXPECT_EQ(n.y, 8.0);
    EXPECT_EQ(n.z, 9.0);
    EXPECT_QUANTITY_EQ(pen, 42.0 * mm);
    EXPECT_QUANTITY_EQ(c.x, 1.0 * mm);
}

// --- relations to the other kinds ---

TEST(CapsuleCapsuleSolidOverlapTest, ZeroHalfHeightEqualsTheSphereOfTheSameCentreAndRadius) {
    StructurePrimitive const cap = capsuleAt(500.0, -300.0, 2000.0, 900.0, 0.0, 0.7, 0.4);
    StructurePrimitive ball;
    ball.kind = StructureKind::k_sphere;
    ball.center_x_mm = cap.center_x_mm;
    ball.center_y_mm = cap.center_y_mm;
    ball.center_z_mm = cap.center_z_mm;
    ball.radius_mm = cap.radius_mm;
    std::vector<Body> const bodies = {
        {mmVec(1500, -300, 1000), mmVec(1500, -300, 3000), 400.0 * mm},
        {mmVec(500, -300, 3100), mmVec(500, -300, 5000), 400.0 * mm},
        {mmVec(-200, 400, 1800), mmVec(-200, 400, 2600), 300.0 * mm},
        {mmVec(800, 0, 2100), mmVec(800, 0, 2100), 500.0 * mm},
    };
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        SCOPED_TRACE(i);
        Body const& b = bodies[i];
        Hit const c = solidOverlap(b, cap);
        Hit sp;
        sp.overlaps = capsuleSphereOverlap(b.bottom, b.top, b.radius, ball, &sp.normal,
                                           &sp.penetration, &sp.contact);
        ASSERT_TRUE(sp.overlaps);
        ASSERT_EQ(c.overlaps, sp.overlaps);
        expectNormalNear(c.normal, sp.normal, 1e-12);
        EXPECT_QUANTITY_NEAR(c.penetration, sp.penetration, 1e-9 * mm);
        EXPECT_QUANTITY_NEAR(c.contact.x, sp.contact.x, 1e-9 * mm);
        EXPECT_QUANTITY_NEAR(c.contact.y, sp.contact.y, 1e-9 * mm);
        EXPECT_QUANTITY_NEAR(c.contact.z, sp.contact.z, 1e-9 * mm);
    }
}

TEST(CapsuleCapsuleSolidOverlapTest, BesideTheMiddleItMatchesACylinderOfTheSameRadiusAndAxis) {
    StructurePrimitive const cap = upright();
    StructurePrimitive cyl;
    cyl.kind = StructureKind::k_frustum;
    cyl.center_x_mm = cap.center_x_mm;
    cyl.center_y_mm = cap.center_y_mm;
    cyl.center_z_mm = cap.center_z_mm;
    cyl.half_z_mm = cap.half_z_mm;
    cyl.radius_mm = cap.radius_mm;
    cyl.top_radius_mm = cap.radius_mm;
    for (double const y : {0.0, 400.0, -600.0}) {
        SCOPED_TRACE(y);
        Body const b{mmVec(1200, y, 1700), mmVec(1200, y, 2300), 400.0 * mm};
        Hit const c = solidOverlap(b, cap);
        Hit f;
        f.overlaps = capsuleFrustumOverlap(b.bottom, b.top, b.radius, cyl, &f.normal,
                                           &f.penetration, &f.contact);
        ASSERT_TRUE(c.overlaps);
        ASSERT_TRUE(f.overlaps);
        expectNormalNear(c.normal, f.normal, 1e-9);
        EXPECT_QUANTITY_NEAR(c.penetration, f.penetration, 1e-9 * mm);
    }
}

TEST(CapsuleStructureOverlapTest, OnACapsuleReturnsWhatTheSolidCapsuleCallReturns) {
    std::vector<StructurePrimitive> const solids = {
        upright(), capsuleAt(2000.0, -1000.0, 3000.0, 800.0, 1200.0, 1.0, 0.6)};
    std::vector<Body> const bodies = {
        {mmVec(1300, 0, 1000), mmVec(1300, 0, 3000), 400.0 * mm},
        {mmVec(300, 0, 1500), mmVec(300, 0, 2500), 400.0 * mm},
        {mmVec(2500, -500, 2000), mmVec(2500, -500, 4000), 400.0 * mm},
        {mmVec(9000, 0, 1000), mmVec(9000, 0, 3000), 400.0 * mm},
    };
    for (StructurePrimitive const& s : solids) {
        for (Body const& b : bodies) {
            Hit const want = solidOverlap(b, s);
            Hit got;
            got.overlaps = capsuleStructureOverlap(b.bottom, b.top, b.radius, s, &got.normal,
                                                   &got.penetration, &got.contact);
            ASSERT_EQ(got.overlaps, want.overlaps);
            if (!want.overlaps) continue;
            EXPECT_EQ(got.normal.x, want.normal.x);
            EXPECT_EQ(got.normal.y, want.normal.y);
            EXPECT_EQ(got.normal.z, want.normal.z);
            EXPECT_QUANTITY_EQ(got.penetration, want.penetration);
            EXPECT_QUANTITY_EQ(got.contact.x, want.contact.x);
            EXPECT_QUANTITY_EQ(got.contact.y, want.contact.y);
            EXPECT_QUANTITY_EQ(got.contact.z, want.contact.z);
        }
    }
}

// --- ropePivotAxis (capsule) ---

constexpr double k_rope_mm = 15.0;
Vec3<double> const k_far{-5000.0, 0.0, 0.0};
Vec3<double> const k_owner{5000.0, 100.0, 0.0};

TEST(RopePivotAxisCapsuleTest, TheRoundAxisIsTheCapsulesAxisFromItsLowerEnd) {
    for (double const yaw : {0.0, 1.0, -2.5}) {
        for (double const pitch : {0.0, 0.6, -0.6, std::numbers::pi / 2.0}) {
            SCOPED_TRACE(::testing::Message() << "yaw " << yaw << " pitch " << pitch);
            StructurePrimitive const s =
                capsuleAt(100.0, -200.0, 3000.0, 700.0, 1100.0, yaw, pitch);
            std::optional<RopeAxis> const axis =
                ropePivotAxis(s, RopePivotKind::k_round, 0, k_far, k_owner, k_far, k_rope_mm);
            ASSERT_TRUE(axis.has_value());
            Vec3<double> const a = structureAxes(s).z;
            expectNormalNear(axis->direction, a, 1e-12);
            EXPECT_NEAR(axis->origin_mm.x, s.center_x_mm - s.half_z_mm * a.x, 1e-9);
            EXPECT_NEAR(axis->origin_mm.y, s.center_y_mm - s.half_z_mm * a.y, 1e-9);
            EXPECT_NEAR(axis->origin_mm.z, s.center_z_mm - s.half_z_mm * a.z, 1e-9);
            EXPECT_DOUBLE_EQ(axis->extent_min_mm, 0.0);
            EXPECT_DOUBLE_EQ(axis->extent_max_mm, 2.0 * s.half_z_mm);
            EXPECT_DOUBLE_EQ(axis->radius_mm, s.radius_mm + k_rope_mm);
        }
    }
}

TEST(RopePivotAxisCapsuleTest, RollDoesNotChangeTheAxis) {
    StructurePrimitive const plain = capsuleAt(0.0, 0.0, 2000.0, 700.0, 1100.0, 1.0, 0.6, 0.0);
    StructurePrimitive const rolled = capsuleAt(0.0, 0.0, 2000.0, 700.0, 1100.0, 1.0, 0.6, 1.3);
    std::optional<RopeAxis> const a =
        ropePivotAxis(plain, RopePivotKind::k_round, 0, k_far, k_owner, k_far, k_rope_mm);
    std::optional<RopeAxis> const b =
        ropePivotAxis(rolled, RopePivotKind::k_round, 0, k_far, k_owner, k_far, k_rope_mm);
    ASSERT_TRUE(a.has_value());
    ASSERT_TRUE(b.has_value());
    EXPECT_EQ(a->direction.x, b->direction.x);
    EXPECT_EQ(a->direction.y, b->direction.y);
    EXPECT_EQ(a->direction.z, b->direction.z);
    EXPECT_EQ(a->origin_mm.x, b->origin_mm.x);
    EXPECT_EQ(a->origin_mm.y, b->origin_mm.y);
    EXPECT_EQ(a->origin_mm.z, b->origin_mm.z);
    EXPECT_EQ(a->radius_mm, b->radius_mm);
}

TEST(RopePivotAxisCapsuleTest, AnEdgePivotOrAnotherFeatureHasNoAxis) {
    StructurePrimitive const s = upright();
    EXPECT_FALSE(
        ropePivotAxis(s, RopePivotKind::k_edge, 0, k_far, k_owner, k_far, k_rope_mm).has_value());
    EXPECT_FALSE(
        ropePivotAxis(s, RopePivotKind::k_round, 1, k_far, k_owner, k_far, k_rope_mm).has_value());
}

// --- updateRopePivots (capsule) ---

double ropeRadiusMm() {
    return extension<weapon::Grapple>(weapon::WeaponType::k_grapple)
        ->rope_radius.numerical_value_in(mm);
}

// A flat 100 m square floor at z = 0.
GameMap flatMapWith(std::vector<StructurePrimitive> structures) {
    GameMap map;
    map.width_m = 100.0;
    map.depth_m = 100.0;
    map.cell_size_m = 50.0;
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {0.0f, 0.0f, 0.0f, 0.0f};
    layer.normals_xyz_m = {0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1};
    map.layers.push_back(layer);
    map.structures = std::move(structures);
    return map;
}

// A rope whose far end is immovable and on no map structure (k_world with an out-of-range id).
AgentGrapple fixedRope() {
    AgentGrapple g;
    g.phase = GrapplePhase::k_attached;
    g.target = GrappleTargetKind::k_world;
    g.target_id = 999;
    return g;
}

RopeUpdate update(AgentGrapple* g, Vec3<Length> const& owner, Vec3<Length> const& far,
                  GameMap const& map) {
    return updateRopePivots(g, owner, far, map, map.structures);
}

// An upright capsule rock at x = 5 m: axis z in [1500, 4500] mm, radius 1000 mm.
StructurePrimitive rock() { return capsuleAt(5000.0, 0.0, 3000.0, 1000.0, 1500.0); }

TEST(UpdateRopePivotsCapsuleTest, ALegRoundTheMiddleWrapsARoundPivotNamingTheCapsule) {
    GameMap const map = flatMapWith({rock()});
    AgentGrapple g = fixedRope();
    ASSERT_EQ(update(&g, mmVec(0, 300, 3000), mmVec(10'000, 0, 3000), map), RopeUpdate::k_intact);
    ASSERT_EQ(g.pivot_count, 1);
    EXPECT_EQ(g.pivots[0].kind, RopePivotKind::k_round);
    EXPECT_EQ(g.pivots[0].structure, 0);
    EXPECT_EQ(g.pivots[0].feature, 0);
}

TEST(UpdateRopePivotsCapsuleTest, ALegGrazingNearAnEndBendsAtAPoint) {
    GameMap const map = flatMapWith({rock()});
    AgentGrapple g = fixedRope();
    // Level with the axis's upper end plus 100 mm: the contact projects beyond the band.
    ASSERT_EQ(update(&g, mmVec(0, 300, 4600), mmVec(10'000, 0, 4600), map), RopeUpdate::k_intact);
    ASSERT_GE(g.pivot_count, 1);
    EXPECT_EQ(g.pivots[0].kind, RopePivotKind::k_point);
    EXPECT_EQ(g.pivots[0].structure, 0);
}

TEST(UpdateRopePivotsCapsuleTest, ACapsuleNoTallerThanTheRopeRadiusBendsAtAPoint) {
    for (double const half_z : {0.0, ropeRadiusMm()}) {
        SCOPED_TRACE(half_z);
        GameMap const map = flatMapWith({capsuleAt(5000.0, 0.0, 3000.0, 1000.0, half_z)});
        AgentGrapple g = fixedRope();
        ASSERT_EQ(update(&g, mmVec(0, 300, 3000), mmVec(10'000, 0, 3000), map),
                  RopeUpdate::k_intact);
        ASSERT_GE(g.pivot_count, 1);
        EXPECT_EQ(g.pivots[0].kind, RopePivotKind::k_point);
        EXPECT_EQ(g.pivots[0].structure, 0);
    }
}

TEST(UpdateRopePivotsCapsuleTest, MovingTheOwnerBackToAStraightLineUnwrapsTheRoundPivot) {
    GameMap const map = flatMapWith({rock()});
    AgentGrapple g = fixedRope();
    Vec3<Length> const far = mmVec(10'000, 0, 3000);
    ASSERT_EQ(update(&g, mmVec(0, 300, 3000), far, map), RopeUpdate::k_intact);
    ASSERT_EQ(g.pivot_count, 1);
    ASSERT_EQ(g.pivots[0].kind, RopePivotKind::k_round);
    // Swing the owner out on the side the rope wraps until the straight line clears the rock.
    for (double y = 300.0; y <= 3000.0; y += 50.0) {
        ASSERT_EQ(update(&g, mmVec(0, y, 3000), far, map), RopeUpdate::k_intact) << "y " << y;
    }
    EXPECT_EQ(g.pivot_count, 0);
}

}  // namespace
}  // namespace unbound
