/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/pipe_bend.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdlib>
#include <numbers>
#include <random>
#include <string>
#include <vector>

#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/structure_footprint.hpp"
#include "src/unbound/world/structure_reflect.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The sloped arc and the k_bend (corner and bowl) through their public contracts: pipe_bend.hpp's
// meridian helpers, structureContainsPoint, the mirror helpers, bowlEndsFor, markJoinedPipeEnds,
// the .ubdmap round trip and the spawn top. Containment is checked as relations against the level
// arc (the documented reference), sampled on deterministic random points.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_pi = std::numbers::pi;
constexpr double k_pipe_r = 6000.0;
constexpr double k_wall = 300.0;
constexpr double k_len = 20000.0;
constexpr double k_corner_r = 20000.0;

Vec3<double> pt(double x, double y, double z) { return {x, y, z}; }

// A concave half-pipe whose sweep is centred below the axis (the bowl_ends shape).
StructurePrimitive halfPipe(double cx, double cy, double cz, double yaw) {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.yaw_rad = yaw;
    s.radius_mm = k_pipe_r;
    s.thickness_mm = k_wall;
    s.sweep_start_rad = -k_pi / 2.0;
    s.sweep_rad = k_pi;
    s.length_mm = k_len;
    s.arc_concave = true;
    return s;
}

// A bend with the same cross-section fields as halfPipe.
StructurePrimitive corner(double cx, double cy, double cz, double yaw, double bend_rad) {
    StructurePrimitive s = halfPipe(cx, cy, cz, yaw);
    s.kind = StructureKind::k_bend;
    s.length_mm = 0.0;
    s.bend_radius_mm = k_corner_r;
    s.bend_rad = bend_rad;
    return s;
}

// A bowl whose cross-section spans [start, start + sweep].
StructurePrimitive bowl(double sweep_start, double sweep, double bend_rad) {
    StructurePrimitive s = corner(500.0, -700.0, 6000.0, 0.4, bend_rad);
    s.bend_radius_mm = 0.0;
    s.sweep_start_rad = sweep_start;
    s.sweep_rad = sweep;
    return s;
}

// The level arc whose local frame is the world frame (yaw 0, centred at the origin) carrying
// `s`'s cross-section: its containment at (x, 0, z) is the cross-section's 2D containment.
StructurePrimitive sectionOf(StructurePrimitive s) {
    s.kind = StructureKind::k_arc;
    s.center_x_mm = 0.0;
    s.center_y_mm = 0.0;
    s.center_z_mm = 0.0;
    s.yaw_rad = 0.0;
    s.length_mm = 1000.0;
    s.slope = 0.0;
    s.bend_radius_mm = 0.0;
    s.bend_rad = 0.0;
    return s;
}
bool sectionContains(StructurePrimitive const& s, double in_plane_x, double z) {
    return structureContainsPoint(sectionOf(s), pt(in_plane_x, 0.0, z));
}

// Points spread over a box around `s`'s centre, `half` mm each way horizontally and `half_z` up
// and down.
std::vector<Vec3<double>> samplesAround(StructurePrimitive const& s, double half, double half_z,
                                        int n = 4000, unsigned seed = 7) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> h(-half, half);
    std::uniform_real_distribution<double> v(-half_z, half_z);
    std::vector<Vec3<double>> out;
    out.reserve(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        out.push_back(pt(s.center_x_mm + h(rng), s.center_y_mm + h(rng), s.center_z_mm + v(rng)));
    }
    return out;
}

int countInside(StructurePrimitive const& s, std::vector<Vec3<double>> const& points) {
    int n = 0;
    for (Vec3<double> const& p : points) n += structureContainsPoint(s, p) ? 1 : 0;
    return n;
}

}  // namespace

// --- sloped arc containment ---

TEST(SlopedArcContains, IsTheLevelArcShearedAlongLocalY) {
    for (double slope : {1.0 / 3.0, -1.0 / 3.0}) {
        StructurePrimitive level = halfPipe(0.0, 0.0, 6000.0, 0.0);
        StructurePrimitive sloped = level;
        sloped.slope = slope;
        int inside = 0;
        for (Vec3<double> const& p : samplesAround(level, 12000.0, 10000.0)) {
            bool const want = structureContainsPoint(level, pt(p.x, p.y, p.z - slope * p.y));
            EXPECT_EQ(structureContainsPoint(sloped, p), want)
                << "slope " << slope << " at " << p.x << ", " << p.y << ", " << p.z;
            inside += want ? 1 : 0;
        }
        EXPECT_GT(inside, 0);  // the sample actually reaches the wall
    }
}

