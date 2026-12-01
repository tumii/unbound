/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/structure_footprint.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <numbers>

#include "unbound/structure/structure_primitive.hpp"

// structureFootprint's contract: box/wedge corners are the yawed rectangle
// about the centre with top_z = centre_z + half_z; the arc's conservative footprint is R_out x
// length/2 with top_z following -cos(theta)'s single peak at theta = pi.
namespace unbound {
namespace {

constexpr double k_eps = 1e-6;

StructurePrimitive box(double half_x, double half_y, double half_z) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.half_x_mm = half_x;
    s.half_y_mm = half_y;
    s.half_z_mm = half_z;
    return s;
}

TEST(StructureFootprintTest, BoxYawZeroCornersAndTop) {
    StructurePrimitive s = box(1000.0, 500.0, 300.0);
    s.center_x_mm = 10.0;
    s.center_y_mm = 20.0;
    s.center_z_mm = 5.0;

    StructureFootprint const fp = structureFootprint(s);

    EXPECT_NEAR(fp.corners[0].x_mm, 1010.0, k_eps);
    EXPECT_NEAR(fp.corners[0].y_mm, 520.0, k_eps);
    EXPECT_NEAR(fp.corners[1].x_mm, -990.0, k_eps);
    EXPECT_NEAR(fp.corners[1].y_mm, 520.0, k_eps);
    EXPECT_NEAR(fp.corners[2].x_mm, -990.0, k_eps);
    EXPECT_NEAR(fp.corners[2].y_mm, -480.0, k_eps);
    EXPECT_NEAR(fp.corners[3].x_mm, 1010.0, k_eps);
    EXPECT_NEAR(fp.corners[3].y_mm, -480.0, k_eps);
    EXPECT_NEAR(fp.top_z_mm, 305.0, k_eps);
}

TEST(StructureFootprintTest, BoxYawHalfPiRotatesXYWithSign) {
    StructurePrimitive s = box(1000.0, 500.0, 300.0);
    s.yaw_rad = std::numbers::pi / 2.0;

    StructureFootprint const fp = structureFootprint(s);

    // local (+x, +y) = (1000, 500) rotated by +pi/2 -> world (-500, 1000).
    EXPECT_NEAR(fp.corners[0].x_mm, -500.0, k_eps);
    EXPECT_NEAR(fp.corners[0].y_mm, 1000.0, k_eps);
}

TEST(StructureFootprintTest, WedgeSameAsBox) {
    StructurePrimitive box_s = box(1000.0, 500.0, 300.0);
    StructurePrimitive wedge_s = box_s;
    wedge_s.kind = StructureKind::k_wedge;

    EXPECT_EQ(structureFootprint(box_s), structureFootprint(wedge_s));
}

TEST(StructureFootprintTest, ArcConcaveFullRing) {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.radius_mm = 800.0;
    s.thickness_mm = 300.0;
    s.length_mm = 2000.0;
    s.arc_concave = true;
    s.sweep_rad = 2.0 * std::numbers::pi;
    s.center_z_mm = 50.0;

    StructureFootprint const fp = structureFootprint(s);

    EXPECT_NEAR(fp.corners[0].x_mm, 1100.0, k_eps);
    EXPECT_NEAR(fp.corners[0].y_mm, 1000.0, k_eps);
    EXPECT_NEAR(fp.top_z_mm, 50.0 + 1100.0, k_eps);
}

TEST(StructureFootprintTest, ArcConvexHalfExtentIsRadiusOnly) {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.radius_mm = 800.0;
    s.thickness_mm = 300.0;
    s.length_mm = 2000.0;
    s.arc_concave = false;
    s.sweep_rad = 2.0 * std::numbers::pi;

    StructureFootprint const fp = structureFootprint(s);

    EXPECT_NEAR(fp.corners[0].x_mm, 800.0, k_eps);
    EXPECT_NEAR(fp.top_z_mm, 800.0, k_eps);
}

TEST(StructureFootprintTest, QuarterPipeTopIsAxisHeight) {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.radius_mm = 800.0;
    s.thickness_mm = 300.0;
    s.length_mm = 2000.0;
    s.arc_concave = true;
    s.sweep_start_rad = 0.0;
    s.sweep_rad = std::numbers::pi / 2.0;
    s.center_z_mm = 50.0;

    StructureFootprint const fp = structureFootprint(s);

    EXPECT_NEAR(fp.top_z_mm, 50.0, k_eps);
}

TEST(StructureFootprintTest, HalfPipeReachesFullOuterRadius) {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.radius_mm = 800.0;
    s.thickness_mm = 300.0;
    s.length_mm = 2000.0;
    s.arc_concave = true;
    s.sweep_start_rad = 0.0;
    s.sweep_rad = std::numbers::pi;
    s.center_z_mm = 50.0;

    StructureFootprint const fp = structureFootprint(s);

    EXPECT_NEAR(fp.top_z_mm, 50.0 + 1100.0, k_eps);
}

TEST(StructureFootprintTest, SweepContainingPiReachesFullOuterRadius) {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.radius_mm = 800.0;
    s.thickness_mm = 300.0;
    s.length_mm = 2000.0;
    s.arc_concave = true;
    s.sweep_start_rad = std::numbers::pi / 2.0;
    s.sweep_rad = std::numbers::pi;  // covers [pi/2, 3pi/2], contains pi
    s.center_z_mm = 50.0;

    StructureFootprint const fp = structureFootprint(s);

    EXPECT_NEAR(fp.top_z_mm, 50.0 + 1100.0, k_eps);
}

TEST(StructureFootprintTest, ZeroExtentYieldsFourEqualCorners) {
    StructurePrimitive s = box(0.0, 0.0, 0.0);
    s.center_x_mm = 5.0;
    s.center_y_mm = -3.0;

    StructureFootprint const fp = structureFootprint(s);

    for (auto const& corner : fp.corners) {
        EXPECT_NEAR(corner.x_mm, 5.0, k_eps);
        EXPECT_NEAR(corner.y_mm, -3.0, k_eps);
    }
}

TEST(StructureFootprintTest, FrustumIsTheSquareOfItsWiderRadiusAndTopIsItsTopFace) {
    for (auto [b, t] : {std::pair{2000.0, 1000.0}, std::pair{1000.0, 3000.0}}) {
        StructurePrimitive s;
        s.kind = StructureKind::k_frustum;
        s.center_x_mm = 10.0;
        s.center_y_mm = 20.0;
        s.center_z_mm = 500.0;
        s.half_z_mm = 400.0;
        s.radius_mm = b;
        s.top_radius_mm = t;
        double const h = std::max(b, t);
        StructureFootprint const f = structureFootprint(s);
        EXPECT_NEAR(f.corners[0].x_mm, 10.0 + h, k_eps);
        EXPECT_NEAR(f.corners[0].y_mm, 20.0 + h, k_eps);
        EXPECT_NEAR(f.corners[1].x_mm, 10.0 - h, k_eps);
        EXPECT_NEAR(f.corners[1].y_mm, 20.0 + h, k_eps);
        EXPECT_NEAR(f.corners[2].x_mm, 10.0 - h, k_eps);
        EXPECT_NEAR(f.corners[2].y_mm, 20.0 - h, k_eps);
        EXPECT_NEAR(f.corners[3].x_mm, 10.0 + h, k_eps);
        EXPECT_NEAR(f.corners[3].y_mm, 20.0 - h, k_eps);
        EXPECT_NEAR(f.top_z_mm, 900.0, k_eps);
        s.yaw_rad = 0.9;
        EXPECT_EQ(structureFootprint(s), f);
    }
}

TEST(StructureFootprintTest, SphereIsTheSquareOfItsRadiusAndTopIsItsPole) {
    StructurePrimitive s;
    s.kind = StructureKind::k_sphere;
    s.center_x_mm = -10.0;
    s.center_y_mm = 5.0;
    s.center_z_mm = 700.0;
    s.radius_mm = 300.0;
    StructureFootprint const f = structureFootprint(s);
    EXPECT_NEAR(f.corners[0].x_mm, 290.0, k_eps);
    EXPECT_NEAR(f.corners[0].y_mm, 305.0, k_eps);
    EXPECT_NEAR(f.corners[2].x_mm, -310.0, k_eps);
    EXPECT_NEAR(f.corners[2].y_mm, -295.0, k_eps);
    EXPECT_NEAR(f.top_z_mm, 1000.0, k_eps);
    s.yaw_rad = 2.0;
    EXPECT_EQ(structureFootprint(s), f);
}

}  // namespace
}  // namespace unbound
