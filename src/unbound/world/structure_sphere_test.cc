/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/structure_sphere.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/world/structure_bounds.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// boundingSphere's contract: centred on the structure's centre, every contained point inside or on
// it, the per-kind reach of its \detail, and box and wedge radii independent of orientation.
namespace unbound {
namespace {

constexpr double k_pi = std::numbers::pi;

StructurePrimitive boxShape() {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = 300.0;
    s.center_y_mm = -200.0;
    s.center_z_mm = 500.0;
    s.half_x_mm = 1500.0;
    s.half_y_mm = 700.0;
    s.half_z_mm = 900.0;
    return s;
}

StructurePrimitive taperedBox() {
    StructurePrimitive s = boxShape();
    s.yaw_rad = 0.3;
    s.top_inset_neg_x_mm = -400.0;
    s.top_inset_pos_x_mm = 200.0;
    s.top_inset_neg_y_mm = 300.0;
    s.top_inset_pos_y_mm = -250.0;
    return s;
}

StructurePrimitive tilted(StructurePrimitive s) {
    s.yaw_rad = 0.7;
    s.pitch_rad = 0.4;
    s.roll_rad = -0.3;
    return s;
}

StructurePrimitive wedgeShape() {
    StructurePrimitive s = boxShape();
    s.kind = StructureKind::k_wedge;
    return s;
}

StructurePrimitive arcShape(bool concave, double slope) {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.center_x_mm = -100.0;
    s.center_y_mm = 200.0;
    s.center_z_mm = 1200.0;
    s.yaw_rad = 0.4;
    s.radius_mm = 1200.0;
    s.thickness_mm = 400.0;
    s.sweep_start_rad = 0.2;
    s.sweep_rad = 1.4 * k_pi;
    s.length_mm = 2400.0;
    s.arc_concave = concave;
    s.arc_edge = ArcEdge::k_rounded;
    s.slope = slope;
    return s;
}

StructurePrimitive frustumShape(double top_radius) {
    StructurePrimitive s;
    s.kind = StructureKind::k_frustum;
    s.center_x_mm = 100.0;
    s.center_y_mm = -200.0;
    s.center_z_mm = 1000.0;
    s.half_z_mm = 1000.0;
    s.radius_mm = 1800.0;
    s.top_radius_mm = top_radius;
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

StructurePrimitive bendShape(double bend_radius) {
    StructurePrimitive s;
    s.kind = StructureKind::k_bend;
    s.center_x_mm = 200.0;
    s.center_y_mm = -100.0;
    s.center_z_mm = 1000.0;
    s.yaw_rad = 0.5;
    s.radius_mm = 800.0;
    s.thickness_mm = 300.0;
    s.sweep_rad = k_pi / 2.0;
    s.arc_concave = true;
    s.arc_edge = ArcEdge::k_rounded;
    s.bend_radius_mm = bend_radius;
    s.bend_rad = bend_radius > 0.0 ? k_pi / 2.0 : 2.0 * k_pi;
    return s;
}

std::vector<std::pair<std::string, StructurePrimitive>> shapes() {
    return {
        {"box plain", boxShape()},
        {"box tapered, negative inset", taperedBox()},
        {"box tilted", tilted(boxShape())},
        {"wedge plain", wedgeShape()},
        {"wedge tilted", tilted(wedgeShape())},
        {"arc concave", arcShape(true, 0.0)},
        {"arc convex", arcShape(false, 0.0)},
        {"arc sloped", arcShape(true, 0.3)},
        {"frustum cone", frustumShape(0.0)},
        {"frustum cylinder", frustumShape(1800.0)},
        {"sphere", sphereShape()},
        {"bend corner", bendShape(1500.0)},
        {"bend bowl", bendShape(0.0)},
    };
}

// The documented reach of boundingSphere's \detail, in mm.
double documentedReachMm(StructurePrimitive const& s) {
    switch (s.kind) {
        case StructureKind::k_box: {
            double const rx =
                s.half_x_mm + std::max({0.0, -s.top_inset_neg_x_mm, -s.top_inset_pos_x_mm});
            double const ry =
                s.half_y_mm + std::max({0.0, -s.top_inset_neg_y_mm, -s.top_inset_pos_y_mm});
            return std::sqrt(rx * rx + ry * ry + s.half_z_mm * s.half_z_mm);
        }
        case StructureKind::k_wedge:
            return std::sqrt(s.half_x_mm * s.half_x_mm + s.half_y_mm * s.half_y_mm +
                             s.half_z_mm * s.half_z_mm);
        case StructureKind::k_arc: {
            double const r_out =
                s.radius_mm + std::max(0.0, s.thickness_mm) + std::abs(s.slope) * s.length_mm / 2.0;
            return std::sqrt(r_out * r_out + s.length_mm * s.length_mm / 4.0);
        }
        case StructureKind::k_frustum: {
            double const r = std::max(s.radius_mm, s.top_radius_mm);
            return std::sqrt(r * r + s.half_z_mm * s.half_z_mm);
        }
        case StructureKind::k_sphere:
            return s.radius_mm;
        case StructureKind::k_bend: {
            double const r_out = s.radius_mm + std::max(0.0, s.thickness_mm);
            double const r_plan = s.bend_radius_mm + r_out;
            return std::sqrt(r_plan * r_plan + r_out * r_out);
        }
    }
    return 0.0;
}

}  // namespace

TEST(BoundingSphereTest, CentreIsTheStructuresCentre) {
    for (auto const& [name, s] : shapes()) {
        SCOPED_TRACE(name);
        BoundingSphere const b = boundingSphere(s);
        EXPECT_QUANTITY_NEAR(s.center_x_mm * mm, b.center.x, 1e-9 * mm);
        EXPECT_QUANTITY_NEAR(s.center_y_mm * mm, b.center.y, 1e-9 * mm);
        EXPECT_QUANTITY_NEAR(s.center_z_mm * mm, b.center.z, 1e-9 * mm);
    }
}

TEST(BoundingSphereTest, EveryContainedLatticePointLiesWithinTheRadius) {
    constexpr int k_n = 9;
    for (auto const& [name, s] : shapes()) {
        SCOPED_TRACE(name);
        BoundingSphere const b = boundingSphere(s);
        StructureBounds const box = structureBounds(s);
        Vec3<double> const c{s.center_x_mm, s.center_y_mm, s.center_z_mm};
        int contained = 0;
        for (int i = 0; i < k_n; ++i) {
            for (int j = 0; j < k_n; ++j) {
                for (int k = 0; k < k_n; ++k) {
                    double const f = 1.0 / (k_n - 1);
                    Vec3<double> const p{box.min_mm.x + (box.max_mm.x - box.min_mm.x) * i * f,
                                         box.min_mm.y + (box.max_mm.y - box.min_mm.y) * j * f,
                                         box.min_mm.z + (box.max_mm.z - box.min_mm.z) * k * f};
                    if (!structureContainsPoint(s, p)) {
                        continue;
                    }
                    ++contained;
                    double const d = std::hypot(p.x - c.x, p.y - c.y, p.z - c.z);
                    EXPECT_TRUE(d * mm <= b.radius + 1e-9 * mm)
                        << "distance " << d << " mm, point (" << p.x << ", " << p.y << ", " << p.z
                        << ")";
                }
            }
        }
        EXPECT_GT(contained, 0);
    }
}

TEST(BoundingSphereTest, RadiusIsTheDocumentedReachOfEachKind) {
    for (auto const& [name, s] : shapes()) {
        SCOPED_TRACE(name);
        EXPECT_QUANTITY_NEAR(documentedReachMm(s) * mm, boundingSphere(s).radius, 1e-6 * mm);
    }
}

TEST(BoundingSphereTest, OrientationDoesNotChangeTheRadiusOfABoxOrWedge) {
    for (StructurePrimitive const& base : {boxShape(), taperedBox(), wedgeShape()}) {
        SCOPED_TRACE(static_cast<int>(base.kind));
        auto const reference = boundingSphere(base).radius;
        for (double yaw : {0.0, 0.9, -2.1}) {
            for (double pitch : {0.0, 0.35, -1.2}) {
                for (double roll : {0.0, 0.5, -0.8}) {
                    StructurePrimitive s = base;
                    s.yaw_rad = yaw;
                    s.pitch_rad = pitch;
                    s.roll_rad = roll;
                    EXPECT_QUANTITY_EQ(reference, boundingSphere(s).radius);
                }
            }
        }
    }
}

}  // namespace unbound