TEST(SlopedArcContains, TheFloorRisesUphillAndFallsDownhill) {
    StructurePrimitive arc = halfPipe(0.0, 0.0, 6000.0, 0.0);
    arc.slope = 1.0 / 3.0;
    double const wall_mid = -k_wall / 2.0;  // halfway into the floor wall below the ride surface
    for (double y : {-8000.0, 0.0, 8000.0}) {
        double const floor_z = arc.slope * y;
        EXPECT_TRUE(structureContainsPoint(arc, pt(0.0, y, floor_z + wall_mid))) << y;
        EXPECT_FALSE(structureContainsPoint(arc, pt(0.0, y, floor_z + 100.0))) << y;
    }
    // The level floor height is wall a long way up the slope.
    EXPECT_FALSE(structureContainsPoint(arc, pt(0.0, 8000.0, wall_mid)));
}

// --- pipe_bend.hpp helpers ---

TEST(BendSectionSide, ACornerIsAlwaysOnTheUSide) {
    StructurePrimitive c = corner(0.0, 0.0, 0.0, 0.0, k_pi / 2.0);
    EXPECT_EQ(bendSectionSide(c), 1.0);
    c.sweep_start_rad = -k_pi;
    c.sweep_rad = k_pi / 2.0;
    EXPECT_EQ(bendSectionSide(c), 1.0);
}

TEST(BendSectionSide, ABowlFollowsTheSideOfItsSectionAngles) {
    EXPECT_EQ(bendSectionSide(bowl(0.0, k_pi / 2.0, k_pi)), 1.0);
    EXPECT_EQ(bendSectionSide(bowl(-k_pi / 2.0, k_pi / 2.0, k_pi)), -1.0);
    EXPECT_EQ(bendSectionSide(bowl(0.0, k_pi, k_pi)), 1.0);
    EXPECT_EQ(bendSectionSide(bowl(-k_pi, k_pi, k_pi)), -1.0);
}

TEST(BendMeridianAt, ACornerMeetsThePointAtItsAngleAndDistanceFromTheCentreline) {
    double const yaw = 0.4;
    StructurePrimitive const c = corner(1000.0, -2000.0, 0.0, yaw, k_pi / 2.0);
    for (double psi : {0.2, 1.0, 2.5, 4.0}) {
        double const d = 23000.0;
        BendMeridian const m =
            bendMeridianAt(c, 1000.0 + d * std::cos(yaw + psi), -2000.0 + d * std::sin(yaw + psi));
        EXPECT_NEAR(m.phi_rad, psi, 1e-9) << psi;
        EXPECT_NEAR(m.s_mm, d - k_corner_r, 1e-6) << psi;
        EXPECT_NEAR(m.u_x, std::cos(yaw + psi), 1e-9) << psi;
        EXPECT_NEAR(m.u_y, std::sin(yaw + psi), 1e-9) << psi;
        EXPECT_EQ(m.in_range, psi <= k_pi / 2.0) << psi;
    }
}

TEST(BendMeridianAt, TheRangeEndIsInclusive) {
    StructurePrimitive const c = corner(0.0, 0.0, 0.0, 0.0, k_pi);
    BendMeridian const m = bendMeridianAt(c, -k_corner_r, 0.0);  // psi exactly pi
    EXPECT_TRUE(m.in_range);
    EXPECT_TRUE(bendMeridianAt(c, k_corner_r, 0.0).in_range);  // psi 0
}

TEST(BendMeridianAt, AMinusUBowlMeetsThePointHalfATurnOnWithNegativeS) {
    StructurePrimitive const b = bowl(-k_pi / 2.0, k_pi / 2.0, k_pi);
    double const psi = 3.0 * k_pi / 2.0;
    double const d = 3000.0;
    BendMeridian const m = bendMeridianAt(b, b.center_x_mm + d * std::cos(b.yaw_rad + psi),
                                          b.center_y_mm + d * std::sin(b.yaw_rad + psi));
    EXPECT_NEAR(m.phi_rad, psi - k_pi, 1e-9);
    EXPECT_NEAR(m.s_mm, -d, 1e-6);
    EXPECT_TRUE(m.in_range);
    // A u-side bowl meets the same point at phi = psi, past its half turn.
    StructurePrimitive const u_side = bowl(0.0, k_pi / 2.0, k_pi);
    BendMeridian const mu = bendMeridianAt(u_side, b.center_x_mm + d * std::cos(b.yaw_rad + psi),
                                           b.center_y_mm + d * std::sin(b.yaw_rad + psi));
    EXPECT_NEAR(mu.s_mm, d, 1e-6);
    EXPECT_FALSE(mu.in_range);
}

