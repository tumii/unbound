/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <span>
#include <vector>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/surface_contact.hpp"
#include "src/unbound/world/pipe_bend.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// capsuleArcOverlap on a sloped arc and capsuleBendOverlap, as relations to the level arc's
// in-plane solve (collision.hpp): the sloped normal/penetration formulas, the bend's meridian
// lift, its end planes, a bowl's axis and the far-away miss.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_pi = std::numbers::pi;
constexpr double k_pipe_r = 6000.0;
constexpr double k_wall = 300.0;
constexpr double k_len = 20000.0;
constexpr double k_corner_r = 20000.0;
constexpr double k_cz = 6000.0;
constexpr double k_body_r = 300.0;
constexpr double k_body_h = 1200.0;  // axis length bottom to top

Vec3<Length> pos(double x, double y, double z) { return {x * mm, y * mm, z * mm}; }

StructurePrimitive halfPipe(double slope) {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.center_z_mm = k_cz;
    s.radius_mm = k_pipe_r;
    s.thickness_mm = k_wall;
    s.sweep_start_rad = -k_pi / 2.0;
    s.sweep_rad = k_pi;
    s.length_mm = k_len;
    s.arc_concave = true;
    s.slope = slope;
    return s;
}

StructurePrimitive corner(double yaw, double bend_rad) {
    StructurePrimitive s = halfPipe(0.0);
    s.kind = StructureKind::k_bend;
    s.length_mm = 0.0;
    s.center_x_mm = 1000.0;
    s.center_y_mm = -2000.0;
    s.yaw_rad = yaw;
    s.bend_radius_mm = k_corner_r;
    s.bend_rad = bend_rad;
    return s;
}

StructurePrimitive bowl() {
    StructurePrimitive s = corner(0.4, k_pi);
    s.bend_radius_mm = 0.0;
    s.sweep_start_rad = 0.0;
    s.sweep_rad = k_pi / 2.0;
    return s;
}

struct Hit {
    bool hit = false;
    Vec3<double> normal{};
    Length penetration{};
    Vec3<Length> contact{};
};

// An upright capsule with its axis bottom at (x, y, z).
Hit arcAt(StructurePrimitive const& arc, double x, double y, double z) {
    Hit h;
    h.hit = capsuleArcOverlap(pos(x, y, z), pos(x, y, z + k_body_h), k_body_r * mm, arc, &h.normal,
                              &h.penetration, &h.contact);
    return h;
}
Hit bendAt(StructurePrimitive const& bend, double x, double y, double z) {
    Hit h;
    h.hit = capsuleBendOverlap(pos(x, y, z), pos(x, y, z + k_body_h), k_body_r * mm, bend,
                               &h.normal, &h.penetration, &h.contact);
    return h;
}

// Axis-bottom positions (local x, z) around the half-pipe's section that touch it: on the floor,
// against the +x wall, against the -x wall, under the outer shell, and buried in the floor wall.
struct Probe {
    char const* name;
    double x;
    double z;
};
std::vector<Probe> sectionProbes() {
    double const floor_z = k_cz - k_pipe_r;
    return {
        {"floor", 0.0, floor_z + k_body_r - 40.0},
        {"floor off-centre", 1500.0, floor_z + 450.0},
        {"+x wall", k_pipe_r - k_body_r + 30.0, k_cz - 600.0},
        {"-x wall", -(k_pipe_r - k_body_r + 30.0), k_cz - 600.0},
        {"under the shell", 0.0, floor_z - k_wall - k_body_r - k_body_h + 50.0},
        {"inside the wall", 0.0, floor_z - k_wall / 2.0},
    };
}

}  // namespace

// --- sloped arc ---

