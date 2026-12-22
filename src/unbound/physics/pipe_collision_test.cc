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

// --- the arc's band boundary: where a capsule stops reaching the pipe ---
//
// A convex half-pipe (sweep [0, pi] from below the axis toward +x, so +x at local z = 0 is mid
// sweep) of ride radius 2000 and wall 200: its solid lies in the radial band [1800, 2000], its
// lips centred at radius 1900 on the local z axis. Each case pairs a capsule 1 mm inside reach
// (true) with one 1 mm out of reach (false, outputs untouched).

namespace {

constexpr double k_band_hi = 2000.0;
constexpr double k_band_lo = 1800.0;
constexpr double k_band_mid = 1900.0;
constexpr double k_half_t = 100.0;
constexpr double k_band_half_len = 2000.0;
constexpr double k_reach = 300.0;

StructurePrimitive bandArc(double slope, ArcEdge edge) {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.radius_mm = k_band_hi;
    s.thickness_mm = 200.0;
    s.arc_concave = false;
    s.sweep_start_rad = 0.0;
    s.sweep_rad = k_pi;
    s.length_mm = 2.0 * k_band_half_len;
    s.slope = slope;
    s.arc_edge = edge;
    return s;
}

struct BandCase {
    double slope;
    ArcEdge edge;
};
std::vector<BandCase> bandCases() {
    return {{0.0, ArcEdge::k_straight},
            {0.0, ArcEdge::k_rounded},
            {0.2, ArcEdge::k_straight},
            {0.2, ArcEdge::k_rounded}};
}

// The capsule axis from local (x, y, bz) to (x, y, tz) with the given radius, the section at y
// lifted by the arc's slope; the outputs start at sentinels.
Hit bandAt(StructurePrimitive const& arc, double x, double y, double bz, double tz, double r) {
    Hit h;
    h.normal = {7.0, 7.0, 7.0};
    h.penetration = 9.0 * mm;
    h.contact = pos(5.0, 5.0, 5.0);
    double const lift = arc.slope * std::clamp(y, -k_band_half_len, k_band_half_len);
    h.hit = capsuleArcOverlap(pos(x, y, bz + lift), pos(x, y, tz + lift), r * mm, arc, &h.normal,
                              &h.penetration, &h.contact);
    return h;
}

void expectUntouched(Hit const& h) {
    EXPECT_EQ(h.normal.x, 7.0);
    EXPECT_EQ(h.normal.y, 7.0);
    EXPECT_EQ(h.normal.z, 7.0);
    EXPECT_QUANTITY_EQ(h.penetration, 9.0 * mm);
    EXPECT_QUANTITY_EQ(h.contact.x, 5.0 * mm);
    EXPECT_QUANTITY_EQ(h.contact.z, 5.0 * mm);
}

}  // namespace

TEST(ArcBandBoundary, OuterShellIsReachedWithinTheCapsuleRadius) {
    for (BandCase const& c : bandCases()) {
        StructurePrimitive const arc = bandArc(c.slope, c.edge);
        Hit const in = bandAt(arc, k_band_hi + k_reach - 1.0, 1000.0, 0.0, 0.0, k_reach);
        EXPECT_TRUE(in.hit) << c.slope;
        EXPECT_QUANTITY_NEAR(in.penetration, 1.0 * mm, 1e-6 * mm) << c.slope;
        Hit const out = bandAt(arc, k_band_hi + k_reach + 1.0, 1000.0, 0.0, 0.0, k_reach);
        EXPECT_FALSE(out.hit) << c.slope;
        expectUntouched(out);
    }
}

TEST(ArcBandBoundary, InnerShellIsReachedFromTheBoreWithinTheCapsuleRadius) {
    for (BandCase const& c : bandCases()) {
        StructurePrimitive const arc = bandArc(c.slope, c.edge);
        EXPECT_TRUE(bandAt(arc, k_band_lo - k_reach + 1.0, -500.0, 0.0, 0.0, k_reach).hit)
            << c.slope;
        Hit const out = bandAt(arc, k_band_lo - k_reach - 1.0, -500.0, 0.0, 0.0, k_reach);
        EXPECT_FALSE(out.hit) << c.slope;
        expectUntouched(out);
    }
}

TEST(ArcBandBoundary, AnAxisCrossingTheWallHits) {
    for (BandCase const& c : bandCases()) {
        StructurePrimitive const arc = bandArc(c.slope, c.edge);
        EXPECT_TRUE(bandAt(arc, k_band_mid, 0.0, -500.0, 500.0, k_reach).hit) << c.slope;
    }
}