TEST(BendMeridianAt, APointOnTheAxisTakesPhiZero) {
    for (StructurePrimitive const& b :
         {bowl(0.0, k_pi / 2.0, k_pi), bowl(-k_pi / 2.0, k_pi / 2.0, k_pi)}) {
        BendMeridian const m = bendMeridianAt(b, b.center_x_mm, b.center_y_mm);
        EXPECT_EQ(m.phi_rad, 0.0);
        EXPECT_EQ(m.s_mm, 0.0);
        EXPECT_NEAR(m.u_x, std::cos(b.yaw_rad), 1e-12);
        EXPECT_NEAR(m.u_y, std::sin(b.yaw_rad), 1e-12);
        EXPECT_TRUE(m.in_range);
    }
}

TEST(BendSweepEndFaced, OnlyABowlsEndOnItsAxisIsUnfaced) {
    StructurePrimitive const u_bowl = bowl(0.0, k_pi / 2.0, k_pi);
    EXPECT_FALSE(bendSweepEndFaced(u_bowl, 0.0));
    EXPECT_TRUE(bendSweepEndFaced(u_bowl, k_pi / 2.0));
    StructurePrimitive const full = bowl(0.0, k_pi, k_pi);
    EXPECT_FALSE(bendSweepEndFaced(full, k_pi));
    StructurePrimitive const minus_u = bowl(-k_pi / 2.0, k_pi / 2.0, k_pi);
    EXPECT_FALSE(bendSweepEndFaced(minus_u, 0.0));
    EXPECT_TRUE(bendSweepEndFaced(minus_u, -k_pi / 2.0));
    StructurePrimitive const c = corner(0.0, 0.0, 0.0, 0.0, k_pi / 2.0);
    EXPECT_TRUE(bendSweepEndFaced(c, 0.0));
    EXPECT_TRUE(bendSweepEndFaced(c, k_pi));
}

// --- bend containment ---

TEST(BendContains, IsTheCrossSectionInTheMeridianHalfPlane) {
    std::vector<StructurePrimitive> const bends = {
        corner(1000.0, -2000.0, 6000.0, 0.4, k_pi / 2.0),
        corner(0.0, 0.0, 6000.0, -1.0, 3.0 * k_pi / 2.0),
        bowl(0.0, k_pi / 2.0, k_pi),
        bowl(-k_pi / 2.0, k_pi / 2.0, k_pi),
        bowl(0.0, k_pi / 2.0, k_pi / 3.0),
    };
    for (std::size_t i = 0; i < bends.size(); ++i) {
        StructurePrimitive const& b = bends[i];
        double const reach = b.bend_radius_mm + k_pipe_r + k_wall + 1000.0;
        int inside = 0;
        for (Vec3<double> const& p : samplesAround(b, reach, k_pipe_r + 1000.0)) {
            BendMeridian const m = bendMeridianAt(b, p.x, p.y);
            bool const want = m.in_range && sectionContains(b, m.s_mm, p.z - b.center_z_mm);
            EXPECT_EQ(structureContainsPoint(b, p), want)
                << "bend " << i << " at " << p.x << ", " << p.y << ", " << p.z;
            inside += want ? 1 : 0;
        }
        EXPECT_GT(inside, 0) << "bend " << i;
    }
}

TEST(BendContains, AFullTurnCornerIsTheTorusOfItsSection) {
    StructurePrimitive const torus = corner(1000.0, -2000.0, 6000.0, 0.7, 2.0 * k_pi);
    double const reach = k_corner_r + k_pipe_r + k_wall + 1000.0;
    int inside = 0;
    for (Vec3<double> const& p : samplesAround(torus, reach, k_pipe_r + 1000.0)) {
        double const d = std::hypot(p.x - torus.center_x_mm, p.y - torus.center_y_mm);
        bool const want = sectionContains(torus, d - k_corner_r, p.z - torus.center_z_mm);
        EXPECT_EQ(structureContainsPoint(torus, p), want) << p.x << ", " << p.y << ", " << p.z;
        inside += want ? 1 : 0;
    }
    EXPECT_GT(inside, 0);
}

TEST(BendContains, OutsideTheRevolutionRangeIsEmpty) {
    StructurePrimitive const c = corner(0.0, 0.0, 6000.0, 0.0, k_pi / 2.0);
    // The floor wall's midline, at phi = pi/4 (inside) and at phi = pi (outside the range).
    double const r = k_corner_r;
    double const z = 6000.0 - k_pipe_r - k_wall / 2.0;
    EXPECT_TRUE(
        structureContainsPoint(c, pt(r * std::cos(k_pi / 4.0), r * std::sin(k_pi / 4.0), z)));
    EXPECT_FALSE(structureContainsPoint(c, pt(-r, 0.0, z)));
    EXPECT_FALSE(structureContainsPoint(c, pt(r * std::cos(-0.1), r * std::sin(-0.1), z)));
}