TEST(SlopedArcOverlap, InsideTheExtrusionIsTheLevelSolveShearedOntoTheTrueNormal) {
    StructurePrimitive const level = halfPipe(0.0);
    for (double slope : {1.0 / 3.0, -1.0 / 3.0}) {
        StructurePrimitive const sloped = halfPipe(slope);
        for (double y : {0.0, 4000.0, -7000.0}) {
            for (Probe const& p : sectionProbes()) {
                Hit const l = arcAt(level, p.x, y, p.z);
                Hit const h = arcAt(sloped, p.x, y, p.z + slope * y);
                ASSERT_TRUE(l.hit) << p.name;
                ASSERT_TRUE(h.hit) << p.name << " slope " << slope << " y " << y;
                double const k = std::sqrt(1.0 + slope * slope * l.normal.z * l.normal.z);
                EXPECT_NEAR(h.normal.x, l.normal.x / k, 1e-9) << p.name;
                EXPECT_NEAR(h.normal.y, -slope * l.normal.z / k, 1e-9) << p.name;
                EXPECT_NEAR(h.normal.z, l.normal.z / k, 1e-9) << p.name;
                EXPECT_QUANTITY_NEAR(h.penetration, l.penetration / k, 1e-6 * mm) << p.name;
                EXPECT_QUANTITY_NEAR(h.contact.x, l.contact.x, 1e-6 * mm) << p.name;
                EXPECT_QUANTITY_NEAR(h.contact.y, l.contact.y, 1e-6 * mm) << p.name;
                EXPECT_QUANTITY_NEAR(h.contact.z, l.contact.z + slope * y * mm, 1e-6 * mm)
                    << p.name;
            }
        }
    }
}

TEST(SlopedArcOverlap, AFloorContactPointsDownhill) {
    for (double slope : {1.0 / 3.0, -1.0 / 3.0}) {
        StructurePrimitive const arc = halfPipe(slope);
        double const y = 3000.0;
        Hit const h = arcAt(arc, 0.0, y, k_cz - k_pipe_r + k_body_r - 40.0 + slope * y);
        ASSERT_TRUE(h.hit) << slope;
        EXPECT_GT(h.normal.z, 0.9) << slope;
        EXPECT_LT(h.normal.y * slope, 0.0) << slope;  // a component along -y * sign(slope)
        EXPECT_NEAR(std::hypot(h.normal.x, h.normal.y, h.normal.z), 1.0, 1e-9);
    }
}

TEST(SlopedArcOverlap, BeyondAnEndIsTheLevelSolveAgainstTheLiftedEndSection) {
    StructurePrimitive const level = halfPipe(0.0);
    for (double slope : {1.0 / 3.0, -1.0 / 3.0}) {
        StructurePrimitive const sloped = halfPipe(slope);
        for (double sign : {1.0, -1.0}) {
            double const y = sign * (k_len / 2.0 + 120.0);
            double const lift = slope * sign * k_len / 2.0;
            double const z = k_cz - k_pipe_r - k_wall / 2.0;  // level with the floor wall
            Hit const l = arcAt(level, 0.0, y, z);
            Hit const h = arcAt(sloped, 0.0, y, z + lift);
            ASSERT_TRUE(l.hit);
            ASSERT_TRUE(h.hit) << slope << " end " << sign;
            EXPECT_NEAR(h.normal.x, l.normal.x, 1e-9);
            EXPECT_NEAR(h.normal.y, l.normal.y, 1e-9);
            EXPECT_NEAR(h.normal.z, l.normal.z, 1e-9);
            EXPECT_QUANTITY_NEAR(h.penetration, l.penetration, 1e-6 * mm);
            EXPECT_QUANTITY_NEAR(h.contact.z, l.contact.z + lift * mm, 1e-6 * mm);
        }
    }
}

TEST(SlopedArcOverlap, FarOutsideTheShellMissesAndLeavesTheOutputsAlone) {
    StructurePrimitive const arc = halfPipe(1.0 / 3.0);
    Vec3<double> normal{7.0, 7.0, 7.0};
    Length penetration = 9.0 * mm;
    EXPECT_FALSE(capsuleArcOverlap(pos(0.0, 0.0, -5000.0), pos(0.0, 0.0, -3800.0), k_body_r * mm,
                                   arc, &normal, &penetration, nullptr));
    EXPECT_EQ(normal.x, 7.0);
    EXPECT_QUANTITY_EQ(penetration, 9.0 * mm);
    // The level floor height a long way up a 1/3 slope lies in the open bore.
    EXPECT_FALSE(arcAt(arc, 0.0, 9000.0, k_cz - k_pipe_r - 1500.0 - k_body_h).hit);
}

// --- bend ---

