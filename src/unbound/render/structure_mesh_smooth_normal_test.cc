/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <numbers>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/render/structure_mesh.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/structure/structure_primitive.hpp"

// StructureVertex::smooth_normal (structure_mesh.hpp) on a map holding every structure kind.
namespace unbound::render3d {
namespace {

using F3 = std::array<float, 3>;
using D3 = std::array<double, 3>;
constexpr double k_pi = std::numbers::pi;
constexpr double k_unit_tol = 1e-5;

D3 d(F3 const& a) { return {a[0], a[1], a[2]}; }
D3 sub(D3 const& a, D3 const& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
double dot(D3 const& a, D3 const& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
double len(D3 const& a) { return std::sqrt(dot(a, a)); }
// |sin| of the angle between two vectors (0 = parallel or antiparallel).
double sinBetween(D3 const& a, D3 const& b) {
    D3 const c{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
    return len(c) / (len(a) * len(b));
}

StructurePrimitive box(double cx) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = cx;
    s.center_z_mm = 1000.0;
    s.half_x_mm = 800.0;
    s.half_y_mm = 600.0;
    s.half_z_mm = 1000.0;
    s.yaw_rad = 0.4;
    s.pitch_rad = 0.2;
    return s;
}

StructurePrimitive wedge(double cx) {
    StructurePrimitive s = box(cx);
    s.kind = StructureKind::k_wedge;
    return s;
}

StructurePrimitive taperedBox(double cx) {
    StructurePrimitive s = box(cx);
    s.pitch_rad = 0.0;
    s.top_inset_neg_x_mm = 300.0;
    s.top_inset_pos_x_mm = 100.0;
    s.top_inset_neg_y_mm = 200.0;
    s.top_inset_pos_y_mm = 50.0;
    return s;
}

StructurePrimitive arc(double cx, ArcEdge edge) {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.center_x_mm = cx;
    s.center_z_mm = 4000.0;
    s.radius_mm = 3000.0;
    s.thickness_mm = 400.0;
    s.sweep_start_rad = -k_pi / 2.0;
    s.sweep_rad = k_pi;
    s.length_mm = 4000.0;
    s.arc_edge = edge;
    return s;
}

StructurePrimitive frustum(double cx, double top_r) {
    StructurePrimitive s;
    s.kind = StructureKind::k_frustum;
    s.center_x_mm = cx;
    s.center_z_mm = 1500.0;
    s.radius_mm = 1200.0;
    s.top_radius_mm = top_r;
    s.half_z_mm = 1500.0;
    return s;
}

StructurePrimitive sphere(double cx) {
    StructurePrimitive s;
    s.kind = StructureKind::k_sphere;
    s.center_x_mm = cx;
    s.center_z_mm = 2000.0;
    s.radius_mm = 1500.0;
    return s;
}

StructurePrimitive capsule(double cx) {
    StructurePrimitive s;
    s.kind = StructureKind::k_capsule;
    s.center_x_mm = cx;
    s.center_z_mm = 2500.0;
    s.radius_mm = 1000.0;
    s.half_z_mm = 1500.0;
    s.pitch_rad = 0.5;
    return s;
}

StructurePrimitive bend(double cx, ArcEdge edge) {
    StructurePrimitive s = arc(cx, edge);
    s.kind = StructureKind::k_bend;
    s.length_mm = 0.0;
    s.bend_radius_mm = 6000.0;
    s.bend_rad = k_pi / 2.0;
    return s;
}

enum Slot : std::size_t {
    k_box_i,
    k_wedge_i,
    k_tapered_i,
    k_arc_flat_i,
    k_arc_round_i,
    k_frustum_i,
    k_cone_i,
    k_sphere_i,
    k_capsule_i,
    k_bend_flat_i,
    k_bend_round_i,
    k_count
};

GameMap everyKind() {
    GameMap map;
    map.structures = {box(0.0),
                      wedge(20000.0),
                      taperedBox(40000.0),
                      arc(60000.0, ArcEdge::k_straight),
                      arc(80000.0, ArcEdge::k_rounded),
                      frustum(100000.0, 700.0),
                      frustum(120000.0, 0.0),
                      sphere(140000.0),
                      capsule(160000.0),
                      bend(180000.0, ArcEdge::k_straight),
                      bend(220000.0, ArcEdge::k_rounded)};
    return map;
}

GameMap const& theMap() {
    static GameMap const k_m = everyKind();
    return k_m;
}

StructureMesh const& mesh() {
    static StructureMesh const k_m = buildStructureMesh(theMap());
    return k_m;
}

// The vertices batch `i` draws, each once.
std::vector<StructureVertex> batchVertices(std::size_t i) {
    StructureMesh const& m = mesh();
    std::set<std::uint32_t> seen;
    StructureBatch const& b = m.batches.at(i);
    for (std::uint32_t k = b.first_index; k < b.first_index + b.index_count; ++k) {
        seen.insert(m.indices[k]);
    }
    std::vector<StructureVertex> out;
    for (std::uint32_t v : seen) {
        out.push_back(m.vertices[v]);
    }
    return out;
}

TEST(StructureMeshSmoothNormalTest, EveryKindIsBuiltOneBatchEach) {
    ASSERT_GE(mesh().batches.size(), static_cast<std::size_t>(k_count));
    for (std::size_t i = 0; i < k_count; ++i) {
        EXPECT_FALSE(batchVertices(i).empty()) << i;
    }
}

TEST(StructureMeshSmoothNormalTest, UnitLengthAndOnTheSideOfTheFlatNormalOnEveryVertex) {
    ASSERT_FALSE(mesh().vertices.empty());
    for (std::size_t i = 0; i < mesh().vertices.size(); ++i) {
        StructureVertex const& v = mesh().vertices[i];
        EXPECT_NEAR(len(d(v.smooth_normal)), 1.0, k_unit_tol) << i;
        EXPECT_GT(dot(d(v.smooth_normal), d(v.normal)), 0.0) << i;
    }
}

TEST(StructureMeshSmoothNormalTest, PlanarKindsCarryTheFlatNormal) {
    for (std::size_t i : {k_box_i, k_wedge_i, k_tapered_i}) {
        for (StructureVertex const& v : batchVertices(i)) {
            EXPECT_EQ(v.smooth_normal, v.normal) << i;
        }
    }
}

TEST(StructureMeshSmoothNormalTest, ArcShellIsRadialFromTheAxis) {
    for (std::size_t i : {k_arc_flat_i, k_arc_round_i}) {
        StructurePrimitive const& s = theMap().structures[i];
        double const radii[2] = {s.radius_mm, s.radius_mm + s.thickness_mm};
        int shell = 0;
        for (StructureVertex const& v : batchVertices(i)) {
            D3 const p = d(v.position);
            D3 const radial{p[0] - s.center_x_mm, 0.0, p[2] - s.center_z_mm};
            double const r = len(radial);
            bool const on_shell = std::abs(r - radii[0]) < 1.0 || std::abs(r - radii[1]) < 1.0;
            // A shell facet's flat normal is near the radial line; caps and cuts are not.
            if (!on_shell || std::abs(dot(d(v.normal), radial)) / r < 0.9) {
                continue;
            }
            ++shell;
            EXPECT_NEAR(v.smooth_normal[1], 0.0, k_unit_tol) << i;  // perpendicular to the axis
            EXPECT_NEAR(sinBetween(d(v.smooth_normal), radial), 0.0, k_unit_tol) << i;
        }
        EXPECT_GT(shell, 0) << i;
    }
}

TEST(StructureMeshSmoothNormalTest, FrustumSideIsPerpendicularToTheSideLine) {
    for (std::size_t i : {k_frustum_i, k_cone_i}) {
        StructurePrimitive const& s = theMap().structures[i];
        int side = 0;
        for (StructureVertex const& v : batchVertices(i)) {
            D3 const p = d(v.position);
            D3 const radial{p[0] - s.center_x_mm, p[1] - s.center_y_mm, 0.0};
            if (std::abs(v.normal[2]) > 0.999f || len(radial) < 1.0) {
                continue;  // a cap, or the apex
            }
            ++side;
            double const t = std::atan2(radial[1], radial[0]);
            D3 const line{(s.top_radius_mm - s.radius_mm) * std::cos(t),
                          (s.top_radius_mm - s.radius_mm) * std::sin(t), 2.0 * s.half_z_mm};
            EXPECT_NEAR(dot(d(v.smooth_normal), line) / len(line), 0.0, k_unit_tol) << i;
            EXPECT_GT(dot(d(v.smooth_normal), radial), 0.0) << i;  // outward
        }
        EXPECT_GT(side, 0) << i;
    }
}

TEST(StructureMeshSmoothNormalTest, SphereIsParallelToTheVertexMinusTheCentre) {
    StructurePrimitive const& s = theMap().structures[k_sphere_i];
    D3 const c{s.center_x_mm, s.center_y_mm, s.center_z_mm};
    for (StructureVertex const& v : batchVertices(k_sphere_i)) {
        D3 const out = sub(d(v.position), c);
        EXPECT_NEAR(sinBetween(d(v.smooth_normal), out), 0.0, k_unit_tol);
        EXPECT_GT(dot(d(v.smooth_normal), out), 0.0);
    }
}

// Vertices at one position on one curved surface carry the same smooth normal. Two surfaces of
// one structure meet at a crease well over 30 degrees in these shapes, so smooth normals within
// 30 degrees at one position belong to one surface.
TEST(StructureMeshSmoothNormalTest, EqualPositionsOnOneCurvedSurfaceAgree) {
    double const cos30 = std::cos(k_pi / 6.0);
    for (std::size_t i : {k_arc_flat_i, k_arc_round_i, k_frustum_i, k_cone_i, k_sphere_i,
                          k_capsule_i, k_bend_flat_i, k_bend_round_i}) {
        std::map<std::tuple<float, float, float>, std::vector<F3>> at;
        for (StructureVertex const& v : batchVertices(i)) {
            at[{v.position[0], v.position[1], v.position[2]}].push_back(v.smooth_normal);
        }
        int compared = 0;
        StructurePrimitive const& s = theMap().structures[i];
        for (auto const& [pos, normals] : at) {
            double const off_axis =
                std::hypot(std::get<0>(pos) - s.center_x_mm, std::get<1>(pos) - s.center_y_mm);
            if (s.kind == StructureKind::k_frustum && off_axis < 1.0) {
                continue;  // an apex vertex takes its facet's normal
            }
            for (std::size_t a = 0; a < normals.size(); ++a) {
                for (std::size_t b = a + 1; b < normals.size(); ++b) {
                    if (dot(d(normals[a]), d(normals[b])) < cos30) {
                        continue;
                    }
                    ++compared;
                    for (int k = 0; k < 3; ++k) {
                        EXPECT_NEAR(normals[a][k], normals[b][k], k_unit_tol) << i;
                    }
                }
            }
        }
        EXPECT_GT(compared, 0) << i;
    }
}

}  // namespace
}  // namespace unbound::render3d
