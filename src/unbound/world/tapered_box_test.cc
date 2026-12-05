/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <utility>
#include <vector>

#include "src/unbound/world/box_section.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/structure_footprint.hpp"
#include "src/unbound/world/structure_reflect.hpp"
#include "unbound/structure/structure_primitive.hpp"

// The tapered box's one solid, seen through every world-side query: boxSectionAt's linear
// section, boxIsTapered / boxShapeValid, structureContainsPoint, the mirror helpers,
// structureFootprint and spawnSurfaceHeight. Every expectation is derived from the documented
// section formula, never from a tuned number.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

Vec3<double> pt(double x, double y, double z) { return {x, y, z}; }

StructurePrimitive box(double hx, double hy, double hz) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.half_x_mm = hx;
    s.half_y_mm = hy;
    s.half_z_mm = hz;
    return s;
}

StructurePrimitive tapered(double neg_x, double pos_x, double neg_y, double pos_y) {
    StructurePrimitive s = box(2000.0, 1000.0, 1000.0);
    s.top_inset_neg_x_mm = neg_x;
    s.top_inset_pos_x_mm = pos_x;
    s.top_inset_neg_y_mm = neg_y;
    s.top_inset_pos_y_mm = pos_y;
    return s;
}

// The section formula of box_section.hpp, written out independently.
BoxSectionMm expectedSection(StructurePrimitive const& b, double z) {
    double const t = (z + b.half_z_mm) / (2.0 * b.half_z_mm);
    return {-b.half_x_mm + t * b.top_inset_neg_x_mm, b.half_x_mm - t * b.top_inset_pos_x_mm,
            -b.half_y_mm + t * b.top_inset_neg_y_mm, b.half_y_mm - t * b.top_inset_pos_y_mm};
}

void expectSectionNear(BoxSectionMm const& a, BoxSectionMm const& b) {
    EXPECT_NEAR(a.min_x_mm, b.min_x_mm, 1e-9);
    EXPECT_NEAR(a.max_x_mm, b.max_x_mm, 1e-9);
    EXPECT_NEAR(a.min_y_mm, b.min_y_mm, 1e-9);
    EXPECT_NEAR(a.max_y_mm, b.max_y_mm, 1e-9);
}

// --- boxSectionAt ------------------------------------------------------------

TEST(BoxSectionAtTest, BottomIsTheFullRectangle) {
    StructurePrimitive const b = tapered(400.0, 200.0, 100.0, 300.0);
    expectSectionNear(boxSectionAt(b, -1000.0), {-2000.0, 2000.0, -1000.0, 1000.0});
}

TEST(BoxSectionAtTest, TopIsInsetPerSide) {
    StructurePrimitive const b = tapered(400.0, 200.0, 100.0, 300.0);
    expectSectionNear(boxSectionAt(b, 1000.0), {-1600.0, 1800.0, -900.0, 700.0});
}

TEST(BoxSectionAtTest, MidpointIsTheAverageOfBottomAndTop) {
    StructurePrimitive const b = tapered(400.0, -200.0, 100.0, 300.0);
    BoxSectionMm const lo = boxSectionAt(b, -1000.0);
    BoxSectionMm const hi = boxSectionAt(b, 1000.0);
    expectSectionNear(boxSectionAt(b, 0.0),
                      {(lo.min_x_mm + hi.min_x_mm) / 2.0, (lo.max_x_mm + hi.max_x_mm) / 2.0,
                       (lo.min_y_mm + hi.min_y_mm) / 2.0, (lo.max_y_mm + hi.max_y_mm) / 2.0});
}

TEST(BoxSectionAtTest, MatchesTheLinearFormulaAtSampledHeights) {
    StructurePrimitive const b = tapered(400.0, -200.0, 100.0, 300.0);
    for (double z : {-1000.0, -731.0, -250.0, 0.0, 333.0, 999.0}) {
        expectSectionNear(boxSectionAt(b, z), expectedSection(b, z));
    }
}

