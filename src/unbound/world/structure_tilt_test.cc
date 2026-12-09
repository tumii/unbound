/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <numbers>
#include <random>
#include <string>
#include <vector>

#include "src/unbound/world/flat_map.hpp"
#include "src/unbound/world/jet_clearance.hpp"
#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/structure_bounds.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/structure_footprint.hpp"
#include "src/unbound/world/structure_frame.hpp"
#include "src/unbound/world/structure_reflect.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

// A tilted box or wedge (pitch_rad, roll_rad) through every world-side geometry query: the frame
// (structure_frame.hpp), containment, footprint, bounds, mirroring, map orientation and the
// .map.ubd round trip. Checked as relations to the untilted twin and to the documented frame.
namespace unbound {
namespace {

using V = Vec3<double>;
constexpr double k_pi = std::numbers::pi;
constexpr double k_unit_tol = 1e-9;
constexpr double k_mm_tol = 1e-6;

void expectVecNear(V const& a, V const& b, double tol) {
    EXPECT_NEAR(a.x, b.x, tol);
    EXPECT_NEAR(a.y, b.y, tol);
    EXPECT_NEAR(a.z, b.z, tol);
}

StructurePrimitive box(double hx, double hy, double hz) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = 1200.0;
    s.center_y_mm = -700.0;
    s.center_z_mm = 3000.0;
    s.half_x_mm = hx;
    s.half_y_mm = hy;
    s.half_z_mm = hz;
    return s;
}

StructurePrimitive wedge(double hx, double hy, double hz) {
    StructurePrimitive s = box(hx, hy, hz);
    s.kind = StructureKind::k_wedge;
    return s;
}

StructurePrimitive taperedBox(double inset) {
    StructurePrimitive s = box(2000.0, 1500.0, 1000.0);
    s.top_inset_neg_x_mm = inset;
    s.top_inset_pos_x_mm = inset * 0.5;
    s.top_inset_neg_y_mm = inset * 0.75;
    s.top_inset_pos_y_mm = inset;
    return s;
}

StructurePrimitive tilted(StructurePrimitive s, double yaw, double pitch, double roll) {
    s.yaw_rad = yaw;
    s.pitch_rad = pitch;
    s.roll_rad = roll;
    return s;
}

StructurePrimitive untiltedTwin(StructurePrimitive s) {
    s.pitch_rad = 0.0;
    s.roll_rad = 0.0;
    return s;
}

StructurePrimitive arc() {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.radius_mm = 2000.0;
    s.sweep_rad = k_pi / 2;
    s.length_mm = 3000.0;
    return s;
}

StructurePrimitive bend() {
    StructurePrimitive s = arc();
    s.kind = StructureKind::k_bend;
    s.bend_radius_mm = 4000.0;
    s.bend_rad = k_pi / 2;
    return s;
}

StructurePrimitive frustum() {
    StructurePrimitive s;
    s.kind = StructureKind::k_frustum;
    s.radius_mm = 1500.0;
    s.top_radius_mm = 500.0;
    s.half_z_mm = 1000.0;
    return s;
}

StructurePrimitive sphere() {
    StructurePrimitive s;
    s.kind = StructureKind::k_sphere;
    s.radius_mm = 1000.0;
    return s;
}

std::vector<StructurePrimitive> nonTiltingKinds() { return {arc(), bend(), frustum(), sphere()}; }

std::vector<StructurePrimitive> tiltableShapes() {
    return {box(2000.0, 1500.0, 1000.0), taperedBox(400.0), taperedBox(-300.0),
            wedge(2000.0, 1500.0, 1000.0)};
}

struct Angles {
    double yaw;
    double pitch;
    double roll;
};

// Random angles over the authored ranges, plus the range boundaries.
std::vector<Angles> sampleAngles(unsigned seed, int n) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> yaw(-2 * k_pi, 2 * k_pi);
    std::uniform_real_distribution<double> pitch(-k_pi / 2, k_pi / 2);
    std::uniform_real_distribution<double> roll(-k_pi, k_pi);
    std::vector<Angles> out = {{0.3, k_pi / 2, 0.0},  {0.3, -k_pi / 2, 0.0},
                               {-1.1, 0.0, k_pi},     {-1.1, 0.0, -k_pi},
                               {2.0, k_pi / 2, k_pi}, {0.0, -k_pi / 2, -k_pi}};
    for (int i = 0; i < n; ++i) {
        out.push_back({yaw(rng), pitch(rng), roll(rng)});
    }
    return out;
}