TEST(BendOverlap, InRangeIsTheArcSolveInTheMeridianPlaneLifted) {
    std::vector<StructurePrimitive> const bends = {corner(0.4, k_pi / 2.0), bowl()};
    StructurePrimitive section = halfPipe(0.0);
    section.center_z_mm = 0.0;
    section.length_mm = 100000.0;
    for (StructurePrimitive const& b : bends) {
        double const phi = 0.7;
        double const ux = std::cos(b.yaw_rad + phi);
        double const uy = std::sin(b.yaw_rad + phi);
        for (Probe const& p : sectionProbes()) {
            if (b.bend_radius_mm == 0.0 && p.x < 0.0) continue;  // a u-side bowl has no -s half
            double const d = b.bend_radius_mm + p.x;
            double const x = b.center_x_mm + d * ux;
            double const y = b.center_y_mm + d * uy;
            BendMeridian const m = bendMeridianAt(b, x, y);
            ASSERT_TRUE(m.in_range);
            Hit const a = arcAt(section, m.s_mm, 0.0, p.z - k_cz);
            Hit const h = bendAt(b, x, y, p.z);
            ASSERT_EQ(h.hit, a.hit) << p.name << " R " << b.bend_radius_mm;
            if (!a.hit) continue;
            EXPECT_QUANTITY_NEAR(h.penetration, a.penetration, 1e-6 * mm) << p.name;
            EXPECT_NEAR(h.normal.x, a.normal.x * ux, 1e-9) << p.name;
            EXPECT_NEAR(h.normal.y, a.normal.x * uy, 1e-9) << p.name;
            EXPECT_NEAR(h.normal.z, a.normal.z, 1e-9) << p.name;
            double const cs = a.contact.x.numerical_value_in(mm);
            EXPECT_QUANTITY_NEAR(h.contact.x, (b.center_x_mm + (b.bend_radius_mm + cs) * ux) * mm,
                                 1e-6 * mm)
                << p.name;
            EXPECT_QUANTITY_NEAR(h.contact.y, (b.center_y_mm + (b.bend_radius_mm + cs) * uy) * mm,
                                 1e-6 * mm)
                << p.name;
            EXPECT_QUANTITY_NEAR(h.contact.z, a.contact.z + k_cz * mm, 1e-6 * mm) << p.name;
        }
    }
}

TEST(BendOverlap, TheFloorPushesUpTheOuterWallInwardAndTheInnerWallOutward) {
    StructurePrimitive const c = corner(0.0, k_pi / 2.0);
    double const phi = k_pi / 4.0;
    auto at = [&](double s, double z) {
        double const d = k_corner_r + s;
        return bendAt(c, c.center_x_mm + d * std::cos(phi), c.center_y_mm + d * std::sin(phi), z);
    };
    // Radially outward from the bend axis at phi.
    double const ox = std::cos(phi);
    double const oy = std::sin(phi);
    Hit const floor = at(0.0, k_cz - k_pipe_r + k_body_r - 40.0);
    ASSERT_TRUE(floor.hit);
    EXPECT_GT(floor.normal.z, 0.999);
    Hit const outer = at(k_pipe_r - k_body_r + 30.0, k_cz - 600.0);
    ASSERT_TRUE(outer.hit);
    EXPECT_LT(outer.normal.x * ox + outer.normal.y * oy, -0.9);  // back toward the axis
    Hit const inner = at(-(k_pipe_r - k_body_r + 30.0), k_cz - 600.0);
    ASSERT_TRUE(inner.hit);
    EXPECT_GT(inner.normal.x * ox + inner.normal.y * oy, 0.9);  // away from the axis
}

TEST(BendOverlap, JustPastEitherEndPlaneTouchesThatEndSection) {
    StructurePrimitive c = corner(0.0, k_pi / 2.0);
    c.center_x_mm = 0.0;
    c.center_y_mm = 0.0;
    double const z = k_cz - k_pipe_r - k_wall / 2.0;  // level with the floor wall
    double const gap = 100.0;
    // Behind phi = 0 (the plane along +x): -y of it.
    Hit const start = bendAt(c, k_corner_r, -gap, z);
    ASSERT_TRUE(start.hit);
    EXPECT_NEAR(start.normal.y, -1.0, 1e-9);
    EXPECT_QUANTITY_NEAR(start.penetration, (k_body_r - gap) * mm, 1e-6 * mm);
    // Past phi = pi/2 (the plane along +y): -x of it.
    Hit const end = bendAt(c, -gap, k_corner_r, z);
    ASSERT_TRUE(end.hit);
    EXPECT_NEAR(end.normal.x, -1.0, 1e-9);
    EXPECT_QUANTITY_NEAR(end.penetration, (k_body_r - gap) * mm, 1e-6 * mm);
    // Further than the capsule radius from either plane: no contact.
    EXPECT_FALSE(bendAt(c, k_corner_r, -(k_body_r + 50.0), z).hit);
    EXPECT_FALSE(bendAt(c, -(k_body_r + 50.0), k_corner_r, z).hit);
}