TEST(BoxSectionAtTest, ZeroInsetsAreConstantHalfExtents) {
    StructurePrimitive const b = box(2000.0, 1000.0, 1000.0);
    for (double z : {-1000.0, -400.0, 0.0, 600.0, 1000.0}) {
        expectSectionNear(boxSectionAt(b, z), {-2000.0, 2000.0, -1000.0, 1000.0});
    }
}

// --- boxIsTapered / boxShapeValid --------------------------------------------

TEST(BoxIsTaperedTest, PlainBoxIsNotTapered) { EXPECT_FALSE(boxIsTapered(box(1, 1, 1))); }

TEST(BoxIsTaperedTest, AnySingleNonZeroInsetIsTapered) {
    for (int side = 0; side < 4; ++side) {
        for (double v : {50.0, -50.0}) {
            std::array<double, 4> insets{};
            insets[side] = v;
            EXPECT_TRUE(boxIsTapered(tapered(insets[0], insets[1], insets[2], insets[3])))
                << "side " << side << " inset " << v;
        }
    }
}

TEST(BoxShapeValidTest, PlainAndModeratelyTaperedBoxesAreValid) {
    EXPECT_TRUE(boxShapeValid(box(2000.0, 1000.0, 1000.0)));
    EXPECT_TRUE(boxShapeValid(tapered(400.0, 200.0, 100.0, 300.0)));
    EXPECT_TRUE(boxShapeValid(tapered(-400.0, -200.0, -100.0, -300.0)));
}

TEST(BoxShapeValidTest, InsetsSummingToTheFullWidthAreInvalid) {
    // half_x 2000, half_y 1000: full widths 4000 and 2000.
    EXPECT_FALSE(boxShapeValid(tapered(2500.0, 1500.0, 0.0, 0.0)));
    EXPECT_FALSE(boxShapeValid(tapered(0.0, 0.0, 1200.0, 800.0)));
    EXPECT_FALSE(boxShapeValid(tapered(3000.0, 1500.0, 0.0, 0.0)));
    EXPECT_TRUE(boxShapeValid(tapered(2499.0, 1500.0, 0.0, 0.0)));
}

TEST(BoxShapeValidTest, AZeroHalfExtentIsInvalid) {
    EXPECT_FALSE(boxShapeValid(box(0.0, 1000.0, 1000.0)));
    EXPECT_FALSE(boxShapeValid(box(2000.0, 0.0, 1000.0)));
    EXPECT_FALSE(boxShapeValid(box(2000.0, 1000.0, 0.0)));
}

// --- structureContainsPoint (tapered) -----------------------------------------

TEST(TaperedBoxContainsTest, EachSlopedFaceAtThreeHeights) {
    StructurePrimitive const b = tapered(400.0, 200.0, 100.0, 300.0);
    for (double z : {-800.0, 0.0, 800.0}) {
        BoxSectionMm const s = expectedSection(b, z);
        EXPECT_TRUE(structureContainsPoint(b, pt(s.max_x_mm - 1.0, 0, z))) << z;
        EXPECT_FALSE(structureContainsPoint(b, pt(s.max_x_mm + 1.0, 0, z))) << z;
        EXPECT_TRUE(structureContainsPoint(b, pt(s.min_x_mm + 1.0, 0, z))) << z;
        EXPECT_FALSE(structureContainsPoint(b, pt(s.min_x_mm - 1.0, 0, z))) << z;
        EXPECT_TRUE(structureContainsPoint(b, pt(0, s.max_y_mm - 1.0, z))) << z;
        EXPECT_FALSE(structureContainsPoint(b, pt(0, s.max_y_mm + 1.0, z))) << z;
        EXPECT_TRUE(structureContainsPoint(b, pt(0, s.min_y_mm + 1.0, z))) << z;
        EXPECT_FALSE(structureContainsPoint(b, pt(0, s.min_y_mm - 1.0, z))) << z;
    }
}