// Local points sampled in and around a solid with half extents (hx, hy, hz).
std::vector<V> sampleLocal(unsigned seed, int n, double hx, double hy, double hz) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> u(-1.4, 1.4);
    std::vector<V> out;
    for (int i = 0; i < n; ++i) {
        out.push_back({u(rng) * hx, u(rng) * hy, u(rng) * hz});
    }
    return out;
}

// --- structureTilted -------------------------------------------------------------------------

TEST(StructureTilted, UprightBoxAndWedgeAreNotTilted) {
    for (StructurePrimitive const& s : {box(1, 1, 1), wedge(1, 1, 1)}) {
        EXPECT_FALSE(structureTilted(s));
        EXPECT_FALSE(structureTilted(tilted(s, 0.7, -0.0, -0.0)));
    }
}

TEST(StructureTilted, PitchOnlyOrRollOnlyTilts) {
    for (StructurePrimitive const& s : {box(1, 1, 1), wedge(1, 1, 1)}) {
        EXPECT_TRUE(structureTilted(tilted(s, 0.0, 0.2, 0.0)));
        EXPECT_TRUE(structureTilted(tilted(s, 0.0, 0.0, -0.2)));
    }
}

TEST(StructureTilted, OtherKindsAreNeverTilted) {
    for (StructurePrimitive const& s : nonTiltingKinds()) {
        EXPECT_FALSE(structureTilted(tilted(s, 0.4, 0.5, 0.6)));
    }
}

// --- structureAxes ---------------------------------------------------------------------------

TEST(StructureAxes, OrthonormalRightHandedForAnyAngles) {
    for (Angles const& a : sampleAngles(11u, 200)) {
        StructureAxes const ax = structureAxes(tilted(box(1, 1, 1), a.yaw, a.pitch, a.roll));
        EXPECT_NEAR(dot(ax.x, ax.x), 1.0, k_unit_tol);
        EXPECT_NEAR(dot(ax.y, ax.y), 1.0, k_unit_tol);
        EXPECT_NEAR(dot(ax.z, ax.z), 1.0, k_unit_tol);
        EXPECT_NEAR(dot(ax.x, ax.y), 0.0, k_unit_tol);
        EXPECT_NEAR(dot(ax.y, ax.z), 0.0, k_unit_tol);
        EXPECT_NEAR(dot(ax.x, ax.z), 0.0, k_unit_tol);
        expectVecNear(cross(ax.x, ax.y), ax.z, k_unit_tol);
    }
}

TEST(StructureAxes, UntiltedIsTheYawFrame) {
    for (double yaw : {0.0, 0.8, -2.5, k_pi}) {
        StructureAxes const ax = structureAxes(tilted(wedge(1, 1, 1), yaw, 0.0, 0.0));
        expectVecNear(ax.x, V{std::cos(yaw), std::sin(yaw), 0.0}, k_unit_tol);
        expectVecNear(ax.y, V{-std::sin(yaw), std::cos(yaw), 0.0}, k_unit_tol);
        expectVecNear(ax.z, V{0.0, 0.0, 1.0}, k_unit_tol);
    }
}

TEST(StructureAxes, PositivePitchLowersXPositiveRollRaisesY) {
    EXPECT_LT(structureAxes(tilted(box(1, 1, 1), 0.0, 0.3, 0.0)).x.z, 0.0);
    EXPECT_GT(structureAxes(tilted(box(1, 1, 1), 0.0, 0.0, 0.3)).y.z, 0.0);
}

struct Mat3 {
    double m[3][3];
};

Mat3 mul(Mat3 const& a, Mat3 const& b) {
    Mat3 r{};
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            r.m[i][j] = 0.0;
            for (int k = 0; k < 3; ++k) {
                r.m[i][j] += a.m[i][k] * b.m[k][j];
            }
        }
    }
    return r;
}