TEST(BendContains, ABowlIsSolidOnItsAxisBelowTheCentre) {
    for (StructurePrimitive const& b :
         {bowl(0.0, k_pi / 2.0, k_pi), bowl(-k_pi / 2.0, k_pi / 2.0, k_pi)}) {
        EXPECT_TRUE(structureContainsPoint(
            b, pt(b.center_x_mm, b.center_y_mm, b.center_z_mm - k_pipe_r - k_wall / 2.0)));
        EXPECT_FALSE(structureContainsPoint(
            b, pt(b.center_x_mm, b.center_y_mm, b.center_z_mm - k_pipe_r + 100.0)));
    }
}

TEST(BendContains, ACornerAndABowlDifferOnlyInTheCentrelineRadius) {
    // R > 0 puts the section's centre bend_radius_mm out along u; R = 0 puts it on the axis.
    StructurePrimitive c = corner(0.0, 0.0, 6000.0, 0.0, k_pi);
    StructurePrimitive b = c;
    b.bend_radius_mm = 0.0;
    double const z = 6000.0 - k_pipe_r - k_wall / 2.0;
    EXPECT_TRUE(structureContainsPoint(c, pt(0.0, k_corner_r, z)));
    EXPECT_FALSE(structureContainsPoint(c, pt(0.0, 0.0, z)));
    EXPECT_TRUE(structureContainsPoint(b, pt(0.0, 0.0, z)));
    EXPECT_FALSE(structureContainsPoint(b, pt(0.0, k_corner_r, z)));
}

TEST(BendContains, RotatingTheYawAndTheQueryTogetherChangesNothing) {
    StructurePrimitive const base = corner(1000.0, -2000.0, 6000.0, 0.3, 2.0 * k_pi / 3.0);
    for (double alpha : {0.5, -2.0, k_pi}) {
        StructurePrimitive turned = base;
        turned.yaw_rad += alpha;
        double const ca = std::cos(alpha);
        double const sa = std::sin(alpha);
        for (Vec3<double> const& p : samplesAround(base, 28000.0, 7000.0, 2000)) {
            double const dx = p.x - base.center_x_mm;
            double const dy = p.y - base.center_y_mm;
            Vec3<double> const q =
                pt(base.center_x_mm + ca * dx - sa * dy, base.center_y_mm + sa * dx + ca * dy, p.z);
            EXPECT_EQ(structureContainsPoint(turned, q), structureContainsPoint(base, p))
                << alpha << " at " << p.x << ", " << p.y << ", " << p.z;
        }
    }
}

// --- mirror helpers ---

TEST(PipeReflect, ReflectionsKeepContainmentForSlopedArcsCornersAndBowls) {
    StructurePrimitive sloped = halfPipe(3000.0, -1500.0, 6000.0, 0.6);
    sloped.slope = 1.0 / 3.0;
    sloped.arc_edge = ArcEdge::k_rounded;
    StructurePrimitive rounded_corner = corner(3000.0, -1500.0, 6000.0, 0.6, k_pi / 2.0);
    rounded_corner.arc_edge = ArcEdge::k_rounded;
    StructurePrimitive const shapes[] = {
        sloped,
        rounded_corner,
        bowl(0.0, k_pi / 2.0, k_pi),
        bowl(-k_pi / 2.0, k_pi / 2.0, k_pi),
        bowl(0.0, k_pi / 2.0, 2.0 * k_pi / 3.0),
    };
    for (std::size_t i = 0; i < std::size(shapes); ++i) {
        StructurePrimitive const& s = shapes[i];
        StructurePrimitive const rx = reflectStructureX(s);
        StructurePrimitive const ry = reflectStructureY(s);
        double const reach = s.bend_radius_mm + k_len / 2.0 + k_pipe_r + 2000.0;
        for (Vec3<double> const& p : samplesAround(s, reach, 12000.0, 3000)) {
            bool const want = structureContainsPoint(s, p);
            EXPECT_EQ(structureContainsPoint(rx, pt(-p.x, p.y, p.z)), want)
                << "x mirror of shape " << i << " at " << p.x << ", " << p.y << ", " << p.z;
            EXPECT_EQ(structureContainsPoint(ry, pt(p.x, -p.y, p.z)), want)
                << "y mirror of shape " << i << " at " << p.x << ", " << p.y << ", " << p.z;
        }
    }
}

TEST(PipeReflect, FlipLocalYOnASlopedArcNegatesTheSlopeAndSwapsTheJoinedEnds) {
    StructurePrimitive arc = halfPipe(0.0, 0.0, 6000.0, 0.2);
    arc.slope = 0.25;
    arc.start_joined = true;
    arc.grid_offset_y_mm = 1500.0;
    StructurePrimitive const f = flipLocalY(arc);
    EXPECT_EQ(f.slope, -0.25);
    EXPECT_FALSE(f.start_joined);
    EXPECT_TRUE(f.end_joined);
    EXPECT_EQ(f.grid_offset_y_mm, -1500.0);
    EXPECT_EQ(f.yaw_rad, arc.yaw_rad);
    EXPECT_EQ(f.center_x_mm, arc.center_x_mm);
}