TEST(ArcBandBoundary, AnAxisStraddlingTheBoreCentreHitsOnlyWhenItsEndsReachTheShell) {
    // hypot(1000, 1100) ~ 1486.6 < 1800 - 300 - 1; hypot(1000, 1150) ~ 1524.0 > 1800 - 300 + 1,
    // both ends in sweep (x > 0).
    for (BandCase const& c : bandCases()) {
        StructurePrimitive const arc = bandArc(c.slope, c.edge);
        Hit const out = bandAt(arc, 1000.0, 300.0, -1100.0, 1100.0, k_reach);
        EXPECT_FALSE(out.hit) << c.slope;
        expectUntouched(out);
        EXPECT_TRUE(bandAt(arc, 1000.0, 300.0, -1150.0, 1150.0, k_reach).hit) << c.slope;
    }
}

TEST(ArcBandBoundary, PastALengthEndTheShellIsReachedWithinTheCapsuleRadius) {
    // The axis on the outer shell's edge of the end section, offset along the length.
    for (BandCase const& c : bandCases()) {
        StructurePrimitive const arc = bandArc(c.slope, c.edge);
        for (double sign : {1.0, -1.0}) {
            Hit const out =
                bandAt(arc, k_band_hi, sign * (k_band_half_len + k_reach + 1.0), 0.0, 0.0, k_reach);
            EXPECT_FALSE(out.hit) << c.slope << " end " << sign;
            expectUntouched(out);
            EXPECT_TRUE(
                bandAt(arc, k_band_hi, sign * (k_band_half_len + k_reach - 1.0), 0.0, 0.0, k_reach)
                    .hit)
                << c.slope << " end " << sign;
        }
    }
}

TEST(ArcBandBoundary, ARoundedLipIsReachedOutsideTheSweepWithinTheCapsuleRadius) {
    // The sweep-pi end lies straight above the axis; its lip disc is centred at (0, 1900) and
    // bulges into x < 0, outside the sweep.
    for (double slope : {0.0, 0.2}) {
        StructurePrimitive const arc = bandArc(slope, ArcEdge::k_rounded);
        Hit const out =
            bandAt(arc, -(k_half_t + k_reach + 1.0), 0.0, k_band_mid, k_band_mid, k_reach);
        EXPECT_FALSE(out.hit) << slope;
        expectUntouched(out);
        EXPECT_TRUE(
            bandAt(arc, -(k_half_t + k_reach - 1.0), 0.0, k_band_mid, k_band_mid, k_reach).hit)
            << slope;
    }
}