TEST(StructureAxes, ComposeAsRzRyRx) {
    for (Angles const& a : sampleAngles(23u, 50)) {
        double const cy = std::cos(a.yaw), sy = std::sin(a.yaw);
        double const cp = std::cos(a.pitch), sp = std::sin(a.pitch);
        double const cr = std::cos(a.roll), sr = std::sin(a.roll);
        Mat3 const rz{{{cy, -sy, 0}, {sy, cy, 0}, {0, 0, 1}}};
        Mat3 const ry{{{cp, 0, sp}, {0, 1, 0}, {-sp, 0, cp}}};
        Mat3 const rx{{{1, 0, 0}, {0, cr, -sr}, {0, sr, cr}}};
        Mat3 const r = mul(rz, mul(ry, rx));
        StructureAxes const ax = structureAxes(tilted(box(1, 1, 1), a.yaw, a.pitch, a.roll));
        expectVecNear(ax.x, V{r.m[0][0], r.m[1][0], r.m[2][0]}, k_unit_tol);
        expectVecNear(ax.y, V{r.m[0][1], r.m[1][1], r.m[2][1]}, k_unit_tol);
        expectVecNear(ax.z, V{r.m[0][2], r.m[1][2], r.m[2][2]}, k_unit_tol);
    }
}

TEST(StructureAxes, OtherKindsIgnorePitchAndRoll) {
    for (StructurePrimitive const& s : nonTiltingKinds()) {
        StructureAxes const a = structureAxes(tilted(s, 0.9, 0.5, -0.7));
        StructureAxes const b = structureAxes(tilted(s, 0.9, 0.0, 0.0));
        expectVecNear(a.x, b.x, k_unit_tol);
        expectVecNear(a.y, b.y, k_unit_tol);
        expectVecNear(a.z, b.z, k_unit_tol);
    }
}

// --- structureLocalPoint / structureWorldPoint ----------------------------------------------

TEST(StructureFramePoints, CentreMapsToOriginAndBack) {
    StructurePrimitive const s = tilted(box(1, 1, 1), 0.4, 0.6, -1.2);
    V const centre{s.center_x_mm, s.center_y_mm, s.center_z_mm};
    expectVecNear(structureLocalPoint(s, centre), V{0, 0, 0}, k_mm_tol);
    expectVecNear(structureWorldPoint(s, V{0, 0, 0}), centre, k_mm_tol);
}

TEST(StructureFramePoints, RoundTripsInEitherOrder) {
    std::mt19937 rng(5u);
    std::uniform_real_distribution<double> u(-1e6, 1e6);
    for (Angles const& a : sampleAngles(7u, 40)) {
        StructurePrimitive const s = tilted(wedge(1, 1, 1), a.yaw, a.pitch, a.roll);
        V const p{u(rng), u(rng), u(rng)};
        expectVecNear(structureWorldPoint(s, structureLocalPoint(s, p)), p, k_mm_tol);
        expectVecNear(structureLocalPoint(s, structureWorldPoint(s, p)), p, k_mm_tol);
    }
}

TEST(StructureFramePoints, StepAlongLocalXIsLocalX) {
    StructurePrimitive const s = tilted(box(1, 1, 1), -0.3, 0.7, 2.1);
    V const centre{s.center_x_mm, s.center_y_mm, s.center_z_mm};
    double const k = 1234.5;
    expectVecNear(structureLocalPoint(s, centre + structureAxes(s).x * k), V{k, 0, 0}, k_mm_tol);
}

// --- structureCorners ------------------------------------------------------------------------

TEST(StructureCorners, CountPerKind) {
    EXPECT_EQ(structureCorners(box(1, 1, 1)).count, 8u);
    EXPECT_EQ(structureCorners(taperedBox(300.0)).count, 8u);
    EXPECT_EQ(structureCorners(wedge(1, 1, 1)).count, 6u);
    for (StructurePrimitive const& s : nonTiltingKinds()) {
        EXPECT_EQ(structureCorners(s).count, 0u);
    }
}