TEST(PipeReflect, FlipLocalYOnACornerRestartsItsRangeAndCarriesTheGrid) {
    StructurePrimitive c = corner(0.0, 0.0, 6000.0, 0.2, k_pi / 3.0);
    c.end_joined = true;
    c.grid_offset_y_mm = 700.0;
    StructurePrimitive const f = flipLocalY(c);
    EXPECT_NEAR(f.yaw_rad, 0.2 - k_pi / 3.0, 1e-12);
    EXPECT_NEAR(f.grid_offset_y_mm, -(k_corner_r * k_pi / 3.0 + 700.0), 1e-6);
    EXPECT_TRUE(f.start_joined);
    EXPECT_FALSE(f.end_joined);
    EXPECT_EQ(f.bend_rad, c.bend_rad);
}

TEST(PipeReflect, FlipLocalYOnABowlMovesItsSectionToTheOtherSide) {
    StructurePrimitive b = bowl(0.0, k_pi / 2.0, k_pi);
    b.start_joined = true;
    b.grid_offset_y_mm = 400.0;
    StructurePrimitive const f = flipLocalY(b);
    EXPECT_NEAR(f.sweep_start_rad, -k_pi / 2.0, 1e-12);
    EXPECT_EQ(bendSectionSide(f), -1.0);
    EXPECT_NEAR(f.yaw_rad, b.yaw_rad + k_pi - b.bend_rad, 1e-12);
    EXPECT_EQ(f.grid_offset_y_mm, -400.0);
    EXPECT_FALSE(f.start_joined);
    EXPECT_TRUE(f.end_joined);
}

// --- bowlEndsFor ---

TEST(BowlEndsFor, AddsOneBowlPerRequestedEndStartFirst) {
    StructurePrimitive const arc = halfPipe(1000.0, 2000.0, 6000.0, 0.3);
    EXPECT_TRUE(bowlEndsFor(arc, false, false).empty());
    ASSERT_EQ(bowlEndsFor(arc, true, false).size(), 1u);
    ASSERT_EQ(bowlEndsFor(arc, false, true).size(), 1u);
    std::vector<StructurePrimitive> const both = bowlEndsFor(arc, true, true);
    ASSERT_EQ(both.size(), 2u);
    double const ax = -std::sin(arc.yaw_rad);
    double const ay = std::cos(arc.yaw_rad);
    for (int i = 0; i < 2; ++i) {
        StructurePrimitive const& b = both[static_cast<std::size_t>(i)];
        double const sign = i == 0 ? -1.0 : 1.0;  // start bowl first
        EXPECT_EQ(b.kind, StructureKind::k_bend) << i;
        EXPECT_EQ(b.bend_radius_mm, 0.0) << i;
        EXPECT_NEAR(b.bend_rad, k_pi, 1e-12) << i;
        EXPECT_NEAR(b.sweep_rad, arc.sweep_rad / 2.0, 1e-12) << i;
        EXPECT_NEAR(b.center_x_mm, arc.center_x_mm + sign * ax * k_len / 2.0, 1e-6) << i;
        EXPECT_NEAR(b.center_y_mm, arc.center_y_mm + sign * ay * k_len / 2.0, 1e-6) << i;
        EXPECT_EQ(b.center_z_mm, arc.center_z_mm) << i;
        EXPECT_EQ(b.radius_mm, arc.radius_mm) << i;
        EXPECT_EQ(b.thickness_mm, arc.thickness_mm) << i;
        EXPECT_EQ(b.yaw_rad, arc.yaw_rad) << i;
        EXPECT_FALSE(b.start_joined || b.end_joined) << i;
    }
    EXPECT_EQ(bendSectionSide(both[0]), -1.0);
    EXPECT_EQ(bendSectionSide(both[1]), 1.0);
    // The single bowls are the same ones.
    EXPECT_EQ(bowlEndsFor(arc, true, false)[0].center_y_mm, both[0].center_y_mm);
    EXPECT_EQ(bowlEndsFor(arc, false, true)[0].center_y_mm, both[1].center_y_mm);
}

