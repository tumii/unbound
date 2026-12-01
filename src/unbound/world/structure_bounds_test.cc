/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/structure_bounds.hpp"

#include <gtest/gtest.h>

#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/world/structure_contains.hpp"
#include "unbound/structure/structure_primitive.hpp"

// structureBounds' contract: every point structureContainsPoint accepts lies inside the box
// (faces inclusive), and the box is never inverted.
namespace unbound {
namespace {

constexpr double k_pi = std::numbers::pi;

bool insideBounds(StructureBounds const& b, Vec3<double> const& p) {
    return p.x >= b.min_mm.x && p.x <= b.max_mm.x && p.y >= b.min_mm.y && p.y <= b.max_mm.y &&
           p.z >= b.min_mm.z && p.z <= b.max_mm.z;
}

StructurePrimitive boxShape(double yaw) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = 300.0;
    s.center_y_mm = -200.0;
    s.center_z_mm = 500.0;
    s.yaw_rad = yaw;
    s.half_x_mm = 1500.0;
    s.half_y_mm = 700.0;
    s.half_z_mm = 900.0;
    return s;
}

StructurePrimitive taperedBox(double inset, double yaw) {
    StructurePrimitive s = boxShape(yaw);
    s.top_inset_neg_x_mm = inset;
    s.top_inset_pos_x_mm = inset / 2.0;
    s.top_inset_neg_y_mm = inset;
    s.top_inset_pos_y_mm = -inset / 3.0;
    return s;
}

StructurePrimitive wedgeShape(double yaw) {
    StructurePrimitive s = boxShape(yaw);
    s.kind = StructureKind::k_wedge;
    return s;
}

StructurePrimitive arcShape(bool concave, double sweep_start, double sweep, ArcEdge edge,
                            double yaw, double slope) {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.center_x_mm = -100.0;
    s.center_y_mm = 200.0;
    s.center_z_mm = 1200.0;
    s.yaw_rad = yaw;
    s.radius_mm = 1200.0;
    s.thickness_mm = 400.0;
    s.sweep_start_rad = sweep_start;
    s.sweep_rad = sweep;
    s.length_mm = 2400.0;
    s.arc_concave = concave;
    s.arc_edge = edge;
    s.slope = slope;
    return s;
}

StructurePrimitive frustumShape() {
    StructurePrimitive s;
    s.kind = StructureKind::k_frustum;
    s.center_x_mm = 100.0;
    s.center_y_mm = -200.0;
    s.center_z_mm = 1000.0;
    s.half_z_mm = 1000.0;
    s.radius_mm = 1800.0;
    s.top_radius_mm = 600.0;
    s.yaw_rad = 0.4;
    return s;
}

StructurePrimitive sphereShape() {
    StructurePrimitive s;
    s.kind = StructureKind::k_sphere;
    s.center_x_mm = 100.0;
    s.center_y_mm = -200.0;
    s.center_z_mm = 1000.0;
    s.radius_mm = 1500.0;
    return s;
}

StructurePrimitive bendShape(double bend_radius, double yaw, ArcEdge edge) {
    StructurePrimitive s;
    s.kind = StructureKind::k_bend;
    s.center_x_mm = 200.0;
    s.center_y_mm = -100.0;
    s.center_z_mm = 1000.0;
    s.yaw_rad = yaw;
    s.radius_mm = 800.0;
    s.thickness_mm = 300.0;
    s.sweep_start_rad = 0.0;
    s.sweep_rad = k_pi / 2.0;
    s.arc_concave = true;
    s.arc_edge = edge;
    s.bend_radius_mm = bend_radius;
    s.bend_rad = bend_radius > 0.0 ? k_pi / 2.0 : 2.0 * k_pi;
    return s;
}

StructurePrimitive zeroExtentBox() {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = 10.0;
    s.center_y_mm = 20.0;
    s.center_z_mm = 30.0;
    return s;
}

std::vector<std::pair<std::string, StructurePrimitive>> shapes() {
    return {
        {"box yaw 0", boxShape(0.0)},
        {"box yawed", boxShape(0.6)},
        {"tapered box inward", taperedBox(400.0, 0.3)},
        {"tapered box outward", taperedBox(-400.0, 1.1)},
        {"wedge yaw 0", wedgeShape(0.0)},
        {"wedge yawed", wedgeShape(-0.8)},
        {"concave arc quarter", arcShape(true, 0.0, k_pi / 2.0, ArcEdge::k_straight, 0.0, 0.0)},
        {"concave arc over pi rounded",
         arcShape(true, 0.3, 1.4 * k_pi, ArcEdge::k_rounded, 0.7, 0.0)},
        {"convex arc under pi rounded",
         arcShape(false, k_pi / 2.0, 0.8 * k_pi, ArcEdge::k_rounded, -0.5, 0.0)},
        {"convex arc over pi", arcShape(false, 0.0, 1.5 * k_pi, ArcEdge::k_straight, 0.0, 0.0)},
        {"sloped arc", arcShape(true, 0.0, k_pi / 2.0, ArcEdge::k_rounded, 0.4, 0.3)},
        {"closed ring", arcShape(true, 0.0, 2.0 * k_pi, ArcEdge::k_straight, 0.2, 0.0)},
        {"frustum", frustumShape()},
        {"sphere", sphereShape()},
        {"bend corner rounded", bendShape(1500.0, 0.5, ArcEdge::k_rounded)},
        {"bend corner plain", bendShape(1500.0, 0.0, ArcEdge::k_straight)},
        {"bend bowl", bendShape(0.0, 0.0, ArcEdge::k_rounded)},
        {"zero-extent box", zeroExtentBox()},
    };
}

}  // namespace