TEST(StructureCorners, EachCornerIsContainedAndJustBeyondIsNot) {
    for (StructurePrimitive const& shape : tiltableShapes()) {
        StructurePrimitive const s = tilted(shape, 0.5, 0.6, -0.8);
        StructureCorners const c = structureCorners(s);
        V centroid{0, 0, 0};
        for (std::size_t i = 0; i < c.count; ++i) {
            centroid = centroid + c.points[i];
        }
        centroid = centroid / static_cast<double>(c.count);
        for (std::size_t i = 0; i < c.count; ++i) {
            // The corner lies on the surface; per the test tolerance rule the probes sit 1 mm
            // either side of it along the centroid-to-corner line, never on it.
            V const p = c.points[i];
            V const d = p - centroid;
            V const unit = d / std::sqrt(dot(d, d));
            EXPECT_TRUE(structureContainsPoint(s, structureWorldPoint(s, p - unit))) << i;
            V const beyond = p + unit;
            EXPECT_FALSE(structureContainsPoint(s, structureWorldPoint(s, beyond))) << i;
        }
    }
}

TEST(StructureCorners, IndependentOfOrientation) {
    for (StructurePrimitive const& shape : tiltableShapes()) {
        StructureCorners const a = structureCorners(shape);
        StructureCorners const b = structureCorners(tilted(shape, 1.0, -0.4, 2.5));
        ASSERT_EQ(a.count, b.count);
        for (std::size_t i = 0; i < a.count; ++i) {
            expectVecNear(a.points[i], b.points[i], k_mm_tol);
        }
    }
}

// --- structureContainsPoint (tilted) ---------------------------------------------------------

TEST(StructureContainsTilted, RigidlyTurnedUntiltedTwin) {
    unsigned seed = 100u;
    for (StructurePrimitive const& shape : tiltableShapes()) {
        for (Angles const& a : sampleAngles(seed++, 30)) {
            StructurePrimitive const s = tilted(shape, a.yaw, a.pitch, a.roll);
            StructurePrimitive const twin = untiltedTwin(s);
            for (V const& l :
                 sampleLocal(seed++, 60, shape.half_x_mm, shape.half_y_mm, shape.half_z_mm)) {
                EXPECT_EQ(structureContainsPoint(s, structureWorldPoint(s, l)),
                          structureContainsPoint(twin, structureWorldPoint(twin, l)));
            }
        }
    }
}

TEST(StructureContainsTilted, BoxTopFace) {
    StructurePrimitive const s = tilted(box(2000, 1500, 1000), 0.4, 0.7, -0.5);
    EXPECT_TRUE(structureContainsPoint(s, structureWorldPoint(s, V{0, 0, 999})));
    EXPECT_FALSE(structureContainsPoint(s, structureWorldPoint(s, V{0, 0, 1001})));
}

TEST(StructureContainsTilted, WedgeSlopeFace) {
    double const hx = 2000, hz = 1000;
    StructurePrimitive const s = tilted(wedge(hx, 1500, hz), -0.6, 0.5, 0.9);
    for (double x : {-hx / 2, -hx / 4, 0.0, hx / 4, hx / 2}) {
        double const z = x * hz / hx;
        EXPECT_TRUE(structureContainsPoint(s, structureWorldPoint(s, V{x, 0, z - 1}))) << x;
        EXPECT_FALSE(structureContainsPoint(s, structureWorldPoint(s, V{x, 0, z + 1}))) << x;
    }
}

TEST(StructureContainsTilted, TwinOnlyRegionIsOutside) {
    // Local +x top corner of a box pitched by pi/4, but in world: the untilted twin covers it.
    StructurePrimitive const s = tilted(box(2000, 1500, 1000), 0.0, k_pi / 4, 0.0);
    StructurePrimitive const twin = untiltedTwin(s);
    V const p = structureWorldPoint(twin, V{1900, 0, 900});
    ASSERT_TRUE(structureContainsPoint(twin, p));
    EXPECT_FALSE(structureContainsPoint(s, p));
}

// --- structureFootprint (tilted) -------------------------------------------------------------

double cross2(FootprintPoint const& o, FootprintPoint const& a, double px, double py) {
    return (a.x_mm - o.x_mm) * (py - o.y_mm) - (a.y_mm - o.y_mm) * (px - o.x_mm);
}