TEST(TaperedBoxContainsTest, TopFaceCentreInsideJustAboveOutside) {
    StructurePrimitive const b = tapered(400.0, 200.0, 100.0, 300.0);
    BoxSectionMm const top = expectedSection(b, 1000.0);
    double const cx = (top.min_x_mm + top.max_x_mm) / 2.0;
    double const cy = (top.min_y_mm + top.max_y_mm) / 2.0;
    EXPECT_TRUE(structureContainsPoint(b, pt(cx, cy, 1000.0)));
    EXPECT_FALSE(structureContainsPoint(b, pt(cx, cy, 1001.0)));
}

TEST(TaperedBoxContainsTest, NegativeInsetOverhangInsideNearTopOutsideNearBottom) {
    // The +x side leans out; x lies beyond the bottom footprint.
    StructurePrimitive const b = tapered(0.0, -500.0, 0.0, 0.0);
    double const x = 2300.0;
    EXPECT_TRUE(structureContainsPoint(b, pt(x, 0, 950.0)));
    EXPECT_FALSE(structureContainsPoint(b, pt(x, 0, -950.0)));
}

TEST(TaperedBoxContainsTest, YawedCopyAgreesInTheLocalFrame) {
    StructurePrimitive const local = tapered(400.0, -200.0, 100.0, 300.0);
    StructurePrimitive yawed = local;
    yawed.center_x_mm = 5000.0;
    yawed.center_y_mm = -3000.0;
    yawed.center_z_mm = 700.0;
    yawed.yaw_rad = 0.7;
    double const c = std::cos(yawed.yaw_rad);
    double const s = std::sin(yawed.yaw_rad);
    for (double lx = -2500.0; lx <= 2500.0; lx += 137.3) {
        for (double ly = -1400.0; ly <= 1400.0; ly += 171.1) {
            for (double lz = -1100.0; lz <= 1100.0; lz += 213.7) {
                Vec3<double> const world{yawed.center_x_mm + c * lx - s * ly,
                                         yawed.center_y_mm + s * lx + c * ly,
                                         yawed.center_z_mm + lz};
                EXPECT_EQ(structureContainsPoint(yawed, world),
                          structureContainsPoint(local, pt(lx, ly, lz)))
                    << lx << "," << ly << "," << lz;
            }
        }
    }
}

// --- flipLocalY / reflectStructureX / reflectStructureY ------------------------

std::vector<std::pair<char const*, StructurePrimitive>> everyKind() {
    std::vector<std::pair<char const*, StructurePrimitive>> out;
    StructurePrimitive plain = box(2000.0, 1000.0, 800.0);
    plain.center_x_mm = 3000.0;
    plain.center_y_mm = 1500.0;
    plain.yaw_rad = 0.4;
    out.emplace_back("plain box", plain);
    StructurePrimitive asym = tapered(300.0, -150.0, 50.0, 400.0);
    asym.center_x_mm = 3000.0;
    asym.center_y_mm = 1500.0;
    asym.center_z_mm = 200.0;
    asym.yaw_rad = 0.4;
    out.emplace_back("asymmetric tapered box", asym);
    StructurePrimitive wedge = plain;
    wedge.kind = StructureKind::k_wedge;
    out.emplace_back("wedge", wedge);
    StructurePrimitive arc;
    arc.kind = StructureKind::k_arc;
    arc.center_x_mm = 2000.0;
    arc.center_y_mm = 1000.0;
    arc.center_z_mm = 1500.0;
    arc.yaw_rad = 0.4;
    arc.radius_mm = 1500.0;
    arc.sweep_start_rad = 0.2;
    arc.sweep_rad = 1.3;
    arc.length_mm = 2000.0;
    arc.thickness_mm = 300.0;
    out.emplace_back("arc", arc);
    StructurePrimitive frustum;
    frustum.kind = StructureKind::k_frustum;
    frustum.center_x_mm = 2500.0;
    frustum.center_y_mm = 1200.0;
    frustum.radius_mm = 2000.0;
    frustum.top_radius_mm = 800.0;
    frustum.half_z_mm = 1000.0;
    out.emplace_back("frustum", frustum);
    StructurePrimitive sphere;
    sphere.kind = StructureKind::k_sphere;
    sphere.center_x_mm = 2500.0;
    sphere.center_y_mm = 1200.0;
    sphere.radius_mm = 1800.0;
    out.emplace_back("sphere", sphere);
    return out;
}