TEST(BendOverlap, OnABowlsAxisTheFloorPushesUp) {
    StructurePrimitive const b = bowl();
    double const sink = 20.0;
    Hit const h = bendAt(b, b.center_x_mm, b.center_y_mm, k_cz - k_pipe_r + k_body_r - sink);
    ASSERT_TRUE(h.hit);
    EXPECT_NEAR(h.normal.z, 1.0, 1e-9);
    EXPECT_QUANTITY_NEAR(h.penetration, sink * mm, 1e-6 * mm);
}

TEST(BendOverlap, FarAwayMissesAndLeavesTheOutputsAlone) {
    for (StructurePrimitive const& b : {corner(0.4, k_pi / 2.0), bowl()}) {
        Vec3<double> normal{7.0, 7.0, 7.0};
        Length penetration = 9.0 * mm;
        Vec3<Length> contact = pos(1.0, 2.0, 3.0);
        EXPECT_FALSE(capsuleBendOverlap(pos(90000.0, 0.0, 0.0), pos(90000.0, 0.0, 1200.0),
                                        k_body_r * mm, b, &normal, &penetration, &contact));
        EXPECT_EQ(normal.x, 7.0);
        EXPECT_QUANTITY_EQ(penetration, 9.0 * mm);
        EXPECT_QUANTITY_EQ(contact.z, 3.0 * mm);
    }
}

TEST(BendOverlap, RotatingTheYawAndTheCapsuleTogetherRotatesTheResult) {
    StructurePrimitive const base = corner(0.3, 2.0 * k_pi / 3.0);
    for (double alpha : {0.5, -2.0}) {
        StructurePrimitive turned = base;
        turned.yaw_rad += alpha;
        double const ca = std::cos(alpha);
        double const sa = std::sin(alpha);
        for (double phi : {-0.05, 0.4, 1.2, 2.0 * k_pi / 3.0 + 0.01}) {
            for (Probe const& p : sectionProbes()) {
                double const d = k_corner_r + p.x;
                double const dx = d * std::cos(base.yaw_rad + phi);
                double const dy = d * std::sin(base.yaw_rad + phi);
                Hit const a = bendAt(base, base.center_x_mm + dx, base.center_y_mm + dy, p.z);
                Hit const b = bendAt(turned, base.center_x_mm + ca * dx - sa * dy,
                                     base.center_y_mm + sa * dx + ca * dy, p.z);
                ASSERT_EQ(a.hit, b.hit) << p.name << " phi " << phi;
                if (!a.hit) continue;
                EXPECT_QUANTITY_NEAR(b.penetration, a.penetration, 1e-6 * mm) << p.name;
                EXPECT_NEAR(b.normal.x, ca * a.normal.x - sa * a.normal.y, 1e-9) << p.name;
                EXPECT_NEAR(b.normal.y, sa * a.normal.x + ca * a.normal.y, 1e-9) << p.name;
                EXPECT_NEAR(b.normal.z, a.normal.z, 1e-9) << p.name;
            }
        }
    }
}

TEST(BendOverlap, TheStructureDispatchRoutesABend) {
    StructurePrimitive const c = corner(0.0, k_pi / 2.0);
    double const x = c.center_x_mm + k_corner_r * std::cos(0.5);
    double const y = c.center_y_mm + k_corner_r * std::sin(0.5);
    double const z = k_cz - k_pipe_r + k_body_r - 40.0;
    Hit const direct = bendAt(c, x, y, z);
    Vec3<double> normal{};
    Length penetration{};
    ASSERT_TRUE(capsuleStructureOverlap(pos(x, y, z), pos(x, y, z + k_body_h), k_body_r * mm, c,
                                        &normal, &penetration, nullptr));
    ASSERT_TRUE(direct.hit);
    EXPECT_QUANTITY_EQ(penetration, direct.penetration);
    EXPECT_EQ(normal.z, direct.normal.z);
}

// --- a -u-side bowl (every start bowl, every mirrored end bowl) ---