// Inside or on a CCW quad, allowing `tol` mm.
bool inQuad(StructureFootprint const& f, double px, double py, double tol) {
    for (int i = 0; i < 4; ++i) {
        FootprintPoint const& o = f.corners[i];
        FootprintPoint const& a = f.corners[(i + 1) % 4];
        double const len = std::hypot(a.x_mm - o.x_mm, a.y_mm - o.y_mm);
        if (len > 0.0 && cross2(o, a, px, py) / len < -tol) {
            return false;
        }
    }
    return true;
}

double signedArea(StructureFootprint const& f) {
    double area = 0.0;
    for (int i = 0; i < 4; ++i) {
        FootprintPoint const& a = f.corners[i];
        FootprintPoint const& b = f.corners[(i + 1) % 4];
        area += a.x_mm * b.y_mm - b.x_mm * a.y_mm;
    }
    return area / 2;
}

double maxCornerWorldZ(StructurePrimitive const& s) {
    StructureCorners const c = structureCorners(s);
    double z = -std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < c.count; ++i) {
        z = std::max(z, structureWorldPoint(s, c.points[i]).z);
    }
    return z;
}

double minCornerWorldZ(StructurePrimitive const& s) {
    StructureCorners const c = structureCorners(s);
    double z = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < c.count; ++i) {
        z = std::min(z, structureWorldPoint(s, c.points[i]).z);
    }
    return z;
}

TEST(StructureFootprintTilted, CoversSolidCornersAndTop) {
    unsigned seed = 300u;
    for (StructurePrimitive const& shape : tiltableShapes()) {
        for (Angles const& a : sampleAngles(seed++, 10)) {
            StructurePrimitive const s = tilted(shape, a.yaw, a.pitch, a.roll);
            StructureFootprint const f = structureFootprint(s);
            EXPECT_GT(signedArea(f), 0.0);
            EXPECT_NEAR(f.top_z_mm, maxCornerWorldZ(s), k_mm_tol);
            StructureCorners const c = structureCorners(s);
            for (std::size_t i = 0; i < c.count; ++i) {
                V const w = structureWorldPoint(s, c.points[i]);
                EXPECT_TRUE(inQuad(f, w.x, w.y, k_mm_tol)) << i;
            }
            for (V const& l :
                 sampleLocal(seed++, 60, shape.half_x_mm, shape.half_y_mm, shape.half_z_mm)) {
                V const w = structureWorldPoint(s, l);
                if (structureContainsPoint(s, w)) {
                    EXPECT_TRUE(inQuad(f, w.x, w.y, k_mm_tol));
                    EXPECT_LE(w.z, f.top_z_mm + k_mm_tol);
                }
            }
        }
    }
}

TEST(StructureFootprintTilted, BoxPitchedUprightSwapsXAndZExtents) {
    StructurePrimitive const s = tilted(box(2000, 1500, 600), 0.0, k_pi / 2, 0.0);
    StructureFootprint const f = structureFootprint(s);
    double lo = std::numeric_limits<double>::infinity();
    double hi = -lo;
    for (FootprintPoint const& p : f.corners) {
        lo = std::min(lo, p.x_mm);
        hi = std::max(hi, p.x_mm);
    }
    EXPECT_NEAR(hi - lo, 2 * s.half_z_mm, k_mm_tol);
    EXPECT_NEAR(f.top_z_mm, s.center_z_mm + s.half_x_mm, k_mm_tol);
}

// --- structureBounds (tilted) ----------------------------------------------------------------

TEST(StructureBoundsTilted, ContainsSolidAndUsesCornerZ) {
    unsigned seed = 500u;
    for (StructurePrimitive const& shape : tiltableShapes()) {
        for (Angles const& a : sampleAngles(seed++, 10)) {
            StructurePrimitive const s = tilted(shape, a.yaw, a.pitch, a.roll);
            StructureBounds const b = structureBounds(s);
            EXPECT_LE(b.min_mm.x, b.max_mm.x);
            EXPECT_LE(b.min_mm.y, b.max_mm.y);
            EXPECT_LE(b.min_mm.z, b.max_mm.z);
            EXPECT_NEAR(b.min_mm.z, minCornerWorldZ(s) - k_structure_bounds_slack_mm, k_mm_tol);
            EXPECT_NEAR(b.max_mm.z, maxCornerWorldZ(s) + k_structure_bounds_slack_mm, k_mm_tol);
            for (V const& l :
                 sampleLocal(seed++, 60, shape.half_x_mm, shape.half_y_mm, shape.half_z_mm)) {
                V const w = structureWorldPoint(s, l);
                if (structureContainsPoint(s, w)) {
                    EXPECT_GE(w.x, b.min_mm.x);
                    EXPECT_LE(w.x, b.max_mm.x);
                    EXPECT_GE(w.y, b.min_mm.y);
                    EXPECT_LE(w.y, b.max_mm.y);
                    EXPECT_GE(w.z, b.min_mm.z);
                    EXPECT_LE(w.z, b.max_mm.z);
                }
            }
        }
    }
}