TEST(ArcBandBoundary, AZeroRadiusCapsuleHitsOnlyInsideTheWall) {
    for (BandCase const& c : bandCases()) {
        StructurePrimitive const arc = bandArc(c.slope, c.edge);
        EXPECT_TRUE(bandAt(arc, k_band_mid, 0.0, 0.0, 0.0, 0.0).hit) << c.slope;
        Hit const out = bandAt(arc, k_band_hi + 1.0, 0.0, 0.0, 0.0, 0.0);
        EXPECT_FALSE(out.hit) << c.slope;
        expectUntouched(out);
    }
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

// --- the distance outside the wall: mouths, lips, cuts, the axis line, a bowl's axis edge ---

namespace {

/// \brief `s` with a 4 m thick wall, so a point can sit deep over its end face.
StructurePrimitive thickWalled(StructurePrimitive s) {
    s.thickness_mm = 4000.0;
    return s;
}

Hit sphereAt(StructurePrimitive const& s, double x, double y, double z, double r) {
    Hit h;
    h.hit = capsuleStructureOverlap(pos(x, y, z), pos(x, y, z), r * mm, s, &h.normal,
                                    &h.penetration, &h.contact);
    return h;
}

}  // namespace

TEST(PipeMouthOverlap, OverAnArcsEndFaceTheDistanceIsTheOneToTheFace) {
    for (double slope : {0.0, 1.0 / 3.0, -1.0 / 3.0}) {
        StructurePrimitive const arc = thickWalled(halfPipe(slope));
        for (double sign : {1.0, -1.0}) {
            for (double depth : {50.0, 1000.0, 2000.0, 3950.0}) {
                // Over the wall below the axis, and over its slanted flank.
                for (double angle : {0.0, 0.8}) {
                    double const d = k_pipe_r + depth;
                    double const x = d * std::sin(angle);
                    double const z = k_cz - d * std::cos(angle) + slope * sign * k_len / 2.0;
                    SCOPED_TRACE(::testing::Message() << "slope " << slope << " end " << sign
                                                      << " depth " << depth << " angle " << angle);
                    Hit const in = sphereAt(arc, x, sign * (k_len / 2.0 + 299.0), z, 300.0);
                    ASSERT_TRUE(in.hit);
                    EXPECT_QUANTITY_NEAR(in.penetration, 1.0 * mm, 1e-6 * mm);
                    EXPECT_NEAR(in.normal.y, sign, 1e-9);
                    EXPECT_QUANTITY_NEAR(in.contact.x, x * mm, 1e-6 * mm);
                    EXPECT_QUANTITY_NEAR(in.contact.y, sign * k_len / 2.0 * mm, 1e-6 * mm);
                    EXPECT_QUANTITY_NEAR(in.contact.z, z * mm, 1e-6 * mm);
                    EXPECT_FALSE(sphereAt(arc, x, sign * (k_len / 2.0 + 301.0), z, 300.0).hit);
                }
            }
        }
    }
}

TEST(PipeMouthOverlap, OverABendsEndFacesTheDistanceIsTheOneToTheFace) {
    StructurePrimitive bend = thickWalled(corner(0.0, k_pi / 2.0));
    bend.center_x_mm = 0.0;
    bend.center_y_mm = 0.0;
    for (double depth : {50.0, 1000.0, 2000.0, 3950.0}) {
        SCOPED_TRACE(depth);
        double const z = k_cz - k_pipe_r - depth;
        Hit const start = sphereAt(bend, k_corner_r, -299.0, z, 300.0);
        ASSERT_TRUE(start.hit);
        EXPECT_QUANTITY_NEAR(start.penetration, 1.0 * mm, 1e-6 * mm);
        EXPECT_NEAR(start.normal.y, -1.0, 1e-9);
        EXPECT_FALSE(sphereAt(bend, k_corner_r, -301.0, z, 300.0).hit);
        Hit const end = sphereAt(bend, -299.0, k_corner_r, z, 300.0);
        ASSERT_TRUE(end.hit);
        EXPECT_QUANTITY_NEAR(end.penetration, 1.0 * mm, 1e-6 * mm);
        EXPECT_NEAR(end.normal.x, -1.0, 1e-9);
        EXPECT_FALSE(sphereAt(bend, -301.0, k_corner_r, z, 300.0).hit);
    }
}

TEST(PipeMouthOverlap, AnAxisCrossingTheFaceThroughItsCutsIsAtTheFacesDistance) {
    // A thick section between the radials 30 degrees below and above +x. The axis at x = 6400
    // enters and leaves it through the cuts, 3695 mm below and above the centre: both ends lie past
    // the cuts, and so do the heights of the cuts' middles, 4000 mm. The inner shell stays 400 mm
    // away. The segment meets the section in its plane, so only the offset along the pipe counts.
    double const s = 6400.0;
    double const half_axis = 4500.0;
    double const body_r = 300.0;
    double const gap = 200.0;
    StructurePrimitive arc = thickWalled(halfPipe(0.0));
    arc.sweep_start_rad = k_pi / 3.0;
    arc.sweep_rad = k_pi / 3.0;
    StructurePrimitive bend = arc;
    bend.kind = StructureKind::k_bend;
    bend.bend_radius_mm = k_corner_r;
    bend.bend_rad = k_pi / 2.0;
    double const d = k_corner_r + s;
    struct Case {
        char const* name;
        StructurePrimitive solid;
        Vec3<double> foot;
        Vec3<double> normal;
    };
    double const end = k_len / 2.0;
    for (Case const& c : {Case{"arc +y", arc, {s, end, 0.0}, {0.0, 1.0, 0.0}},
                          Case{"arc -y", arc, {s, -end, 0.0}, {0.0, -1.0, 0.0}},
                          Case{"bend start", bend, {d, 0.0, 0.0}, {0.0, -1.0, 0.0}},
                          Case{"bend end", bend, {0.0, d, 0.0}, {-1.0, 0.0, 0.0}}}) {
        SCOPED_TRACE(c.name);
        auto at = [&](double offset) {
            Vec3<double> const p = c.foot + c.normal * offset;
            Hit h;
            h.hit = capsuleStructureOverlap(pos(p.x, p.y, k_cz - half_axis),
                                            pos(p.x, p.y, k_cz + half_axis), body_r * mm, c.solid,
                                            &h.normal, &h.penetration, &h.contact);
            return h;
        };
        Hit const h = at(gap);
        ASSERT_TRUE(h.hit);
        EXPECT_QUANTITY_NEAR(h.penetration, (body_r - gap) * mm, 1e-6 * mm);
        EXPECT_NEAR(h.normal.x, c.normal.x, 1e-9);
        EXPECT_NEAR(h.normal.y, c.normal.y, 1e-9);
        EXPECT_NEAR(h.normal.z, 0.0, 1e-9);
        EXPECT_QUANTITY_NEAR(h.contact.x, c.foot.x * mm, 1e-6 * mm);
        EXPECT_QUANTITY_NEAR(h.contact.y, c.foot.y * mm, 1e-6 * mm);
        EXPECT_FALSE(at(body_r + 1.0).hit);
    }
}

TEST(PipeMouthOverlap, AHairInFrontOfAnArcsEndFaceTheNormalIsStillTheFaces) {
    // At a yaw of 90 degrees local +y is world -x.
    double const z = k_cz - k_pipe_r - k_wall / 2.0;
    double const body_r = 300.0;
    for (double slope : {0.0, 1.0 / 3.0}) {
        StructurePrimitive arc = halfPipe(slope);
        arc.yaw_rad = k_pi / 2.0;
        for (double sign : {1.0, -1.0}) {
            for (double offset : {1e-10, 1e-8, 1e-6, 1e-3}) {
                SCOPED_TRACE(::testing::Message()
                             << "slope " << slope << " end " << sign << " offset " << offset);
                double const lift = slope * sign * k_len / 2.0;
                Hit const h = sphereAt(arc, -sign * (k_len / 2.0 + offset), 0.0, z + lift, body_r);
                ASSERT_TRUE(h.hit);
                EXPECT_NEAR(h.normal.x, -sign, 1e-9);
                EXPECT_NEAR(h.normal.y, 0.0, 1e-9);
                EXPECT_NEAR(h.normal.z, 0.0, 1e-9);
                EXPECT_QUANTITY_NEAR(h.penetration, (body_r - offset) * mm, 1e-6 * mm);
            }
        }
    }
}

TEST(PipeLipOverlap, ARoundedLipIsAnExactHalfCircle) {
    // The sweep ends straight out along +x; its lip bulges up, centred in the wall.
    double const lip_x = k_pipe_r + k_wall / 2.0;
    double const gap = 40.0;
    StructurePrimitive arc = halfPipe(0.0);
    arc.arc_edge = ArcEdge::k_rounded;
    StructurePrimitive bend = corner(0.0, k_pi / 2.0);
    bend.arc_edge = ArcEdge::k_rounded;
    double const u = std::sqrt(0.5);
    for (int n = 1; n < 50; ++n) {
        double const angle = k_pi * n / 50.0;
        SCOPED_TRACE(angle);
        double const s = lip_x + (k_wall / 2.0 + gap) * std::cos(angle);
        double const z = k_cz + (k_wall / 2.0 + gap) * std::sin(angle);
        Hit const on_arc = sphereAt(arc, s, 500.0, z, 100.0);
        ASSERT_TRUE(on_arc.hit);
        EXPECT_QUANTITY_NEAR(on_arc.penetration, (100.0 - gap) * mm, 1e-6 * mm);
        EXPECT_NEAR(on_arc.normal.x, std::cos(angle), 1e-9);
        EXPECT_NEAR(on_arc.normal.z, std::sin(angle), 1e-9);
        double const d = k_corner_r + s;
        Hit const on_bend =
            sphereAt(bend, bend.center_x_mm + d * u, bend.center_y_mm + d * u, z, 100.0);
        ASSERT_TRUE(on_bend.hit);
        EXPECT_QUANTITY_NEAR(on_bend.penetration, (100.0 - gap) * mm, 1e-6 * mm);
        EXPECT_NEAR(on_bend.normal.z, std::sin(angle), 1e-9);
    }
}

TEST(PipeCutOverlap, AnAxisEndNearestToTheMiddleOfAStraightCutIsAtThePlanesDistance) {
    // A cut that looks up and out is met by the axis's lower end, one that looks down by its upper.
    double const mid = k_pipe_r + k_wall / 2.0;
    double const gap = 100.0;
    double const c = std::sqrt(0.5);
    StructurePrimitive up = halfPipe(0.0);
    up.sweep_start_rad = -k_pi / 4.0;
    up.sweep_rad = k_pi / 2.0;
    StructurePrimitive down = halfPipe(0.0);
    down.sweep_start_rad = k_pi / 4.0;
    down.sweep_rad = k_pi / 2.0;
    struct Case {
        StructurePrimitive arc;
        double nx;
        double nz;
    };
    // Both cuts lie on the radial at 45 degrees below +x: up ends there, down starts there.
    for (Case const& k : {Case{up, c, c}, Case{down, -c, -c}}) {
        SCOPED_TRACE(k.nz);
        double const x = mid * c + gap * k.nx;
        double const end_z = -mid * c + gap * k.nz;
        double const bottom = k.nz > 0.0 ? end_z : end_z - k_body_h;
        Hit const on_arc = arcAt(k.arc, x, 500.0, k_cz + bottom);
        ASSERT_TRUE(on_arc.hit);
        EXPECT_QUANTITY_NEAR(on_arc.penetration, (k_body_r - gap) * mm, 1e-6 * mm);
        EXPECT_NEAR(on_arc.normal.x, k.nx, 1e-9);
        EXPECT_NEAR(on_arc.normal.z, k.nz, 1e-9);
        EXPECT_QUANTITY_NEAR(on_arc.contact.x, mid * c * mm, 1e-6 * mm);

        StructurePrimitive bend = k.arc;
        bend.kind = StructureKind::k_bend;
        bend.bend_radius_mm = k_corner_r;
        bend.bend_rad = k_pi / 2.0;
        double const d = (k_corner_r + x) * c;
        Hit const on_bend = bendAt(bend, d, d, k_cz + bottom);
        ASSERT_TRUE(on_bend.hit);
        EXPECT_QUANTITY_NEAR(on_bend.penetration, (k_body_r - gap) * mm, 1e-6 * mm);
        EXPECT_NEAR(on_bend.normal.z, k.nz, 1e-9);
    }
}

TEST(PipeCutOverlap, AnAxisEndNearestToACutAwayFromItsMiddleIsAtThePlanesDistance) {
    // The nearest axis end stands 20 mm off the cut, over a point 100 mm along it from its middle,
    // on the side where the axis runs on past the height of the middle.
    double const mid = k_pipe_r + k_wall / 2.0;
    double const along = 100.0;
    double const gap = 20.0;
    double const c = std::sqrt(0.5);
    StructurePrimitive up = halfPipe(0.0);
    up.sweep_start_rad = -k_pi / 4.0;
    up.sweep_rad = k_pi / 2.0;
    StructurePrimitive down = up;
    down.sweep_start_rad = k_pi / 4.0;
    struct Case {
        char const* name;
        StructurePrimitive arc;
        double radius;     // where the foot lies on the cut's radial, 45 degrees below +x
        double n;          // both components of the cut's outward normal
        double below_end;  // from the nearest axis end down to the axis's bottom
    };
    for (Case const& k : {Case{"lower end", up, mid + along, c, 0.0},
                          Case{"upper end", down, mid - along, -c, k_body_h}}) {
        SCOPED_TRACE(k.name);
        double const foot_x = k.radius * c;
        double const foot_z = -k.radius * c;
        double const x = foot_x + gap * k.n;
        double const end_z = foot_z + gap * k.n;
        double const bottom = k_cz + end_z - k.below_end;
        ASSERT_LT(bottom, k_cz - mid * c);
        ASSERT_GT(bottom + k_body_h, k_cz - mid * c);
        Hit const on_arc = arcAt(k.arc, x, 500.0, bottom);
        ASSERT_TRUE(on_arc.hit);
        EXPECT_QUANTITY_NEAR(on_arc.penetration, (k_body_r - gap) * mm, 1e-6 * mm);
        EXPECT_NEAR(on_arc.normal.x, k.n, 1e-9);
        EXPECT_NEAR(on_arc.normal.z, k.n, 1e-9);
        EXPECT_QUANTITY_NEAR(on_arc.contact.x, foot_x * mm, 1e-6 * mm);
        EXPECT_QUANTITY_NEAR(on_arc.contact.z, (k_cz + foot_z) * mm, 1e-6 * mm);

        StructurePrimitive bend = k.arc;
        bend.kind = StructureKind::k_bend;
        bend.bend_radius_mm = k_corner_r;
        bend.bend_rad = k_pi / 2.0;
        double const d = (k_corner_r + x) * c;
        Hit const on_bend = bendAt(bend, d, d, bottom);
        ASSERT_TRUE(on_bend.hit);
        EXPECT_QUANTITY_NEAR(on_bend.penetration, (k_body_r - gap) * mm, 1e-6 * mm);
        EXPECT_NEAR(on_bend.normal.x, k.n * c, 1e-9);
        EXPECT_NEAR(on_bend.normal.y, k.n * c, 1e-9);
        EXPECT_NEAR(on_bend.normal.z, k.n, 1e-9);
        EXPECT_QUANTITY_NEAR(on_bend.contact.z, (k_cz + foot_z) * mm, 1e-6 * mm);
    }
}

TEST(PipeAxisOverlap, ASphereOnAClosedPipesAxisLineTouchesOnlyWhenItFillsTheBore) {
    StructurePrimitive arc = halfPipe(0.0);
    arc.sweep_rad = 2.0 * k_pi;
    StructurePrimitive bend = corner(0.0, k_pi / 2.0);
    bend.sweep_rad = 2.0 * k_pi;
    bend.center_x_mm = 0.0;
    bend.center_y_mm = 0.0;
    double const on_centreline = k_corner_r * std::sqrt(0.5);
    auto on_arc = [&](double r) { return sphereAt(arc, 0.0, 500.0, k_cz, r); };
    auto on_bend = [&](double r) { return sphereAt(bend, on_centreline, on_centreline, k_cz, r); };
    for (double r : {0.0, 300.0, k_pipe_r - 1.0}) {
        EXPECT_FALSE(on_arc(r).hit) << r;
        EXPECT_FALSE(on_bend(r).hit) << r;
    }
    ASSERT_TRUE(on_arc(k_pipe_r + 1.0).hit);
    ASSERT_TRUE(on_bend(k_pipe_r + 1.0).hit);
    EXPECT_QUANTITY_NEAR(on_arc(k_pipe_r + 1.0).penetration, 1.0 * mm, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(on_bend(k_pipe_r + 1.0).penetration, 1.0 * mm, 1e-6 * mm);
}

TEST(BowlAxisEdgeOverlap, BesideTheEdgeTheDistanceIsTheOneToTheEdgeAndHasNoJump) {
    // A quarter-turn bowl filling x, y >= 0: its two end faces stop at the bend axis in the edge
    // from the inner to the outer shell, straight below the centre.
    StructurePrimitive b = bowl();
    b.center_x_mm = 0.0;
    b.center_y_mm = 0.0;
    b.yaw_rad = 0.0;
    b.bend_rad = k_pi / 2.0;
    double const r = 300.0;
    double const inner_z = k_cz - k_pipe_r;
    double const outer_z = inner_z - k_wall;
    double const y = -100.0;
    for (double z : {inner_z + 50.0, inner_z - k_wall / 2.0, outer_z - 50.0}) {
        SCOPED_TRACE(z);
        double const dz = std::max({0.0, z - inner_z, outer_z - z});
        double previous = 0.0;
        for (int n = 0; n <= 400; ++n) {
            double const x = 0.5 * n - 200.0;
            Hit const h = sphereAt(b, x, y, z, r);
            ASSERT_TRUE(h.hit) << x;
            double const distance = r - h.penetration.numerical_value_in(mm);
            // Past the axis the edge is nearest; the face reaches it at x = 0.
            if (x <= 0.0) {
                EXPECT_NEAR(distance, std::hypot(x, y, dz), 1e-6) << x;
                EXPECT_NEAR(h.normal.x, x / distance, 1e-9) << x;
                EXPECT_NEAR(h.normal.y, y / distance, 1e-9) << x;
            }
            if (n > 0) EXPECT_LE(std::abs(distance - previous), 0.5 + 1e-6) << x;
            previous = distance;
        }
    }
    // Over the face, beside the edge: the plane's distance.
    EXPECT_QUANTITY_NEAR(sphereAt(b, 1.0, y, inner_z - k_wall / 2.0, r).penetration, 200.0 * mm,
                         1e-6 * mm);
    // Out of the edge's reach.
    EXPECT_FALSE(sphereAt(b, -220.0, -220.0, inner_z - k_wall / 2.0, r).hit);
}

}  // namespace unbound