TEST(StructureBoundsTest, EveryContainedPointLiesInsideTheBounds) {
    // An odd grid spacing over a box well larger than every shape above.
    constexpr double k_half = 5000.0;
    constexpr double k_step = 97.0;
    for (auto const& [name, s] : shapes()) {
        SCOPED_TRACE(name);
        StructureBounds const b = structureBounds(s);
        int contained = 0;
        int outside = 0;
        for (double x = -k_half; x <= k_half; x += k_step) {
            for (double y = -k_half; y <= k_half; y += k_step) {
                for (double z = -k_half + 1000.0; z <= k_half + 1000.0; z += k_step) {
                    Vec3<double> const p{x, y, z};
                    if (structureContainsPoint(s, p)) {
                        ++contained;
                        if (!insideBounds(b, p)) {
                            ++outside;
                        }
                    }
                }
            }
        }
        EXPECT_EQ(outside, 0) << "of " << contained << " contained samples";
    }
}

TEST(StructureBoundsTest, SurfacePointsLieInsideTheBounds) {
    // Exact surface points a grid can miss: faces are inclusive on both sides.
    StructurePrimitive const box = boxShape(0.0);
    Vec3<double> const top_corner{box.center_x_mm + box.half_x_mm, box.center_y_mm + box.half_y_mm,
                                  box.center_z_mm + box.half_z_mm};
    ASSERT_TRUE(structureContainsPoint(box, top_corner));
    EXPECT_TRUE(insideBounds(structureBounds(box), top_corner));

    StructurePrimitive const ball = sphereShape();
    Vec3<double> const pole{ball.center_x_mm, ball.center_y_mm, ball.center_z_mm - ball.radius_mm};
    ASSERT_TRUE(structureContainsPoint(ball, pole));
    EXPECT_TRUE(insideBounds(structureBounds(ball), pole));
}

TEST(StructureBoundsTest, RoundedLipOfAHorizontalSweepEndLiesBelowTheTop) {
    // A concave quarter pipe whose sweep ends pointing along local +x at axis height: its rounded
    // lip rises above the axis by half the wall thickness.
    StructurePrimitive const s = arcShape(true, 0.0, k_pi / 2.0, ArcEdge::k_rounded, 0.0, 0.0);
    double const lip_x = s.center_x_mm + s.radius_mm + s.thickness_mm / 2.0;
    Vec3<double> const lip_top{lip_x, s.center_y_mm, s.center_z_mm + s.thickness_mm / 2.0 - 1.0};
    ASSERT_TRUE(structureContainsPoint(s, lip_top));
    StructureBounds const b = structureBounds(s);
    EXPECT_GT(b.max_mm.z, lip_top.z);
    EXPECT_TRUE(insideBounds(b, lip_top));
}

TEST(StructureBoundsTest, BoundsAreNeverInverted) {
    for (auto const& [name, s] : shapes()) {
        SCOPED_TRACE(name);
        StructureBounds const b = structureBounds(s);
        EXPECT_LE(b.min_mm.x, b.max_mm.x);
        EXPECT_LE(b.min_mm.y, b.max_mm.y);
        EXPECT_LE(b.min_mm.z, b.max_mm.z);
    }
}

TEST(StructureBoundsTest, ZeroExtentBoxContainsItsCentre) {
    StructurePrimitive const s = zeroExtentBox();
    Vec3<double> const c{s.center_x_mm, s.center_y_mm, s.center_z_mm};
    ASSERT_TRUE(structureContainsPoint(s, c));
    EXPECT_TRUE(insideBounds(structureBounds(s), c));
}

TEST(StructureBoundsTest, IsPure) {
    StructurePrimitive const s = arcShape(false, 0.2, k_pi, ArcEdge::k_rounded, 0.9, 0.1);
    StructureBounds const a = structureBounds(s);
    StructureBounds const b = structureBounds(s);
    EXPECT_EQ(a.min_mm.x, b.min_mm.x);
    EXPECT_EQ(a.min_mm.y, b.min_mm.y);
    EXPECT_EQ(a.min_mm.z, b.min_mm.z);
    EXPECT_EQ(a.max_mm.x, b.max_mm.x);
    EXPECT_EQ(a.max_mm.y, b.max_mm.y);
    EXPECT_EQ(a.max_mm.z, b.max_mm.z);
}

}  // namespace unbound