// --- Mirroring -------------------------------------------------------------------------------

TEST(StructureReflectTilted, ReflectXAndYKeepContainmentRelation) {
    unsigned seed = 700u;
    for (StructurePrimitive const& shape : tiltableShapes()) {
        for (Angles const& a : sampleAngles(seed++, 10)) {
            StructurePrimitive const s = tilted(shape, a.yaw, a.pitch, a.roll);
            StructurePrimitive const rx = reflectStructureX(s);
            StructurePrimitive const ry = reflectStructureY(s);
            for (V const& l :
                 sampleLocal(seed++, 60, shape.half_x_mm, shape.half_y_mm, shape.half_z_mm)) {
                V const p = structureWorldPoint(s, l);
                bool const in = structureContainsPoint(s, p);
                EXPECT_EQ(structureContainsPoint(rx, V{-p.x, p.y, p.z}), in);
                EXPECT_EQ(structureContainsPoint(ry, V{p.x, -p.y, p.z}), in);
            }
        }
    }
}

TEST(StructureReflectTilted, ReflectNegatesRollKeepsPitchFlipKeepsBoth) {
    StructurePrimitive const s = tilted(wedge(1, 1, 1), 0.2, 0.4, -0.9);
    EXPECT_EQ(reflectStructureX(s).roll_rad, -s.roll_rad);
    EXPECT_EQ(reflectStructureX(s).pitch_rad, s.pitch_rad);
    EXPECT_EQ(reflectStructureY(s).roll_rad, -s.roll_rad);
    EXPECT_EQ(reflectStructureY(s).pitch_rad, s.pitch_rad);
    EXPECT_EQ(flipLocalY(s).roll_rad, s.roll_rad);
    EXPECT_EQ(flipLocalY(s).pitch_rad, s.pitch_rad);
}

TEST(StructureReflectTilted, TransformMapOrientationKeepsContainment) {
    GameMap map = flatGroundMap();
    StructurePrimitive w = tilted(wedge(2000, 1500, 1000), 0.3, 0.5, -0.7);
    StructurePrimitive t = tilted(taperedBox(400.0), -1.2, -0.4, 1.9);
    t.center_x_mm = -2500.0;
    t.center_y_mm = 1800.0;
    map.structures = {w, t};
    for (int turns = 0; turns < 4; ++turns) {
        GameMap const out = transformMapOrientation(map, true, turns);
        ASSERT_EQ(out.structures.size(), map.structures.size());
        unsigned seed = 900u + static_cast<unsigned>(turns);
        for (std::size_t i = 0; i < map.structures.size(); ++i) {
            StructurePrimitive const& s = map.structures[i];
            for (V const& l : sampleLocal(seed++, 80, s.half_x_mm, s.half_y_mm, s.half_z_mm)) {
                V const p = structureWorldPoint(s, l);
                RegionPoint const q = rotatePointQuarterTurns(RegionPoint{-p.x, p.y}, turns);
                EXPECT_EQ(structureContainsPoint(out.structures[i], V{q.x_mm, q.y_mm, p.z}),
                          structureContainsPoint(s, p))
                    << "turns " << turns << " structure " << i;
            }
        }
    }
}

// --- saveMap / loadMap -----------------------------------------------------------------------

std::string tempPath(char const* name) {
    char const* dir = std::getenv("TEST_TMPDIR");
    return std::string(dir != nullptr ? dir : ".") + "/" + name;
}