TEST(BowlEndsFor, TheBowlsCloseTheHalfBallBeyondEachEnd) {
    StructurePrimitive const arc = halfPipe(1000.0, 2000.0, 6000.0, 0.3);
    std::vector<StructurePrimitive> const bowls = bowlEndsFor(arc, true, true);
    ASSERT_EQ(bowls.size(), 2u);
    double const xx = std::cos(arc.yaw_rad);
    double const xy = std::sin(arc.yaw_rad);
    double const yx = -std::sin(arc.yaw_rad);
    double const yy = std::cos(arc.yaw_rad);
    std::mt19937 rng(11);
    std::uniform_real_distribution<double> unit(-1.0, 1.0);
    std::uniform_real_distribution<double> radial(0.0, 1.0);
    for (int end = 0; end < 2; ++end) {
        double const beyond = end == 0 ? -1.0 : 1.0;
        StructurePrimitive const& b = bowls[static_cast<std::size_t>(end)];
        int tested = 0;
        while (tested < 500) {
            double a = unit(rng);
            double c = std::abs(unit(rng));
            double e = -std::abs(unit(rng));  // below the axis: the half-pipe's sweep
            double const n = std::sqrt(a * a + c * c + e * e);
            if (n < 1e-3 || n > 1.0) continue;
            a /= n;
            c /= n;
            e /= n;
            double const rho = k_pipe_r + 1.0 + radial(rng) * (k_wall - 2.0);
            Vec3<double> const p =
                pt(b.center_x_mm + rho * (a * xx + beyond * c * yx),
                   b.center_y_mm + rho * (a * xy + beyond * c * yy), b.center_z_mm + rho * e);
            EXPECT_TRUE(structureContainsPoint(b, p)) << "end " << end << " rho " << rho;
            // The bore beyond the end stays open, and the arc itself does not reach there.
            double const bore = 0.5 * k_pipe_r;
            Vec3<double> const q =
                pt(b.center_x_mm + bore * (a * xx + beyond * c * yx),
                   b.center_y_mm + bore * (a * xy + beyond * c * yy), b.center_z_mm + bore * e);
            EXPECT_FALSE(structureContainsPoint(b, q)) << "end " << end;
            ++tested;
        }
        // Above the axis the half-pipe is open, and so is its bowl.
        EXPECT_FALSE(structureContainsPoint(
            b, pt(b.center_x_mm + beyond * yx * 3000.0, b.center_y_mm + beyond * yy * 3000.0,
                  b.center_z_mm + k_pipe_r + k_wall / 2.0)));
    }
}

// --- markJoinedPipeEnds ---

namespace {

constexpr double k_grid0 = 123.0;

// Straight along +y, a left corner of radius k_corner_r, straight along -x: each next start
// coincides with the previous end, outward directions opposite, local x matching.
std::vector<StructurePrimitive> lChain() {
    StructurePrimitive a = halfPipe(0.0, 0.0, 6000.0, 0.0);
    a.grid_offset_y_mm = k_grid0;
    StructurePrimitive const b = corner(-k_corner_r, k_len / 2.0, 6000.0, 0.0, k_pi / 2.0);
    StructurePrimitive const c =
        halfPipe(-k_corner_r - k_len / 2.0, k_len / 2.0 + k_corner_r, 6000.0, k_pi / 2.0);
    return {a, b, c};
}

}  // namespace

TEST(MarkJoinedPipeEnds, CoincidentMatchingEndsJoinAlongAChain) {
    std::vector<StructurePrimitive> chain = lChain();
    markJoinedPipeEnds(&chain);
    EXPECT_FALSE(chain[0].start_joined);
    EXPECT_TRUE(chain[0].end_joined);
    EXPECT_TRUE(chain[1].start_joined);
    EXPECT_TRUE(chain[1].end_joined);
    EXPECT_TRUE(chain[2].start_joined);
    EXPECT_FALSE(chain[2].end_joined);
}

TEST(MarkJoinedPipeEnds, TheAlongGridContinuesThroughTheChain) {
    std::vector<StructurePrimitive> chain = lChain();
    markJoinedPipeEnds(&chain);
    EXPECT_EQ(chain[0].grid_offset_y_mm, k_grid0);  // visited first, keeps its own
    // The corner's grid at phi = 0 equals the first arc's at its end.
    EXPECT_NEAR(chain[1].grid_offset_y_mm, k_len / 2.0 + k_grid0, 1e-6);
    // The second arc's grid at its start equals the corner's at bend_rad.
    double const corner_end = k_corner_r * k_pi / 2.0 + chain[1].grid_offset_y_mm;
    EXPECT_NEAR(-k_len / 2.0 + chain[2].grid_offset_y_mm, corner_end, 1e-6);
}

TEST(MarkJoinedPipeEnds, EndsTwoMillimetresApartDoNotJoin) {
    std::vector<StructurePrimitive> chain = lChain();
    chain[1].center_x_mm -= 2.0;
    chain[2].center_x_mm -= 2.0;
    markJoinedPipeEnds(&chain);
    EXPECT_FALSE(chain[0].end_joined);
    EXPECT_FALSE(chain[1].start_joined);
    EXPECT_TRUE(chain[1].end_joined);  // the corner and the second arc moved together
}