template <typename Fn>
void forSamples(Fn&& fn) {
    for (double x = -1300.0; x <= 6300.0; x += 197.3) {
        for (double y = -2700.0; y <= 4700.0; y += 211.9) {
            for (double z = -2100.0; z <= 3300.0; z += 263.1) fn(pt(x, y, z));
        }
    }
}

TEST(StructureReflectTest, ReflectXKeepsContainmentForEveryKind) {
    for (auto const& [name, s] : everyKind()) {
        StructurePrimitive const r = reflectStructureX(s);
        forSamples([&](Vec3<double> const& p) {
            ASSERT_EQ(structureContainsPoint(r, pt(-p.x, p.y, p.z)), structureContainsPoint(s, p))
                << name << " at " << p.x << "," << p.y << "," << p.z;
        });
    }
}

TEST(StructureReflectTest, ReflectYKeepsContainmentForEveryKind) {
    for (auto const& [name, s] : everyKind()) {
        StructurePrimitive const r = reflectStructureY(s);
        forSamples([&](Vec3<double> const& p) {
            ASSERT_EQ(structureContainsPoint(r, pt(p.x, -p.y, p.z)), structureContainsPoint(s, p))
                << name << " at " << p.x << "," << p.y << "," << p.z;
        });
    }
}

TEST(StructureReflectTest, DoubleReflectionRestoresContainment) {
    for (auto const& [name, s] : everyKind()) {
        StructurePrimitive const xx = reflectStructureX(reflectStructureX(s));
        StructurePrimitive const yy = reflectStructureY(reflectStructureY(s));
        forSamples([&](Vec3<double> const& p) {
            bool const in = structureContainsPoint(s, p);
            ASSERT_EQ(structureContainsPoint(xx, p), in) << name << " xx";
            ASSERT_EQ(structureContainsPoint(yy, p), in) << name << " yy";
        });
    }
}

TEST(StructureReflectTest, FlipLocalYMirrorsAcrossTheLocalXzPlane) {
    for (auto const& [name, s] : everyKind()) {
        if (s.kind != StructureKind::k_box) continue;
        StructurePrimitive local = s;
        local.center_x_mm = local.center_y_mm = local.center_z_mm = 0.0;
        local.yaw_rad = 0.0;
        StructurePrimitive const f = flipLocalY(local);
        forSamples([&](Vec3<double> const& p) {
            Vec3<double> const q = pt(p.x - 3000.0, p.y - 1000.0, p.z);
            ASSERT_EQ(structureContainsPoint(f, pt(q.x, -q.y, q.z)),
                      structureContainsPoint(local, q))
                << name;
        });
    }
}

TEST(StructureReflectTest, FlipLocalYSwapsTheYInsetsOnly) {
    StructurePrimitive const s = tapered(300.0, -150.0, 50.0, 400.0);
    StructurePrimitive const f = flipLocalY(s);
    EXPECT_DOUBLE_EQ(f.top_inset_neg_y_mm, s.top_inset_pos_y_mm);
    EXPECT_DOUBLE_EQ(f.top_inset_pos_y_mm, s.top_inset_neg_y_mm);
    EXPECT_DOUBLE_EQ(f.top_inset_neg_x_mm, s.top_inset_neg_x_mm);
    EXPECT_DOUBLE_EQ(f.top_inset_pos_x_mm, s.top_inset_pos_x_mm);
    EXPECT_DOUBLE_EQ(f.center_y_mm, s.center_y_mm);
    EXPECT_DOUBLE_EQ(f.yaw_rad, s.yaw_rad);
}

// --- structureFootprint --------------------------------------------------------