TEST(StructureTiltRoundTrip, PitchAndRollSurviveBitForBit) {
    GameMap map = flatGroundMap();
    StructurePrimitive tilted_arc = arc();
    tilted_arc.pitch_rad = 0.123456789;
    tilted_arc.roll_rad = -2.987654321;
    map.structures = {
        box(1000, 1000, 1000), tilted(box(1000, 800, 600), 0.1, k_pi / 7, -std::numbers::e / 3),
        tilted(wedge(2000, 900, 500), -0.5, -1.3, 3.0), tilted_arc, wedge(500, 500, 500)};
    std::string const path = tempPath("tilt_roundtrip.map.ubd");
    saveMap(map, path);
    GameMap const back = loadMap(path);
    ASSERT_EQ(back.structures.size(), map.structures.size());
    for (std::size_t i = 0; i < map.structures.size(); ++i) {
        EXPECT_EQ(back.structures[i].pitch_rad, map.structures[i].pitch_rad) << i;
        EXPECT_EQ(back.structures[i].roll_rad, map.structures[i].roll_rad) << i;
        EXPECT_EQ(back.structures[i].kind, map.structures[i].kind) << i;
    }
}

// --- Smoke: save, load, then a clearanceAlong cast ------------------------------------------

// The march sample distance of the first sample structureContainsPoint reports inside, as
// clearanceAlong samples (probe 0, so p_0 = start).
ClearanceHit firstInside(StructurePrimitive const& s, V const& start, V const& dir, double range,
                         double step) {
    for (int k = 0; k * step <= range; ++k) {
        if (structureContainsPoint(s, start + dir * (k * step))) {
            return {true, k * step};
        }
    }
    return {};
}

TEST(StructureTiltSmoke, SavedTiltedBoxBlocksCastsWhereItsSolidIs) {
    GameMap map = flatGroundMap();
    StructurePrimitive s = tilted(box(2000, 1500, 1000), 0.0, k_pi / 4, 0.0);
    s.center_x_mm = 0.0;
    s.center_y_mm = 0.0;
    s.center_z_mm = 4000.0;  // hovering: lowest point well above the z = 0 floor
    ASSERT_GT(minCornerWorldZ(s), 0.0);
    map.structures = {s};
    std::string const path = tempPath("tilt_smoke.map.ubd");
    saveMap(map, path);
    GameMap const loaded = loadMap(path);
    ASSERT_EQ(loaded.structures.size(), 1u);
    StructurePrimitive const& ls = loaded.structures[0];
    StructurePrimitive const twin = untiltedTwin(ls);

    // Local y stays world +y (yaw 0, roll 0), so a cast along +y meets the solid iff its (x, z)
    // lies in the solid's cross-section.
    V const dir{0.0, 1.0, 0.0};
    double const step = 20.0;
    double const range = 2 * (ls.half_y_mm + 1000.0);
    auto start_for = [&](V const& p) { return V{p.x, -(ls.half_y_mm + 1000.0), p.z}; };

    // Tilted covers, twin does not: the local -x end, lowered by the tilt below the twin.
    V const tilt_only = structureWorldPoint(ls, V{-1800.0, 0.0, 0.0});
    ASSERT_TRUE(structureContainsPoint(ls, tilt_only));
    ASSERT_FALSE(structureContainsPoint(twin, tilt_only));
    ClearanceHit const hit = clearanceAlong(loaded, start_for(tilt_only), dir, range, step, 0.0);
    ASSERT_TRUE(hit.hit);
    ClearanceHit const expect = firstInside(ls, start_for(tilt_only), dir, range, step);
    ASSERT_TRUE(expect.hit);
    EXPECT_DOUBLE_EQ(hit.distance_mm, expect.distance_mm);

    // Twin covers, tilted does not.
    V const twin_only = structureWorldPoint(twin, V{1900.0, 0.0, 900.0});
    ASSERT_TRUE(structureContainsPoint(twin, twin_only));
    ASSERT_FALSE(structureContainsPoint(ls, twin_only));
    EXPECT_FALSE(clearanceAlong(loaded, start_for(twin_only), dir, range, step, 0.0).hit);
}

}  // namespace
}  // namespace unbound