TEST(MarkJoinedPipeEnds, ADifferentRadiusDoesNotJoin) {
    std::vector<StructurePrimitive> chain = lChain();
    chain[1].radius_mm += 50.0;
    markJoinedPipeEnds(&chain);
    for (StructurePrimitive const& s : chain) {
        EXPECT_FALSE(s.start_joined);
        EXPECT_FALSE(s.end_joined);
    }
}

TEST(MarkJoinedPipeEnds, EndsFacingTheSameWayDoNotJoin) {
    StructurePrimitive const a = halfPipe(0.0, 0.0, 6000.0, 0.0);
    std::vector<StructurePrimitive> twins = {a, a};
    markJoinedPipeEnds(&twins);
    for (StructurePrimitive const& s : twins) {
        EXPECT_FALSE(s.start_joined);
        EXPECT_FALSE(s.end_joined);
    }
}

TEST(MarkJoinedPipeEnds, ASlopedArcNeverJoins) {
    std::vector<StructurePrimitive> chain = lChain();
    chain[0].slope = 0.1;
    chain[0].center_z_mm = 6000.0 - 0.1 * k_len / 2.0;  // its end lands at the corner's height
    markJoinedPipeEnds(&chain);
    EXPECT_FALSE(chain[0].end_joined);
    EXPECT_FALSE(chain[1].start_joined);
}

TEST(MarkJoinedPipeEnds, ABowlJoinsItsArcAtBothItsHalves) {
    StructurePrimitive arc = halfPipe(1000.0, 2000.0, 6000.0, 0.3);
    arc.grid_offset_y_mm = k_grid0;
    std::vector<StructurePrimitive> all = {arc};
    for (StructurePrimitive const& b : bowlEndsFor(arc, true, true)) all.push_back(b);
    markJoinedPipeEnds(&all);
    ASSERT_EQ(all.size(), 3u);
    EXPECT_TRUE(all[0].start_joined);
    EXPECT_TRUE(all[0].end_joined);
    for (std::size_t i = 1; i < 3; ++i) {
        EXPECT_TRUE(all[i].start_joined) << i;
        EXPECT_TRUE(all[i].end_joined) << i;
    }
    // Each bowl continues its arc's grid: its value at both ends is the arc's at that end.
    EXPECT_NEAR(all[1].grid_offset_y_mm, -k_len / 2.0 + k_grid0, 1e-6);
    EXPECT_NEAR(all[2].grid_offset_y_mm, k_len / 2.0 + k_grid0, 1e-6);
}

TEST(MarkJoinedPipeEnds, NeverClearsAFlag) {
    StructurePrimitive a = halfPipe(0.0, 0.0, 6000.0, 0.0);
    a.start_joined = true;
    std::vector<StructurePrimitive> one = {a};
    markJoinedPipeEnds(&one);
    EXPECT_TRUE(one[0].start_joined);
    EXPECT_FALSE(one[0].end_joined);
}

// --- .ubdmap and spawn top ---

TEST(PipeMapData, PipeFieldsRoundTripThroughTheUbdmap) {
    GameMap map = flatFloor();
    StructurePrimitive arc = halfPipe(0.0, 0.0, 6000.0, 0.3);
    arc.slope = -0.2;
    arc.start_joined = true;
    StructurePrimitive c = corner(-5000.0, 1000.0, 6000.0, 1.1, 2.0);
    c.end_joined = true;
    c.grid_offset_y_mm = 4321.5;
    map.structures = {arc, c};
    char const* dir = std::getenv("TEST_TMPDIR");
    std::string const path = std::string(dir != nullptr ? dir : ".") + "/pipe_bend.ubdmap";
    saveMap(map, path);
    GameMap const back = loadMap(path);
    ASSERT_EQ(back.structures.size(), 2u);
    EXPECT_EQ(back.structures[0].kind, StructureKind::k_arc);
    EXPECT_EQ(back.structures[0].slope, -0.2);
    EXPECT_TRUE(back.structures[0].start_joined);
    EXPECT_FALSE(back.structures[0].end_joined);
    EXPECT_EQ(back.structures[1].kind, StructureKind::k_bend);
    EXPECT_EQ(back.structures[1].bend_radius_mm, c.bend_radius_mm);
    EXPECT_EQ(back.structures[1].bend_rad, 2.0);
    EXPECT_FALSE(back.structures[1].start_joined);
    EXPECT_TRUE(back.structures[1].end_joined);
    EXPECT_EQ(back.structures[1].grid_offset_y_mm, 4321.5);
}