// Inclusive point-in-convex-quad (corners CCW), with a small tolerance.
bool quadContains(StructureFootprint const& fp, double x, double y) {
    for (int i = 0; i < 4; ++i) {
        FootprintPoint const& a = fp.corners[i];
        FootprintPoint const& b = fp.corners[(i + 1) % 4];
        double const cross = (b.x_mm - a.x_mm) * (y - a.y_mm) - (b.y_mm - a.y_mm) * (x - a.x_mm);
        if (cross < -1e-6) return false;
    }
    return true;
}

TEST(TaperedBoxFootprintTest, ContainsThePlanProjectionOfSolidPoints) {
    for (double sign : {1.0, -1.0}) {
        StructurePrimitive s = tapered(sign * 300.0, sign * 150.0, sign * 50.0, sign * 400.0);
        s.center_x_mm = 3000.0;
        s.center_y_mm = 1500.0;
        s.yaw_rad = 0.4;
        StructureFootprint const fp = structureFootprint(s);
        int solid = 0;
        forSamples([&](Vec3<double> const& p) {
            if (!structureContainsPoint(s, p)) return;
            ++solid;
            ASSERT_TRUE(quadContains(fp, p.x, p.y))
                << "sign " << sign << " at " << p.x << "," << p.y << "," << p.z;
        });
        EXPECT_GT(solid, 0);
    }
}

// --- spawnSurfaceHeight --------------------------------------------------------

GameMap flatMap() {
    GameMap map;
    map.width_m = 40.0;
    map.depth_m = 20.0;
    map.cell_size_m = 4.0;
    MapLayer layer;
    layer.grid_width = 3;
    layer.grid_height = 2;
    layer.heights_m = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    layer.normals_xyz_m.resize(layer.heights_m.size() * 3);
    for (std::size_t i = 0; i < layer.heights_m.size(); ++i) layer.normals_xyz_m[i * 3 + 2] = 1.0f;
    map.layers.push_back(std::move(layer));
    return map;
}

TEST(TaperedBoxSpawnSurfaceTest, OverTheTopFaceIsTheTopHeight) {
    GameMap map = flatMap();
    StructurePrimitive b = tapered(400.0, 400.0, 200.0, 200.0);
    b.center_z_mm = 50'000.0;
    map.structures.push_back(b);
    EXPECT_NEAR(spawnSurfaceHeight(map, 0.0 * mm, 0.0 * mm).numerical_value_in(mm),
                b.center_z_mm + b.half_z_mm, 1e-6);
}

TEST(TaperedBoxSpawnSurfaceTest, OverTheSlopedRimLandsOnTheSlopedFace) {
    GameMap map = flatMap();
    StructurePrimitive b = tapered(400.0, 400.0, 200.0, 200.0);
    b.center_z_mm = 50'000.0;
    map.structures.push_back(b);
    // Between the top edge (400 mm in) and the footprint edge.
    double const x = b.half_x_mm - 150.0;
    double const h = spawnSurfaceHeight(map, x * mm, 0.0 * mm).numerical_value_in(mm);
    EXPECT_GT(h, b.center_z_mm - b.half_z_mm);
    EXPECT_LT(h, b.center_z_mm + b.half_z_mm);
    EXPECT_TRUE(structureContainsPoint(b, pt(x, 0.0, h - 1e-6)));
    EXPECT_FALSE(structureContainsPoint(b, pt(x, 0.0, h + 1.0)));
}

TEST(TaperedBoxSpawnSurfaceTest, UnderAnOverhangingSideIsTheTopHeight) {
    GameMap map = flatMap();
    StructurePrimitive b = tapered(0.0, -500.0, 0.0, 0.0);
    b.center_z_mm = 50'000.0;
    map.structures.push_back(b);
    double const x = b.half_x_mm + 250.0;
    EXPECT_NEAR(spawnSurfaceHeight(map, x * mm, 0.0 * mm).numerical_value_in(mm),
                b.center_z_mm + b.half_z_mm, 1e-6);
}

}  // namespace
}  // namespace unbound
