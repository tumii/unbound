/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// capsuleStructureOverlap for an upright axis partly or wholly inside a solid (collision.hpp's
// "Structure primitives" comment): one push by normal * penetration parts the two, no shorter move
// does for a convex solid, the contact lies on the surface, a pipe's wall is noticed by every axis
// with a stretch in it, and a sphere leaves through the nearest face.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/first_hit.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/structure_frame.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_pi = std::numbers::pi;
constexpr double k_body_r = 300.0;
// How much thinner the capsule is when it is asked whether a push cleared the solid.
constexpr double k_clear_slack = 0.1;

struct Solid {
    std::string name;
    StructurePrimitive shape;
};

// An upright axis: its lower end and its length, mm.
struct Axis {
    Vec3<double> bottom;
    double length = 0.0;

    [[nodiscard]] Vec3<double> top() const { return {bottom.x, bottom.y, bottom.z + length}; }
    [[nodiscard]] Axis movedBy(Vec3<double> const& d) const { return {bottom + d, length}; }
};

struct Hit {
    bool hit = false;
    Vec3<double> normal{};
    Length penetration{};
    Vec3<Length> contact{};
};

Vec3<Length> len(Vec3<double> const& v) { return {v.x * mm, v.y * mm, v.z * mm}; }
Vec3<double> mmOf(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

Hit overlap(StructurePrimitive const& s, Axis const& a, double radius) {
    Hit h;
    h.hit = capsuleStructureOverlap(len(a.bottom), len(a.top()), radius * mm, s, &h.normal,
                                    &h.penetration, &h.contact);
    return h;
}

Axis pushed(Axis const& a, Hit const& h) {
    return a.movedBy(h.normal * h.penetration.numerical_value_in(mm));
}

// How many pushes by normal * penetration clear the body, at most `limit` + 1.
int pushesToClear(StructurePrimitive const& s, Axis a, int limit) {
    for (int n = 0; n <= limit; ++n) {
        if (!overlap(s, a, k_body_r - k_clear_slack).hit) return n;
        a = pushed(a, overlap(s, a, k_body_r));
    }
    return limit + 1;
}

// Evenly spread unit vectors.
std::vector<Vec3<double>> directions(int n) {
    std::vector<Vec3<double>> out;
    double const golden = k_pi * (3.0 - std::sqrt(5.0));
    for (int i = 0; i < n; ++i) {
        double const z = 1.0 - 2.0 * (i + 0.5) / n;
        double const r = std::sqrt(1.0 - z * z);
        out.push_back({r * std::cos(golden * i), r * std::sin(golden * i), z});
    }
    return out;
}

bool ballInside(StructurePrimitive const& s, Vec3<double> const& centre, double radius) {
    static std::vector<Vec3<double>> const k_dirs = directions(200);
    return structureContainsPoint(s, centre) && std::ranges::all_of(k_dirs, [&](auto const& d) {
               return structureContainsPoint(s, centre + d * radius);
           });
}

// Whether the solid's surface passes within 0.01 mm of `p`: points that near lie on both sides.
bool onSurface(StructurePrimitive const& s, Vec3<double> const& p) {
    static std::vector<Vec3<double>> const k_dirs = directions(400);
    int inside = 0;
    for (Vec3<double> const& d : k_dirs) inside += structureContainsPoint(s, p + d * 0.01) ? 1 : 0;
    return inside > 0 && inside < static_cast<int>(k_dirs.size());
}

StructurePrimitive placed(StructureKind kind) {
    StructurePrimitive s;
    s.kind = kind;
    s.center_x_mm = 700.0;
    s.center_y_mm = -400.0;
    s.center_z_mm = 5000.0;
    s.yaw_rad = 0.4;
    return s;
}

StructurePrimitive block(StructureKind kind, double hx, double hy, double hz) {
    StructurePrimitive s = placed(kind);
    s.half_x_mm = hx;
    s.half_y_mm = hy;
    s.half_z_mm = hz;
    return s;
}

StructurePrimitive tilted(StructurePrimitive s, double pitch, double roll) {
    s.pitch_rad = pitch;
    s.roll_rad = roll;
    return s;
}

StructurePrimitive tapered(StructurePrimitive s) {
    s.top_inset_neg_x_mm = 600.0;
    s.top_inset_pos_x_mm = -300.0;
    s.top_inset_neg_y_mm = 200.0;
    s.top_inset_pos_y_mm = 500.0;
    return s;
}

StructurePrimitive frustum(double bottom_r, double top_r) {
    StructurePrimitive s = placed(StructureKind::k_frustum);
    s.radius_mm = bottom_r;
    s.top_radius_mm = top_r;
    s.half_z_mm = 900.0;
    return s;
}

std::vector<Solid> convexSolids() {
    StructurePrimitive const box = block(StructureKind::k_box, 1500.0, 900.0, 1100.0);
    StructurePrimitive const wall = block(StructureKind::k_box, 100.0, 3000.0, 2500.0);
    StructurePrimitive const wedge = block(StructureKind::k_wedge, 2500.0, 1500.0, 800.0);
    return {{"box", box},
            {"thin wall", wall},
            {"tapered box", tapered(box)},
            {"tilted box", tilted(box, 0.3, -0.7)},
            {"box on its edge", tilted(box, 0.0, k_pi / 4.0)},
            {"tilted tapered box", tilted(tapered(box), -0.5, 0.4)},
            {"wedge", wedge},
            {"tilted wedge", tilted(wedge, 0.4, 2.0)},
            {"cylinder", frustum(1200.0, 1200.0)},
            {"narrowing frustum", frustum(1800.0, 700.0)},
            {"widening frustum", frustum(700.0, 1800.0)},
            {"cone", frustum(1500.0, 0.0)}};
}

constexpr double k_pipe_r = 3000.0;
constexpr double k_wall = 300.0;

StructurePrimitive pipe(double sweep_start, double sweep, ArcEdge edge, double slope = 0.0) {
    StructurePrimitive s = placed(StructureKind::k_arc);
    s.radius_mm = k_pipe_r;
    s.thickness_mm = k_wall;
    s.sweep_start_rad = sweep_start;
    s.sweep_rad = sweep;
    s.length_mm = 8000.0;
    s.arc_edge = edge;
    s.slope = slope;
    return s;
}

StructurePrimitive bend(StructurePrimitive s, double bend_radius, double bend_angle) {
    s.kind = StructureKind::k_bend;
    s.length_mm = 0.0;
    s.bend_radius_mm = bend_radius;
    s.bend_rad = bend_angle;
    return s;
}

StructurePrimitive convexRide(StructurePrimitive s) {
    s.arc_concave = false;
    return s;
}

std::vector<Solid> levelPipes() {
    ArcEdge const cut = ArcEdge::k_straight;
    ArcEdge const lip = ArcEdge::k_rounded;
    // The ends of `slanted` lie 45 degrees below and above +x, so an upright axis crosses its cuts.
    StructurePrimitive const slanted_cut = pipe(k_pi / 4.0, k_pi / 2.0, cut);
    StructurePrimitive const slanted_lip = pipe(k_pi / 4.0, k_pi / 2.0, lip);
    return {{"half pipe, cut", pipe(-k_pi / 2.0, k_pi, cut)},
            {"half pipe, lip", pipe(-k_pi / 2.0, k_pi, lip)},
            {"slanted cut", slanted_cut},
            {"slanted lip", slanted_lip},
            {"convex ride, cut", convexRide(slanted_cut)},
            {"closed pipe", pipe(0.0, 2.0 * k_pi, cut)},
            {"corner, cut", bend(slanted_cut, 6000.0, k_pi / 2.0)},
            {"corner, lip", bend(slanted_lip, 6000.0, k_pi / 2.0)},
            {"bowl, lip", bend(pipe(0.0, k_pi / 2.0, lip), 0.0, k_pi)}};
}

std::vector<Solid> slopedPipes() {
    return {{"sloped half pipe, cut", pipe(-k_pi / 2.0, k_pi, ArcEdge::k_straight, 1.0 / 3.0)},
            {"sloped slanted cut", pipe(k_pi / 4.0, k_pi / 2.0, ArcEdge::k_straight, -0.25)},
            {"sloped slanted lip", pipe(k_pi / 4.0, k_pi / 2.0, ArcEdge::k_rounded, 1.0 / 3.0)}};
}

std::vector<Solid> operator+(std::vector<Solid> a, std::vector<Solid> const& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

// The solid's cross-section angle and shell radius, whatever the pipe: a point at local in-plane
// (s, z) of plane `along` (mm along a straight pipe, radians round a bend).
Vec3<double> pipePoint(StructurePrimitive const& s, double angle, double radius, double along) {
    double const in_plane = radius * std::sin(angle);
    double const z = -radius * std::cos(angle);
    if (s.kind == StructureKind::k_arc) {
        return structureWorldPoint(s, {in_plane, along, z + s.slope * along});
    }
    double const d = s.bend_radius_mm + in_plane;
    return {s.center_x_mm + d * std::cos(s.yaw_rad + along),
            s.center_y_mm + d * std::sin(s.yaw_rad + along), s.center_z_mm + z};
}

// A point with a ball of `margin` round it inside the solid. A pipe's stays off its length ends,
// which are never the way out.
Vec3<double> pointInside(StructurePrimitive const& s, std::mt19937_64& rng, double margin) {
    std::uniform_real_distribution<double> unit(-1.0, 1.0);
    bool const is_pipe = s.kind == StructureKind::k_arc || s.kind == StructureKind::k_bend;
    double const reach = std::max({s.half_x_mm + 300.0, s.half_y_mm + 500.0, s.half_z_mm,
                                   s.radius_mm, s.top_radius_mm}) +
                         s.half_z_mm;
    while (true) {
        Vec3<double> p{s.center_x_mm + unit(rng) * reach, s.center_y_mm + unit(rng) * reach,
                       s.center_z_mm + unit(rng) * reach};
        if (is_pipe) {
            double const inner = s.arc_concave ? k_pipe_r : k_pipe_r - k_wall;
            double const lip = k_wall / k_pipe_r;
            double const angle =
                s.sweep_start_rad - lip + (unit(rng) + 1.0) / 2.0 * (s.sweep_rad + 2.0 * lip);
            double const along = s.kind == StructureKind::k_arc
                                     ? unit(rng) * (s.length_mm / 2.0 - 500.0)
                                     : s.bend_rad * (0.5 + 0.3 * unit(rng));
            p = pipePoint(s, angle, inner + (unit(rng) + 1.0) / 2.0 * k_wall, along);
            // Beside a bowl's axis its two end planes are near too.
            bool const is_bowl = s.kind == StructureKind::k_bend && s.bend_radius_mm == 0.0;
            if (is_bowl && std::hypot(p.x - s.center_x_mm, p.y - s.center_y_mm) < 500.0) continue;
        }
        if (ballInside(s, p, margin)) return p;
    }
}

// An axis of `length` through a point inside the solid, that point anywhere along it.
Axis axisThrough(Vec3<double> const& p, double length, std::mt19937_64& rng) {
    std::uniform_real_distribution<double> below(0.0, length);
    return {{p.x, p.y, p.z - below(rng)}, length};
}

bool whollyInside(StructurePrimitive const& s, Axis const& a) {
    return structureContainsPoint(s, a.bottom) && structureContainsPoint(s, a.top());
}

std::string describe(Solid const& s, Axis const& a) {
    return s.name + ", axis bottom (" + std::to_string(a.bottom.x) + ", " +
           std::to_string(a.bottom.y) + ", " + std::to_string(a.bottom.z) + ") length " +
           std::to_string(a.length);
}

TEST(AxisInsideSolidTest, OnePushTakesTheWholeBodyOutOfAConvexSolid) {
    std::mt19937_64 rng(1);
    for (Solid const& s : convexSolids()) {
        int wholly = 0;
        int partly = 0;
        for (double const length : {200.0, 1200.0, 12000.0}) {
            for (int i = 0; i < 300; ++i) {
                Axis const a = axisThrough(pointInside(s.shape, rng, 1.0), length, rng);
                SCOPED_TRACE(describe(s, a));
                Hit const h = overlap(s.shape, a, k_body_r);
                ASSERT_TRUE(h.hit);
                EXPECT_GE(h.penetration, k_body_r * mm);
                EXPECT_NEAR(magnitude(h.normal), 1.0, 1e-9);
                EXPECT_FALSE(overlap(s.shape, pushed(a, h), k_body_r - k_clear_slack).hit);
                (whollyInside(s.shape, a) ? wholly : partly) += 1;
            }
        }
        EXPECT_GT(wholly, 20) << s.name;
        EXPECT_GT(partly, 20) << s.name;
    }
}

TEST(AxisInsideSolidTest, NoShorterMoveTakesTheAxisOutOfAConvexSolid) {
    std::mt19937_64 rng(2);
    std::vector<Vec3<double>> const dirs = directions(400);
    for (Solid const& s : convexSolids()) {
        for (double const length : {0.0, 1200.0, 12000.0}) {
            for (int i = 0; i < 40; ++i) {
                Axis const a = axisThrough(pointInside(s.shape, rng, 5.0), length, rng);
                SCOPED_TRACE(describe(s, a));
                Hit const h = overlap(s.shape, a, k_body_r);
                ASSERT_TRUE(h.hit);
                double const move = h.penetration.numerical_value_in(mm) - k_body_r;
                for (Vec3<double> const& d : dirs) {
                    ASSERT_TRUE(overlap(s.shape, a.movedBy(d * (move - 1.0)), 0.0).hit)
                        << "leaves along " << d.x << ", " << d.y << ", " << d.z << " before "
                        << move;
                }
            }
        }
    }
}

TEST(AxisInsideSolidTest, TheContactLiesOnTheSurface) {
    std::mt19937_64 rng(3);
    for (Solid const& s : convexSolids() + levelPipes() + slopedPipes()) {
        for (double const length : {0.0, 1200.0}) {
            for (int i = 0; i < 100; ++i) {
                Axis const a = axisThrough(pointInside(s.shape, rng, 1.0), length, rng);
                Hit const h = overlap(s.shape, a, k_body_r);
                ASSERT_TRUE(h.hit) << describe(s, a);
                EXPECT_TRUE(onSurface(s.shape, mmOf(h.contact))) << describe(s, a);
            }
        }
    }
}

TEST(AxisInsideSolidTest, AFootDeepUnderALargeTopGoesUpByItsDepthHoweverTallTheBody) {
    StructurePrimitive const box = block(StructureKind::k_box, 20000.0, 20000.0, 5000.0);
    double const top = box.center_z_mm + box.half_z_mm;
    for (double const length : {200.0, 1000.0, 1200.0, 5000.0}) {
        Axis const a{{box.center_x_mm, box.center_y_mm, top - 1000.0}, length};
        Hit const h = overlap(box, a, k_body_r);
        ASSERT_TRUE(h.hit) << length;
        EXPECT_NEAR(h.normal.z, 1.0, 1e-9) << length;
        EXPECT_QUANTITY_NEAR(h.penetration, 1300.0 * mm, 1e-6 * mm);
        // The exit point of the deepest axis end.
        EXPECT_QUANTITY_NEAR(h.contact.x, a.bottom.x * mm, 1e-6 * mm);
        EXPECT_QUANTITY_NEAR(h.contact.y, a.bottom.y * mm, 1e-6 * mm);
        EXPECT_QUANTITY_NEAR(h.contact.z, top * mm, 1e-6 * mm);
    }
}

TEST(AxisInsideSolidTest, ATallAxisThroughATiltedBoxLeavesLevel) {
    // Far longer than the box is high, so that no way over the top or under the bottom is shorter.
    StructurePrimitive const box = block(StructureKind::k_box, 1500.0, 900.0, 1100.0);
    for (StructurePrimitive const& s : {tilted(box, 0.0, k_pi / 4.0), tilted(box, 0.3, -0.7)}) {
        Axis const a{{s.center_x_mm + 200.0, s.center_y_mm, s.center_z_mm - 50000.0}, 100000.0};
        Hit const h = overlap(s, a, k_body_r);
        ASSERT_TRUE(h.hit);
        EXPECT_NEAR(h.normal.z, 0.0, 1e-9);
        EXPECT_TRUE(onSurface(s, mmOf(h.contact)));
        EXPECT_FALSE(overlap(s, pushed(a, h), k_body_r - k_clear_slack).hit);
    }
}

TEST(AxisInsideSolidTest, AnAxisThroughASpheresCentreIsReportedAndOutAfterTwoPushes) {
    StructurePrimitive ball = placed(StructureKind::k_sphere);
    ball.radius_mm = 1500.0;
    for (double const below : {0.0, 1.0, 400.0, 1200.0, 1750.0}) {  // of the axis under the centre
        for (double const above : {0.0, 600.0, 3000.0}) {
            Axis const a{{ball.center_x_mm, ball.center_y_mm, ball.center_z_mm - below},
                         below + above};
            SCOPED_TRACE(describe({"sphere", ball}, a));
            Hit const h = overlap(ball, a, k_body_r);
            ASSERT_TRUE(h.hit);
            EXPECT_NEAR(h.normal.z, 1.0, 1e-9);
            EXPECT_QUANTITY_NEAR(h.penetration, (ball.radius_mm + k_body_r) * mm, 1e-6 * mm);
            EXPECT_LE(pushesToClear(ball, a, 2), 2);
        }
    }
}

// --- pipes ------------------------------------------------------------------------------------

TEST(AxisInsidePipeWallTest, EveryAxisWithAPointWellInsideTheWallOverlaps) {
    std::mt19937_64 rng(4);
    for (Solid const& s : levelPipes() + slopedPipes()) {
        for (double const length : {200.0, 1200.0, 5000.0}) {
            for (int i = 0; i < 300; ++i) {
                Axis const a = axisThrough(pointInside(s.shape, rng, 5.0), length, rng);
                Hit const h = overlap(s.shape, a, k_body_r);
                ASSERT_TRUE(h.hit) << describe(s, a);
                EXPECT_GE(h.penetration, k_body_r * mm / std::hypot(1.0, s.shape.slope))
                    << describe(s, a);
            }
        }
    }
}

TEST(AxisInsidePipeWallTest, AnAxisAcrossACutALipOrTheWholeWallOverlapsAndOnePushClearsIt) {
    ArcEdge const cut = ArcEdge::k_straight;
    ArcEdge const lip = ArcEdge::k_rounded;
    double const mid = k_pipe_r + k_wall / 2.0;
    struct Case {
        char const* name;
        StructurePrimitive pipe;
        double angle;  // of the wall point the axis's middle passes through
    };
    double const inside_end = k_pi / 4.0 + 50.0 / mid;
    for (Case const& c :
         {Case{"across a cut", pipe(k_pi / 4.0, k_pi / 2.0, cut), inside_end},
          Case{"across a lip", pipe(k_pi / 4.0, k_pi / 2.0, lip), inside_end},
          Case{"through the floor", pipe(-k_pi / 2.0, k_pi, cut), 0.0},
          Case{"through the slanted flank", pipe(-k_pi / 2.0, k_pi, cut), k_pi / 4.0}}) {
        StructurePrimitive const corner = bend(c.pipe, 6000.0, k_pi / 2.0);
        for (auto const& [shape, along] : {std::pair{c.pipe, 0.0}, std::pair{corner, 0.8}}) {
            Vec3<double> const p = pipePoint(shape, c.angle, mid, along);
            Axis const a{{p.x, p.y, p.z - 600.0}, 1200.0};
            SCOPED_TRACE(c.name);
            ASSERT_FALSE(structureContainsPoint(shape, a.bottom));
            ASSERT_FALSE(structureContainsPoint(shape, a.top()));
            Hit const h = overlap(shape, a, k_body_r);
            ASSERT_TRUE(h.hit);
            EXPECT_GT(h.penetration, k_body_r * mm);
            EXPECT_FALSE(overlap(shape, pushed(a, h), k_body_r - k_clear_slack).hit);
        }
    }
}

TEST(AxisInsidePipeWallTest, AFewPushesClearEveryPipe) {
    std::mt19937_64 rng(5);
    constexpr int k_few = 5;
    for (Solid const& s : levelPipes() + slopedPipes()) {
        for (int i = 0; i < 400; ++i) {
            Axis const a = axisThrough(pointInside(s.shape, rng, 1.0), 1200.0, rng);
            EXPECT_LE(pushesToClear(s.shape, a, k_few), k_few) << describe(s, a);
        }
    }
}

TEST(AxisInsidePipeWallTest, BesideABowlsAxisASecondPushClearsIt) {
    std::mt19937_64 rng(10);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    for (ArcEdge const edge : {ArcEdge::k_straight, ArcEdge::k_rounded}) {
        for (double const turn : {k_pi, 2.0 * k_pi}) {
            StructurePrimitive const bowl = bend(pipe(0.0, k_pi / 2.0, edge), 0.0, turn);
            for (int i = 0; i < 2000; ++i) {
                // Within 500 mm of the axis, anywhere in the wall.
                Vec3<double> const p = pipePoint(bowl, unit(rng) * 500.0 / (k_pipe_r + k_wall),
                                                 k_pipe_r + unit(rng) * k_wall, turn * unit(rng));
                Axis const a = axisThrough(p, 1200.0, rng);
                SCOPED_TRACE(describe({"bowl", bowl}, a));
                ASSERT_TRUE(overlap(bowl, a, k_body_r).hit);
                EXPECT_LE(pushesToClear(bowl, a, 2), 2);
            }
        }
    }
}

// firstHit judges the start pose by the same overlap test (first_hit.hpp).
TEST(AxisInsidePipeWallTest, ABodyStartingPartlyInTheWallHitsAtTheStart) {
    std::mt19937_64 rng(8);
    for (Solid const& s : levelPipes() + slopedPipes()) {
        for (int i = 0; i < 100; ++i) {
            Axis const a = axisThrough(pointInside(s.shape, rng, 5.0), 1200.0, rng);
            SCOPED_TRACE(describe(s, a));
            std::optional<FirstHit> const h =
                firstHit(s.shape, {a.bottom, {4000.0, -3000.0, 1000.0}, k_body_r, a.length});
            ASSERT_TRUE(h.has_value());
            EXPECT_EQ(h->t, 0.0);
            Hit const start = overlap(s.shape, a, k_body_r);
            EXPECT_NEAR(dot(h->normal, start.normal), 1.0, 1e-6);
        }
    }
}

TEST(AxisInsidePipeWallTest, ABodyFlyingAtAPipeStopsBeforeItsAxisEntersTheWall) {
    std::mt19937_64 rng(9);
    std::uniform_real_distribution<double> unit(-1.0, 1.0);
    for (Solid const& s : levelPipes() + slopedPipes()) {
        int flights = 0;
        for (int i = 0; i < 200; ++i) {
            Axis const end = axisThrough(pointInside(s.shape, rng, 5.0), 1200.0, rng);
            Vec3<double> const back{unit(rng) * 5000.0, unit(rng) * 5000.0, unit(rng) * 5000.0};
            Axis const start = end.movedBy(back);
            if (overlap(s.shape, start, k_body_r + 1.0).hit) continue;
            ++flights;
            SCOPED_TRACE(describe(s, start));
            std::optional<FirstHit> const h =
                firstHit(s.shape, {start.bottom, -back, k_body_r, start.length});
            ASSERT_TRUE(h.has_value());
            EXPECT_GT(h->t, 0.0);
            Hit const there = overlap(s.shape, start.movedBy(-back * h->t), k_body_r);
            if (there.hit) {
                EXPECT_LE(there.penetration, (k_first_hit_tolerance_mm + 1e-6) * mm);
            }
        }
        EXPECT_GT(flights, 50) << s.name;
    }
}

// --- spheres ----------------------------------------------------------------------------------

TEST(AxisInsideSolidTest, ASphereLeavesThroughTheNearestFaceOfEveryKind) {
    StructurePrimitive ball = placed(StructureKind::k_sphere);
    ball.radius_mm = 1500.0;
    StructurePrimitive rock = placed(StructureKind::k_capsule);
    rock.radius_mm = 800.0;
    rock.half_z_mm = 1000.0;
    rock.pitch_rad = 0.6;
    std::mt19937_64 rng(6);
    std::vector<Solid> const round = {{"sphere", ball}, {"capsule", rock}};
    for (Solid const& s : convexSolids() + levelPipes() + round) {
        for (int i = 0; i < 100; ++i) {
            Axis const a{pointInside(s.shape, rng, 1.0), 0.0};
            SCOPED_TRACE(describe(s, a));
            Hit const h = overlap(s.shape, a, k_body_r);
            ASSERT_TRUE(h.hit);
            double const depth = h.penetration.numerical_value_in(mm) - k_body_r;
            // Nothing outside is nearer than the exit, and the exit is outside.
            EXPECT_TRUE(ballInside(s.shape, a.bottom, depth - 0.01));
            EXPECT_FALSE(structureContainsPoint(s.shape, a.bottom + h.normal * (depth + 0.01)));
        }
    }
}

TEST(AxisInsideSolidTest, ASphereInASlopedPipeIsTheLevelOneOntoTheTrueNormal) {
    std::mt19937_64 rng(7);
    for (Solid const& s : slopedPipes()) {
        StructurePrimitive level = s.shape;
        level.slope = 0.0;
        for (int i = 0; i < 100; ++i) {
            Vec3<double> const p = pointInside(level, rng, 1.0);
            double const lift = s.shape.slope * structureLocalPoint(level, p).y;
            Hit const l = overlap(level, {p, 0.0}, k_body_r);
            Hit const h = overlap(s.shape, {{p.x, p.y, p.z + lift}, 0.0}, k_body_r);
            ASSERT_TRUE(l.hit) << s.name;
            ASSERT_TRUE(h.hit) << s.name;
            double const k = std::hypot(1.0, s.shape.slope * l.normal.z);
            EXPECT_QUANTITY_NEAR(h.penetration, l.penetration / k, 1e-6 * mm);
            EXPECT_NEAR(h.normal.z, l.normal.z / k, 1e-9) << s.name;
            EXPECT_QUANTITY_NEAR(h.contact.z, l.contact.z + lift * mm, 1e-6 * mm);
        }
    }
}

}  // namespace
}  // namespace unbound