TEST(PipeMapData, ASpawnOverABendStandsOnItsOuterRing) {
    GameMap map = flatFloor();
    StructurePrimitive const c = corner(0.0, 0.0, 2000.0, 0.0, k_pi / 2.0);
    map.structures = {c};
    double const r_out = k_pipe_r + k_wall;
    // Over the centreline inside the range: the top of the ring.
    double const x = k_corner_r * std::cos(k_pi / 4.0);
    double const y = k_corner_r * std::sin(k_pi / 4.0);
    EXPECT_QUANTITY_NEAR(spawnSurfaceHeight(map, x * mm, y * mm), (2000.0 + r_out) * mm, 1.0 * mm);
    // Outside the revolution range only the floor is left.
    EXPECT_LT(spawnSurfaceHeight(map, -k_corner_r * mm, 0.0 * mm), 2000.0 * mm);
}

// --- footprint and spawn top ---

namespace {

// Whether plan point (x, y) lies inside the counter-clockwise convex quad, within tol mm.
bool insideQuad(StructureFootprint const& f, double x, double y, double tol) {
    for (std::size_t i = 0; i < 4; ++i) {
        FootprintPoint const a = f.corners[i];
        FootprintPoint const b = f.corners[(i + 1) % 4];
        double const ex = b.x_mm - a.x_mm;
        double const ey = b.y_mm - a.y_mm;
        double const len = std::hypot(ex, ey);
        if (len == 0.0) continue;
        double const cross = (ex * (y - a.y_mm) - ey * (x - a.x_mm)) / len;  // >= 0: left of edge
        if (cross < -tol) return false;
    }
    return true;
}

}  // namespace

TEST(PipeFootprint, CoversThePlanProjectionAndTopOfEverySampledSolidPoint) {
    StructurePrimitive up = halfPipe(3000.0, -1500.0, 6000.0, 0.6);
    up.slope = 1.0 / 3.0;
    StructurePrimitive down = up;
    down.slope = -1.0 / 3.0;
    StructurePrimitive partial_sweep = corner(500.0, 800.0, 6000.0, -0.7, 3.0 * k_pi / 2.0);
    partial_sweep.sweep_start_rad = 0.0;
    partial_sweep.sweep_rad = k_pi / 2.0;
    StructurePrimitive full_ring = corner(500.0, 800.0, 6000.0, 1.2, k_pi / 3.0);
    full_ring.sweep_start_rad = 0.0;
    full_ring.sweep_rad = 2.0 * k_pi;
    std::vector<StructurePrimitive> const shapes = {
        up,
        down,
        corner(1000.0, -2000.0, 6000.0, 0.4, k_pi / 2.0),
        corner(0.0, 0.0, 6000.0, 2.5, 3.0 * k_pi / 2.0),
        partial_sweep,
        full_ring,
        bowl(0.0, k_pi / 2.0, k_pi),
        bowl(-k_pi / 2.0, k_pi / 2.0, k_pi),
        bowl(0.0, k_pi / 2.0, k_pi / 3.0),
        bowl(-k_pi / 2.0, k_pi / 4.0, 2.0 * k_pi / 3.0),
    };
    for (std::size_t i = 0; i < shapes.size(); ++i) {
        StructurePrimitive const& s = shapes[i];
        StructureFootprint const f = structureFootprint(s);
        double const reach = s.bend_radius_mm + s.length_mm / 2.0 + k_pipe_r + k_wall + 500.0;
        double const half_z = k_pipe_r + k_wall + std::abs(s.slope) * s.length_mm / 2.0 + 500.0;
        int inside = 0;
        for (Vec3<double> const& p : samplesAround(s, reach, half_z, 20000, 3)) {
            if (!structureContainsPoint(s, p)) continue;
            ++inside;
            EXPECT_TRUE(insideQuad(f, p.x, p.y, 1e-6))
                << "shape " << i << " at " << p.x << ", " << p.y << ", " << p.z;
            EXPECT_LE(p.z, f.top_z_mm + 1e-6) << "shape " << i;
        }
        EXPECT_GT(inside, 0) << "shape " << i;
    }
}

TEST(PipeMapData, ASpawnOverASlopedArcStandsOnItsLiftedRing) {
    GameMap map = flatFloor();
    StructurePrimitive arc = halfPipe(0.0, 0.0, 2000.0, 0.0);
    arc.slope = 1.0 / 3.0;
    map.structures = {arc};
    double const r_out = k_pipe_r + k_wall;
    for (double y : {-5000.0, 0.0, 5000.0}) {
        EXPECT_QUANTITY_NEAR(spawnSurfaceHeight(map, 0.0 * mm, y * mm),
                             (2000.0 + arc.slope * y + r_out) * mm, 1.0 * mm)
            << y;
    }
    // Stepping uphill raises the spawn.
    EXPECT_LT(spawnSurfaceHeight(map, 2000.0 * mm, -3000.0 * mm),
              spawnSurfaceHeight(map, 2000.0 * mm, 3000.0 * mm));
}

}  // namespace unbound
