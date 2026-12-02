/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The capsule kind through every world-side shape query: its axes, bounding sphere, footprint,
// z bounds, containment and mirroring, as their headers document them.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/world/structure_bounds.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/structure_footprint.hpp"
#include "src/unbound/world/structure_frame.hpp"
#include "src/unbound/world/structure_reflect.hpp"
#include "src/unbound/world/structure_sphere.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

constexpr double k_pi = std::numbers::pi;

StructurePrimitive capsule(double yaw, double pitch, double half_z) {
    StructurePrimitive s;
    s.kind = StructureKind::k_capsule;
    s.center_x_mm = 1200.0;
    s.center_y_mm = -700.0;
    s.center_z_mm = 2500.0;
    s.radius_mm = 600.0;
    s.half_z_mm = half_z;
    s.yaw_rad = yaw;
    s.pitch_rad = pitch;
    return s;
}

Vec3<double> add(Vec3<double> a, Vec3<double> b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3<double> scale(Vec3<double> a, double k) { return {a.x * k, a.y * k, a.z * k}; }
double dot(Vec3<double> a, Vec3<double> b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3<double> cross(Vec3<double> a, Vec3<double> b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
Vec3<double> centre(StructurePrimitive const& s) {
    return {s.center_x_mm, s.center_y_mm, s.center_z_mm};
}

std::string label(StructurePrimitive const& s) {
    return "yaw " + std::to_string(s.yaw_rad) + " pitch " + std::to_string(s.pitch_rad) +
           " half_z " + std::to_string(s.half_z_mm);
}

// Points on the capsule surface: spheres of radius_mm around both end centres (including the
// six axis-aligned world directions, so every extreme is hit) and rings along the side.
std::vector<Vec3<double>> surfaceSamples(StructurePrimitive const& s) {
    std::vector<Vec3<double>> out;
    StructureAxes const ax = structureAxes(s);
    Vec3<double> const c = centre(s);
    double const r = s.radius_mm;
    std::vector<Vec3<double>> dirs = {{1, 0, 0},  {-1, 0, 0}, {0, 1, 0},
                                      {0, -1, 0}, {0, 0, 1},  {0, 0, -1}};
    // The yaw frame's horizontal directions: the footprint's sides are reached along them.
    double const cy = std::cos(s.yaw_rad);
    double const sy = std::sin(s.yaw_rad);
    dirs.push_back({cy, sy, 0});
    dirs.push_back({-cy, -sy, 0});
    dirs.push_back({-sy, cy, 0});
    dirs.push_back({sy, -cy, 0});
    for (int i = 1; i < 12; ++i) {
        double const theta = k_pi * i / 12.0;
        for (int j = 0; j < 24; ++j) {
            double const phi = 2.0 * k_pi * j / 24.0;
            dirs.push_back({std::sin(theta) * std::cos(phi), std::sin(theta) * std::sin(phi),
                            std::cos(theta)});
        }
    }
    for (double sign : {-1.0, 1.0}) {
        Vec3<double> const end = add(c, scale(ax.z, sign * s.half_z_mm));
        for (auto const& d : dirs) out.push_back(add(end, scale(d, r)));
    }
    for (int k = 0; k <= 8; ++k) {
        double const t = -s.half_z_mm + 2.0 * s.half_z_mm * k / 8.0;
        for (int j = 0; j < 24; ++j) {
            double const phi = 2.0 * k_pi * j / 24.0;
            Vec3<double> const radial =
                add(scale(ax.x, r * std::cos(phi)), scale(ax.y, r * std::sin(phi)));
            out.push_back(add(add(c, scale(ax.z, t)), radial));
        }
    }
    return out;
}

std::vector<StructurePrimitive> variants() {
    std::vector<StructurePrimitive> out;
    for (double pitch : {0.0, 0.4, -0.4, k_pi / 2.0, -k_pi / 2.0}) {
        for (double yaw : {0.0, 1.0, -2.5}) {
            for (double half_z : {0.0, 900.0}) out.push_back(capsule(yaw, pitch, half_z));
        }
    }
    return out;
}

// Signed distance of p to the left of the directed edge a -> b (positive inside a CCW quad).
double leftOf(FootprintPoint a, FootprintPoint b, Vec3<double> p) {
    double const ex = b.x_mm - a.x_mm;
    double const ey = b.y_mm - a.y_mm;
    double const len = std::hypot(ex, ey);
    return (ex * (p.y - a.y_mm) - ey * (p.x - a.x_mm)) / len;
}

TEST(CapsuleTest, AxisZIsTheDocumentedDirection) {
    for (double yaw : {0.0, 0.7, -2.0, 3.0}) {
        for (double pitch : {-k_pi / 2.0, -0.9, 0.0, 0.3, 1.2, k_pi / 2.0}) {
            StructureAxes const ax = structureAxes(capsule(yaw, pitch, 500.0));
            double const cy = std::cos(yaw);
            double const sy = std::sin(yaw);
            double const sp = std::sin(pitch);
            double const cp = std::cos(pitch);
            EXPECT_NEAR(ax.z.x, cy * sp, 1e-12);
            EXPECT_NEAR(ax.z.y, sy * sp, 1e-12);
            EXPECT_NEAR(ax.z.z, cp, 1e-12);
        }
    }
}

TEST(CapsuleTest, AxesIgnoreRoll) {
    StructurePrimitive a = capsule(0.8, 0.5, 500.0);
    StructurePrimitive b = a;
    b.roll_rad = 0.9;
    StructureAxes const pa = structureAxes(a);
    StructureAxes const pb = structureAxes(b);
    for (auto [u, v] : {std::pair{pa.x, pb.x}, std::pair{pa.y, pb.y}, std::pair{pa.z, pb.z}}) {
        EXPECT_EQ(u.x, v.x);
        EXPECT_EQ(u.y, v.y);
        EXPECT_EQ(u.z, v.z);
    }
}

TEST(CapsuleTest, AxesAreOrthonormalAndRightHanded) {
    for (auto const& s : variants()) {
        StructureAxes const ax = structureAxes(s);
        EXPECT_NEAR(dot(ax.x, ax.x), 1.0, 1e-12) << label(s);
        EXPECT_NEAR(dot(ax.y, ax.y), 1.0, 1e-12) << label(s);
        EXPECT_NEAR(dot(ax.z, ax.z), 1.0, 1e-12) << label(s);
        EXPECT_NEAR(dot(ax.x, ax.y), 0.0, 1e-12) << label(s);
        EXPECT_NEAR(dot(ax.x, ax.z), 0.0, 1e-12) << label(s);
        Vec3<double> const c = cross(ax.x, ax.y);
        EXPECT_NEAR(c.x, ax.z.x, 1e-12) << label(s);
        EXPECT_NEAR(c.y, ax.z.y, 1e-12) << label(s);
        EXPECT_NEAR(c.z, ax.z.z, 1e-12) << label(s);
    }
}

TEST(CapsuleTest, NeverTiltedAndHasNoCorners) {
    StructurePrimitive s = capsule(1.0, 0.6, 500.0);
    s.roll_rad = 0.3;
    EXPECT_FALSE(structureTilted(s));
    EXPECT_EQ(structureCorners(s).count, 0U);
}

TEST(CapsuleTest, BoundingSphereHoldsEverySurfacePoint) {
    for (auto const& s : variants()) {
        BoundingSphere const b = boundingSphere(s);
        Vec3<double> const c = centre(s);
        EXPECT_QUANTITY_NEAR(c.x * mm, b.center.x, 1e-9 * mm) << label(s);
        EXPECT_QUANTITY_NEAR(c.y * mm, b.center.y, 1e-9 * mm) << label(s);
        EXPECT_QUANTITY_NEAR(c.z * mm, b.center.z, 1e-9 * mm) << label(s);
        for (auto const& p : surfaceSamples(s)) {
            double const d = std::hypot(p.x - c.x, p.y - c.y, p.z - c.z);
            EXPECT_TRUE(d * mm <= b.radius + 1e-6 * mm) << label(s);
        }
    }
}

TEST(CapsuleTest, FootprintHoldsEverySurfacePointAndEachSideIsReached) {
    for (auto const& s : variants()) {
        StructureFootprint const f = structureFootprint(s);
        std::vector<Vec3<double>> const samples = surfaceSamples(s);
        for (std::size_t e = 0; e < 4; ++e) {
            FootprintPoint const a = f.corners[e];
            FootprintPoint const b = f.corners[(e + 1) % 4];
            double closest = 1e300;
            for (auto const& p : samples) {
                double const d = leftOf(a, b, p);
                EXPECT_GE(d, -1e-6) << label(s) << " side " << e;
                closest = std::min(closest, d);
            }
            EXPECT_LE(closest, 1e-3) << label(s) << " side " << e;
        }
    }
}

TEST(CapsuleTest, FootprintTopIsTheHighestSurfacePoint) {
    for (auto const& s : variants()) {
        double highest = -1e300;
        for (auto const& p : surfaceSamples(s)) highest = std::max(highest, p.z);
        EXPECT_NEAR(structureFootprint(s).top_z_mm, highest, 1e-6) << label(s);
    }
}

TEST(CapsuleTest, BoundsHoldEverySurfacePoint) {
    for (auto const& s : variants()) {
        StructureBounds const b = structureBounds(s);
        for (auto const& p : surfaceSamples(s)) {
            EXPECT_GE(p.x, b.min_mm.x - 1e-6) << label(s);
            EXPECT_GE(p.y, b.min_mm.y - 1e-6) << label(s);
            EXPECT_GE(p.z, b.min_mm.z - 1e-6) << label(s);
            EXPECT_LE(p.x, b.max_mm.x + 1e-6) << label(s);
            EXPECT_LE(p.y, b.max_mm.y + 1e-6) << label(s);
            EXPECT_LE(p.z, b.max_mm.z + 1e-6) << label(s);
        }
    }
}

TEST(CapsuleTest, ContainsCentreAndBothEndCentres) {
    for (auto const& s : variants()) {
        Vec3<double> const a = structureAxes(s).z;
        Vec3<double> const c = centre(s);
        EXPECT_TRUE(structureContainsPoint(s, c)) << label(s);
        EXPECT_TRUE(structureContainsPoint(s, add(c, scale(a, s.half_z_mm)))) << label(s);
        EXPECT_TRUE(structureContainsPoint(s, add(c, scale(a, -s.half_z_mm)))) << label(s);
    }
}

TEST(CapsuleTest, SideSurfaceIsTheRadiusFromTheSegment) {
    for (auto const& s : variants()) {
        if (s.half_z_mm == 0.0) continue;
        StructureAxes const ax = structureAxes(s);
        Vec3<double> const on_axis = add(centre(s), scale(ax.z, 0.3 * s.half_z_mm));
        for (Vec3<double> const dir : {ax.x, ax.y, scale(ax.x, -1.0)}) {
            EXPECT_TRUE(structureContainsPoint(s, add(on_axis, scale(dir, s.radius_mm - 1e-3))))
                << label(s);
            EXPECT_FALSE(structureContainsPoint(s, add(on_axis, scale(dir, s.radius_mm + 1e-3))))
                << label(s);
        }
    }
}

TEST(CapsuleTest, EndCapsReachHalfLengthPlusRadiusAlongTheAxis) {
    for (auto const& s : variants()) {
        Vec3<double> const a = structureAxes(s).z;
        double const reach = s.half_z_mm + s.radius_mm;
        for (double sign : {-1.0, 1.0}) {
            EXPECT_TRUE(structureContainsPoint(s, add(centre(s), scale(a, sign * (reach - 1e-3)))))
                << label(s);
            EXPECT_FALSE(structureContainsPoint(s, add(centre(s), scale(a, sign * (reach + 1e-3)))))
                << label(s);
        }
    }
}

TEST(CapsuleTest, ZeroHalfLengthMatchesTheSphere) {
    StructurePrimitive const cap = capsule(0.7, 0.9, 0.0);
    StructurePrimitive sphere;
    sphere.kind = StructureKind::k_sphere;
    sphere.center_x_mm = cap.center_x_mm;
    sphere.center_y_mm = cap.center_y_mm;
    sphere.center_z_mm = cap.center_z_mm;
    sphere.radius_mm = cap.radius_mm;
    int inside = 0;
    for (double dx = -790.0; dx <= 790.0; dx += 79.0) {
        for (double dy = -790.0; dy <= 790.0; dy += 79.0) {
            for (double dz = -790.0; dz <= 790.0; dz += 79.0) {
                Vec3<double> const p{cap.center_x_mm + dx, cap.center_y_mm + dy,
                                     cap.center_z_mm + dz};
                bool const in = structureContainsPoint(cap, p);
                EXPECT_EQ(in, structureContainsPoint(sphere, p));
                inside += in ? 1 : 0;
            }
        }
    }
    EXPECT_GT(inside, 0);
}

TEST(CapsuleTest, PitchedCapsuleIsTheUprightOneTurned) {
    for (double pitch : {0.6, -1.1, k_pi / 2.0}) {
        StructurePrimitive const pitched = capsule(1.3, pitch, 900.0);
        StructurePrimitive const upright = capsule(1.3, 0.0, 900.0);
        int inside = 0;
        for (double lx = -730.0; lx <= 730.0; lx += 73.0) {
            for (double ly = -730.0; ly <= 730.0; ly += 146.0) {
                for (double lz = -1570.0; lz <= 1570.0; lz += 157.0) {
                    Vec3<double> const l{lx, ly, lz};
                    bool const in =
                        structureContainsPoint(pitched, structureWorldPoint(pitched, l));
                    EXPECT_EQ(in, structureContainsPoint(upright, structureWorldPoint(upright, l)))
                        << "pitch " << pitch << " l " << lx << "," << ly << "," << lz;
                    inside += in ? 1 : 0;
                }
            }
        }
        EXPECT_GT(inside, 0);
    }
}

TEST(CapsuleTest, ReflectXMirrorsContainment) {
    StructurePrimitive const s = capsule(0.9, 0.7, 900.0);
    StructurePrimitive const m = reflectStructureX(s);
    int inside = 0;
    for (double x = -1.0; x <= 3400.0; x += 113.0) {
        for (double y = -2700.0; y <= 1300.0; y += 113.0) {
            for (double z = 900.0; z <= 4100.0; z += 113.0) {
                bool const in = structureContainsPoint(s, {x, y, z});
                EXPECT_EQ(structureContainsPoint(m, {-x, y, z}), in);
                inside += in ? 1 : 0;
            }
        }
    }
    EXPECT_GT(inside, 0);
}

TEST(CapsuleTest, ReflectYMirrorsContainment) {
    StructurePrimitive const s = capsule(0.9, 0.7, 900.0);
    StructurePrimitive const m = reflectStructureY(s);
    int inside = 0;
    for (double x = -1.0; x <= 3400.0; x += 113.0) {
        for (double y = -2700.0; y <= 1300.0; y += 113.0) {
            for (double z = 900.0; z <= 4100.0; z += 113.0) {
                bool const in = structureContainsPoint(s, {x, y, z});
                EXPECT_EQ(structureContainsPoint(m, {x, -y, z}), in);
                inside += in ? 1 : 0;
            }
        }
    }
    EXPECT_GT(inside, 0);
}

TEST(CapsuleTest, FlipLocalYNegatesOnlyTheGridOffsetY) {
    StructurePrimitive s = capsule(0.9, 0.7, 900.0);
    s.surface = StructureSurface::k_unstructured;
    s.roll_rad = 0.2;
    s.grid_offset_x_mm = 11.0;
    s.grid_offset_y_mm = 37.0;
    s.grid_offset_z_mm = -5.0;
    StructurePrimitive const f = flipLocalY(s);
    EXPECT_EQ(f.grid_offset_y_mm, -37.0);
    EXPECT_EQ(f.kind, s.kind);
    EXPECT_EQ(f.surface, s.surface);
    for (auto [a, b] :
         std::vector<std::pair<double, double>>{{f.center_x_mm, s.center_x_mm},
                                                {f.center_y_mm, s.center_y_mm},
                                                {f.center_z_mm, s.center_z_mm},
                                                {f.yaw_rad, s.yaw_rad},
                                                {f.pitch_rad, s.pitch_rad},
                                                {f.roll_rad, s.roll_rad},
                                                {f.half_x_mm, s.half_x_mm},
                                                {f.half_y_mm, s.half_y_mm},
                                                {f.half_z_mm, s.half_z_mm},
                                                {f.radius_mm, s.radius_mm},
                                                {f.sweep_start_rad, s.sweep_start_rad},
                                                {f.sweep_rad, s.sweep_rad},
                                                {f.length_mm, s.length_mm},
                                                {f.thickness_mm, s.thickness_mm},
                                                {f.top_radius_mm, s.top_radius_mm},
                                                {f.top_inset_neg_x_mm, s.top_inset_neg_x_mm},
                                                {f.top_inset_pos_x_mm, s.top_inset_pos_x_mm},
                                                {f.top_inset_neg_y_mm, s.top_inset_neg_y_mm},
                                                {f.top_inset_pos_y_mm, s.top_inset_pos_y_mm},
                                                {f.grid_offset_x_mm, s.grid_offset_x_mm},
                                                {f.grid_offset_z_mm, s.grid_offset_z_mm},
                                                {f.slope, s.slope},
                                                {f.bend_radius_mm, s.bend_radius_mm},
                                                {f.bend_rad, s.bend_rad}}) {
        EXPECT_EQ(a, b);
    }
    EXPECT_EQ(f.arc_concave, s.arc_concave);
    EXPECT_EQ(f.arc_edge, s.arc_edge);
    EXPECT_EQ(f.start_joined, s.start_joined);
    EXPECT_EQ(f.end_joined, s.end_joined);
}

}  // namespace
}  // namespace unbound