namespace {

// A -u-side half-turn bowl: section angles [-pi/2, 0], material on the -u side of its axis.
StructurePrimitive minusUBowl(double yaw) {
    StructurePrimitive s = bowl();
    s.yaw_rad = yaw;
    s.sweep_start_rad = -k_pi / 2.0;
    s.sweep_rad = k_pi / 2.0;
    return s;
}

// The level arc with `b`'s own cross-section, its local frame the in-plane (s, z - center_z).
StructurePrimitive sectionArcOf(StructurePrimitive b) {
    b.kind = StructureKind::k_arc;
    b.center_x_mm = 0.0;
    b.center_y_mm = 0.0;
    b.center_z_mm = 0.0;
    b.yaw_rad = 0.0;
    b.length_mm = 100000.0;
    b.bend_radius_mm = 0.0;
    b.bend_rad = 0.0;
    return b;
}

}  // namespace

TEST(MinusUBowlOverlap, InRangeIsTheArcSolveAtNegativeS) {
    for (StructurePrimitive b : {minusUBowl(0.4), minusUBowl(-2.0)}) {
        b.arc_edge = ArcEdge::k_rounded;
        StructurePrimitive const section = sectionArcOf(b);
        for (double phi : {0.3, 1.5, 2.9}) {
            double const ux = std::cos(b.yaw_rad + phi);
            double const uy = std::sin(b.yaw_rad + phi);
            for (Probe const& p : sectionProbes()) {
                double const s = -std::abs(p.x);  // the -u half carries the section
                double const x = b.center_x_mm + s * ux;
                double const y = b.center_y_mm + s * uy;
                BendMeridian const m = bendMeridianAt(b, x, y);
                ASSERT_TRUE(m.in_range) << p.name;
                Hit const a = arcAt(section, m.s_mm, 0.0, p.z - k_cz);
                Hit const h = bendAt(b, x, y, p.z);
                ASSERT_EQ(h.hit, a.hit) << p.name << " phi " << phi;
                if (!a.hit) continue;
                EXPECT_QUANTITY_NEAR(h.penetration, a.penetration, 1e-6 * mm) << p.name;
                EXPECT_NEAR(h.normal.x, a.normal.x * m.u_x, 1e-9) << p.name;
                EXPECT_NEAR(h.normal.y, a.normal.x * m.u_y, 1e-9) << p.name;
                EXPECT_NEAR(h.normal.z, a.normal.z, 1e-9) << p.name;
            }
        }
    }
}

TEST(MinusUBowlOverlap, TheFloorPushesUpAndTheWallBackTowardTheAxis) {
    StructurePrimitive const b = minusUBowl(0.0);
    double const psi = 3.0 * k_pi / 2.0;  // the -u side at phi = pi/2: world -y of the axis
    Hit const floor = bendAt(b, b.center_x_mm + 1500.0 * std::cos(psi),
                             b.center_y_mm + 1500.0 * std::sin(psi), k_cz - k_pipe_r + 450.0);
    ASSERT_TRUE(floor.hit);
    EXPECT_GT(floor.normal.z, 0.9);
    double const d = k_pipe_r - k_body_r + 30.0;
    Hit const wall = bendAt(b, b.center_x_mm + d * std::cos(psi), b.center_y_mm + d * std::sin(psi),
                            k_cz - 600.0);
    ASSERT_TRUE(wall.hit);
    EXPECT_GT(wall.normal.y, 0.9);  // back toward the axis, +y
}

TEST(MinusUBowlOverlap, JustPastTheJoinPlaneTouchesTheEndSections) {
    // yaw 0: the material lies at y <= 0; both end sections are in the plane y = 0, the phi = 0
    // one at -x of the axis and the phi = pi one at +x.
    StructurePrimitive b = minusUBowl(0.0);
    b.center_x_mm = 0.0;
    b.center_y_mm = 0.0;
    double const s = 3000.0;
    double const z = k_cz - std::sqrt(std::pow(k_pipe_r + k_wall / 2.0, 2) - s * s);  // in the wall
    double const gap = 100.0;
    for (double x : {-s, s}) {
        Hit const h = bendAt(b, x, gap, z);
        ASSERT_TRUE(h.hit) << x;
        EXPECT_NEAR(h.normal.y, 1.0, 1e-9) << x;
        EXPECT_QUANTITY_NEAR(h.penetration, (k_body_r - gap) * mm, 1e-6 * mm) << x;
        EXPECT_FALSE(bendAt(b, x, k_body_r + 50.0, z).hit) << x;
    }
}

TEST(MinusUBowlOverlap, OnTheAxisTheFloorPushesUp) {
    StructurePrimitive const b = minusUBowl(0.4);
    double const sink = 20.0;
    Hit const h = bendAt(b, b.center_x_mm, b.center_y_mm, k_cz - k_pipe_r + k_body_r - sink);
    ASSERT_TRUE(h.hit);
    EXPECT_NEAR(h.normal.z, 1.0, 1e-9);
    EXPECT_QUANTITY_NEAR(h.penetration, sink * mm, 1e-6 * mm);
}

TEST(MinusUBowlOverlap, ItIsTheUBowlTurnedHalfAWay) {
    // The -u bowl at yaw is the same solid as the u bowl at yaw + pi (sections mirrored): every
    // capsule gets the same result. R = 0 here; the corner cases above cover R > 0.
    StructurePrimitive const minus = minusUBowl(0.4);
    StructurePrimitive u = bowl();
    u.yaw_rad = 0.4 + k_pi;
    u.sweep_start_rad = 0.0;
    for (double psi : {0.2, 1.7, 3.3, 4.9}) {
        for (Probe const& p : sectionProbes()) {
            double const d = std::abs(p.x) + 200.0;
            double const x = minus.center_x_mm + d * std::cos(minus.yaw_rad + psi);
            double const y = minus.center_y_mm + d * std::sin(minus.yaw_rad + psi);
            Hit const a = bendAt(minus, x, y, p.z);
            Hit const c = bendAt(u, x, y, p.z);
            ASSERT_EQ(a.hit, c.hit) << p.name << " psi " << psi;
            if (!a.hit) continue;
            EXPECT_QUANTITY_NEAR(a.penetration, c.penetration, 1e-6 * mm) << p.name;
            EXPECT_NEAR(a.normal.x, c.normal.x, 1e-9) << p.name;
            EXPECT_NEAR(a.normal.y, c.normal.y, 1e-9) << p.name;
            EXPECT_NEAR(a.normal.z, c.normal.z, 1e-9) << p.name;
        }
    }
}

// --- the bounding-sphere reject never drops a contact ---

TEST(PipeContactQuery, NeverMissesAContactTheExactTestFinds) {
    StructurePrimitive up = halfPipe(1.0 / 3.0);
    up.length_mm = 200000.0;
    up.yaw_rad = 0.6;
    StructurePrimitive down = up;
    down.slope = -1.0 / 3.0;
    StructurePrimitive rounded_corner = corner(0.4, 3.0 * k_pi / 2.0);
    rounded_corner.arc_edge = ArcEdge::k_rounded;
    std::vector<StructurePrimitive> const shapes = {
        up, down, rounded_corner, corner(-1.0, 2.0 * k_pi), bowl(), minusUBowl(0.4)};
    std::mt19937 rng(17);
    std::uniform_real_distribution<double> unit(-1.0, 1.0);
    for (std::size_t i = 0; i < shapes.size(); ++i) {
        StructurePrimitive const& s = shapes[i];
        double const half_y = s.length_mm / 2.0;
        double const reach = s.bend_radius_mm + k_pipe_r + k_wall + k_body_r + 200.0;
        double const ca = std::cos(s.yaw_rad);
        double const sa = std::sin(s.yaw_rad);
        int hits = 0;
        for (int n = 0; n < 6000; ++n) {
            // Local samples biased to the extremes: the far ends of a long pipe, the outer rim.
            double const ly = half_y > 0.0
                                  ? (unit(rng) > 0.0 ? 1.0 : -1.0) * half_y + unit(rng) * (reach)
                                  : unit(rng) * reach;
            double const lx = unit(rng) * reach;
            double const lz = s.slope * std::clamp(ly, -half_y, half_y) + unit(rng) * reach;
            double const x = s.center_x_mm + ca * lx - sa * ly;
            double const y = s.center_y_mm + sa * lx + ca * ly;
            double const z = s.center_z_mm + lz - k_body_h / 2.0;
            Vec3<double> normal{};
            Length penetration{};
            bool const exact =
                capsuleStructureOverlap(pos(x, y, z), pos(x, y, z + k_body_h), k_body_r * mm, s,
                                        &normal, &penetration, nullptr);
            std::span<StructurePrimitive const> const one(&s, 1);
            bool const queried =
                !queryStructureContacts(one, pos(x, y, z), pos(x, y, z + k_body_h), k_body_r * mm)
                     .empty();
            EXPECT_EQ(queried, exact) << "shape " << i << " at " << x << ", " << y << ", " << z;
            hits += exact ? 1 : 0;
        }
        EXPECT_GT(hits, 0) << "shape " << i;
    }
}

}  // namespace unbound
