/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/structure_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/structure/structure_style.hpp"

namespace unbound::render3d {
namespace {

/// \brief The explicit tessellation count these tests pass where they mean a fixed count.
constexpr int k_fixed_segments = 24;

struct Vec3f {
    double x = 0.0, y = 0.0, z = 0.0;
};
Vec3f toVec3f(std::array<float, 3> const& a) {
    return {static_cast<double>(a[0]), static_cast<double>(a[1]), static_cast<double>(a[2])};
}
Vec3f sub(Vec3f const& a, Vec3f const& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3f crossV(Vec3f const& a, Vec3f const& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double dotV(Vec3f const& a, Vec3f const& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

GameMap mapWith(std::vector<StructurePrimitive> prims) {
    GameMap map;
    map.structures = std::move(prims);
    return map;
}

StructurePrimitive box() {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.half_x_mm = 2000.0;
    s.half_y_mm = 1000.0;
    s.half_z_mm = 1500.0;
    return s;
}

// Every triangle's geometric normal agrees with its stored (flat) normal, and
// every stored normal is unit length.
void expectConsistentWindingAndUnitNormals(StructureMesh const& mesh) {
    ASSERT_EQ(mesh.indices.size() % 3, 0u);
    ASSERT_FALSE(mesh.vertices.empty());
    for (StructureVertex const& v : mesh.vertices) {
        Vec3f const n = toVec3f(v.normal);
        EXPECT_NEAR(std::sqrt(dotV(n, n)), 1.0, 1e-4);
    }
    for (std::size_t t = 0; t < mesh.indices.size(); t += 3) {
        Vec3f const p0 = toVec3f(mesh.vertices[mesh.indices[t]].position);
        Vec3f const p1 = toVec3f(mesh.vertices[mesh.indices[t + 1]].position);
        Vec3f const p2 = toVec3f(mesh.vertices[mesh.indices[t + 2]].position);
        Vec3f const face = crossV(sub(p1, p0), sub(p2, p0));
        Vec3f const stored = toVec3f(mesh.vertices[mesh.indices[t]].normal);
        EXPECT_GT(dotV(face, stored), 0.0) << "triangle " << (t / 3);
    }
}

TEST(StructureMeshTest, EmptyMapYieldsEmptyMesh) {
    StructureMesh const mesh = buildStructureMesh(GameMap{});
    EXPECT_TRUE(mesh.vertices.empty());
    EXPECT_TRUE(mesh.indices.empty());
    EXPECT_TRUE(mesh.batches.empty());
}

TEST(StructureMeshTest, BoxHasSixFlatFaces) {
    StructureMesh const mesh = buildStructureMesh(mapWith({box()}));
    EXPECT_EQ(mesh.vertices.size(), 24u);  // 6 faces x 4 verts, flat-shaded
    EXPECT_EQ(mesh.indices.size(), 36u);   // 6 faces x 2 tris x 3
    expectConsistentWindingAndUnitNormals(mesh);
}

TEST(StructureMeshTest, WedgeHasThreeQuadsAndTwoTriangles) {
    StructurePrimitive w = box();
    w.kind = StructureKind::k_wedge;
    StructureMesh const mesh = buildStructureMesh(mapWith({w}));
    EXPECT_EQ(mesh.vertices.size(), 3u * 4u + 2u * 3u);  // 18
    EXPECT_EQ(mesh.indices.size(), 3u * 6u + 2u * 3u);   // 24
    expectConsistentWindingAndUnitNormals(mesh);
}

StructurePrimitive arcPrim(double radius, double sweep, double length) {
    StructurePrimitive a;
    a.kind = StructureKind::k_arc;
    a.radius_mm = radius;
    a.sweep_rad = sweep;
    a.length_mm = length;
    return a;
}

double maxRadialFromAxis(StructureMesh const& mesh) {
    double best = 0.0;
    for (StructureVertex const& v : mesh.vertices) {
        best = std::max(best, std::hypot(static_cast<double>(v.position[0]),
                                         static_cast<double>(v.position[2])));
    }
    return best;
}
double minRadialFromAxis(StructureMesh const& mesh) {
    double best = 1e30;
    for (StructureVertex const& v : mesh.vertices) {
        best = std::min(best, std::hypot(static_cast<double>(v.position[0]),
                                         static_cast<double>(v.position[2])));
    }
    return best;
}

// A solid pipe = inner shell + outer shell + two annular end rings (segs quads
// each) plus a finished edge (one straight quad, or k_arc_edge_segments) at
// each of the two sweep ends.
TEST(StructureMeshTest, SolidArcHasTwoShellsEndRingsAndStraightEdges) {
    constexpr int k_segs = 12;
    StructurePrimitive a = arcPrim(4000.0, 3.14159265358979323846, 8000.0);  // half-pipe
    StructureMesh const mesh = buildStructureMesh(mapWith({a}), k_segs);
    std::size_t const quads = 4u * k_segs + 2u;  // 2 shells + 2 rings + 2 cuts
    EXPECT_EQ(mesh.vertices.size(), quads * 4u);
    EXPECT_EQ(mesh.indices.size(), quads * 6u);
    expectConsistentWindingAndUnitNormals(mesh);
}

// A closed pipe (sweep 2*pi) is a ring: two shells and two full annular end
// faces, but no edge lips (which would be interior seam artifacts).
TEST(StructureMeshTest, ClosedPipeHasTwoShellsAndTwoEndRings) {
    constexpr int k_segs = 16;
    StructurePrimitive a = arcPrim(3000.0, 2.0 * 3.14159265358979323846, 8000.0);
    a.thickness_mm = 300.0;
    a.arc_edge = ArcEdge::k_rounded;  // ignored on a closed ring
    StructureMesh const mesh = buildStructureMesh(mapWith({a}), k_segs);
    std::size_t const quads = 4u * k_segs;  // inner + outer shell, two end rings
    EXPECT_EQ(mesh.vertices.size(), quads * 4u);
    EXPECT_EQ(mesh.indices.size(), quads * 6u);
    expectConsistentWindingAndUnitNormals(mesh);
}

TEST(StructureMeshTest, RoundedEdgeReplacesEachCutWithLipQuads) {
    constexpr int k_segs = 12;
    StructurePrimitive a = arcPrim(4000.0, 1.5, 6000.0);
    StructureMesh const straight = buildStructureMesh(mapWith({a}), k_segs);
    a.arc_edge = ArcEdge::k_rounded;
    StructureMesh const rounded = buildStructureMesh(mapWith({a}), k_segs);

    // Each straight cut (1 quad) becomes k_arc_edge_segments lip quads.
    std::size_t const delta = 2u * (k_arc_edge_segments - 1) * 4u;
    EXPECT_EQ(rounded.vertices.size(), straight.vertices.size() + delta);
    expectConsistentWindingAndUnitNormals(rounded);
}

// The wall extends thickness to the NON-ride side: outward past radius_mm for a
// concave ride, inward for a convex one; the ride surface stays at radius_mm.
TEST(StructureMeshTest, WallExtendsToNonRideSide) {
    StructurePrimitive a = arcPrim(4000.0, 1.5, 6000.0);
    a.thickness_mm = 300.0;

    a.arc_concave = true;
    StructureMesh const concave = buildStructureMesh(mapWith({a}), 8);
    EXPECT_NEAR(minRadialFromAxis(concave), 4000.0, 1e-3);  // ride surface
    EXPECT_NEAR(maxRadialFromAxis(concave), 4300.0, 1e-3);  // outer wall

    a.arc_concave = false;
    StructureMesh const convex = buildStructureMesh(mapWith({a}), 8);
    EXPECT_NEAR(minRadialFromAxis(convex), 3700.0, 1e-3);  // inner wall
    EXPECT_NEAR(maxRadialFromAxis(convex), 4000.0, 1e-3);  // ride surface
}

TEST(StructureMeshTest, YawRotatesBoxNormalsIntoWorld) {
    StructurePrimitive s = box();
    s.yaw_rad = 3.14159265358979323846 / 2.0;  // 90 deg about +z
    StructureMesh const mesh = buildStructureMesh(mapWith({s}));
    // After a +90 deg yaw, a local +x face normal points to world +y. At least
    // one stored normal must be ~ (0, 1, 0).
    bool found = false;
    for (StructureVertex const& v : mesh.vertices) {
        if (v.normal[0] < 1e-3 && v.normal[1] > 0.99 && std::abs(v.normal[2]) < 1e-3) found = true;
    }
    EXPECT_TRUE(found);
    expectConsistentWindingAndUnitNormals(mesh);
}

// --- batches -----------------------------------------------------------------

TEST(StructureMeshTest, BatchesCoverEveryStructureContiguouslyInOrder) {
    StructurePrimitive b1 = box();
    b1.style.fill_color = LayerRgba{1.0f, 0.0f, 0.0f, 1.0f};
    StructurePrimitive arc = arcPrim(4000.0, 1.5, 6000.0);
    arc.style.fill_color = LayerRgba{0.0f, 1.0f, 0.0f, 1.0f};
    StructurePrimitive b2 = box();
    b2.style.fill_color = LayerRgba{0.0f, 0.0f, 1.0f, 1.0f};

    StructureMesh const mesh = buildStructureMesh(mapWith({b1, arc, b2}), 8);
    ASSERT_EQ(mesh.batches.size(), 3u);

    EXPECT_EQ(mesh.batches[0].first_index, 0u);
    EXPECT_EQ(mesh.batches[0].style, b1.style);
    EXPECT_EQ(mesh.batches[1].first_index, mesh.batches[0].index_count);
    EXPECT_EQ(mesh.batches[1].style, arc.style);
    EXPECT_EQ(mesh.batches[2].first_index,
              mesh.batches[0].index_count + mesh.batches[1].index_count);
    EXPECT_EQ(mesh.batches[2].style, b2.style);

    std::uint32_t const total =
        mesh.batches[0].index_count + mesh.batches[1].index_count + mesh.batches[2].index_count;
    EXPECT_EQ(total, mesh.indices.size());
}

TEST(StructureMeshTest, ZeroSweepArcYieldsAnEmptyBatchAtItsPosition) {
    StructurePrimitive b1 = box();
    StructurePrimitive degenerate_arc = arcPrim(4000.0, 0.0, 6000.0);
    StructurePrimitive b2 = box();

    StructureMesh const mesh = buildStructureMesh(mapWith({b1, degenerate_arc, b2}), 8);
    ASSERT_EQ(mesh.batches.size(), 3u);
    EXPECT_GT(mesh.batches[0].index_count, 0u);
    EXPECT_EQ(mesh.batches[1].index_count, 0u);
    EXPECT_EQ(mesh.batches[1].first_index, mesh.batches[0].index_count);
    EXPECT_GT(mesh.batches[2].index_count, 0u);
    EXPECT_EQ(mesh.batches[2].first_index, mesh.batches[1].first_index);
}

// --- determinism and batches ---

StructurePrimitive boxAt(double center_x_mm, double center_y_mm, double center_z_mm,
                         double half_x_mm, double half_y_mm, double half_z_mm) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = center_x_mm;
    s.center_y_mm = center_y_mm;
    s.center_z_mm = center_z_mm;
    s.half_x_mm = half_x_mm;
    s.half_y_mm = half_y_mm;
    s.half_z_mm = half_z_mm;
    return s;
}

StructurePrimitive wedgeAt(double center_x_mm, double center_y_mm, double center_z_mm,
                           double half_x_mm, double half_y_mm, double half_z_mm) {
    StructurePrimitive s =
        boxAt(center_x_mm, center_y_mm, center_z_mm, half_x_mm, half_y_mm, half_z_mm);
    s.kind = StructureKind::k_wedge;
    return s;
}

bool normalNear(std::array<float, 3> const& n, float x, float y, float z) {
    return std::abs(n[0] - x) < 1e-3f && std::abs(n[1] - y) < 1e-3f && std::abs(n[2] - z) < 1e-3f;
}

// Two touching boxes carrying different style.fill_color keep their own batch (and their own
// style) rather than merging into one.
TEST(StructureMeshTest, DifferentStyleStructuresBatchSeparately) {
    StructurePrimitive a = boxAt(-2000.0, 0.0, 0.0, 2000.0, 1000.0, 1500.0);
    a.style.fill_color = LayerRgba{1.0f, 0.0f, 0.0f, 1.0f};
    StructurePrimitive b = boxAt(2000.0, 0.0, 0.0, 2000.0, 1000.0, 1500.0);
    b.style.fill_color = LayerRgba{0.0f, 0.0f, 1.0f, 1.0f};
    StructureMesh const combined = buildStructureMesh(mapWith({a, b}));

    ASSERT_EQ(combined.batches.size(), 2u);
    EXPECT_EQ(combined.batches[0].style, a.style);
    EXPECT_EQ(combined.batches[1].style, b.style);
    EXPECT_NE(combined.batches[0].style, combined.batches[1].style);
}

// Determinism: building the same map twice gives identical vertex/index/batch data.
TEST(StructureMeshTest, BuildingTheSameMapTwiceIsBitIdentical) {
    StructurePrimitive const a = boxAt(-2000.0, 0.0, 0.0, 2000.0, 1000.0, 1500.0);
    StructurePrimitive const b = boxAt(2000.0, 0.0, 0.0, 2000.0, 1000.0, 1500.0);
    StructurePrimitive w = wedgeAt(8000.0, 0.0, 0.0, 1500.0, 1500.0, 800.0);
    w.yaw_rad = 0.7;
    StructurePrimitive const arc = arcPrim(3000.0, 1.2, 4000.0);
    GameMap const map = mapWith({a, b, w, arc});

    StructureMesh const first = buildStructureMesh(map);
    StructureMesh const second = buildStructureMesh(map);

    ASSERT_EQ(first.vertices.size(), second.vertices.size());
    for (std::size_t i = 0; i < first.vertices.size(); ++i) {
        EXPECT_EQ(first.vertices[i].position, second.vertices[i].position) << "vertex " << i;
        EXPECT_EQ(first.vertices[i].normal, second.vertices[i].normal) << "vertex " << i;
        EXPECT_EQ(first.vertices[i].local_position, second.vertices[i].local_position)
            << "vertex " << i;
        EXPECT_EQ(first.vertices[i].smooth_normal, second.vertices[i].smooth_normal)
            << "vertex " << i;
    }
    EXPECT_EQ(first.indices, second.indices);
    ASSERT_EQ(first.batches.size(), second.batches.size());
    for (std::size_t i = 0; i < first.batches.size(); ++i) {
        EXPECT_EQ(first.batches[i].first_index, second.batches[i].first_index);
        EXPECT_EQ(first.batches[i].index_count, second.batches[i].index_count);
        EXPECT_EQ(first.batches[i].style, second.batches[i].style);
    }
}

// --- frustum and sphere ---

constexpr double k_rcx = 1000.0;
constexpr double k_rcy = 2000.0;
constexpr double k_rcz = 3000.0;

StructurePrimitive frustumPrim(double bottom, double top) {
    StructurePrimitive s;
    s.kind = StructureKind::k_frustum;
    s.center_x_mm = k_rcx;
    s.center_y_mm = k_rcy;
    s.center_z_mm = k_rcz;
    s.half_z_mm = 1500.0;
    s.radius_mm = bottom;
    s.top_radius_mm = top;
    s.style.fill_color = LayerRgba{0.9f, 0.9f, 0.8f, 1.0f};
    return s;
}

StructurePrimitive spherePrim() {
    StructurePrimitive s;
    s.kind = StructureKind::k_sphere;
    s.center_x_mm = k_rcx;
    s.center_y_mm = k_rcy;
    s.center_z_mm = k_rcz;
    s.radius_mm = 2500.0;
    s.style.fill_color = LayerRgba{0.1f, 0.2f, 0.9f, 1.0f};
    return s;
}

constexpr double k_surface_tol_mm = 0.05;  // float rounding at a few thousand mm

double rhoOf(StructureVertex const& v) {
    return std::hypot(v.position[0] - k_rcx, v.position[1] - k_rcy);
}

bool onFrustum(StructureVertex const& v, StructurePrimitive const& f) {
    double const z0 = f.center_z_mm - f.half_z_mm;
    double const z1 = f.center_z_mm + f.half_z_mm;
    double const z = v.position[2];
    double const rho = rhoOf(v);
    if (z < z0 - k_surface_tol_mm || z > z1 + k_surface_tol_mm) return false;
    if (std::abs(z - z0) <= k_surface_tol_mm && rho <= f.radius_mm + k_surface_tol_mm) return true;
    if (std::abs(z - z1) <= k_surface_tol_mm && rho <= f.top_radius_mm + k_surface_tol_mm)
        return true;
    double const r = f.radius_mm + (f.top_radius_mm - f.radius_mm) * (z - z0) / (z1 - z0);
    return std::abs(rho - r) <= k_surface_tol_mm;
}

// Convex solids: every facet's outward normal points away from the solid's centre.
void expectOutwardFromCentre(StructureMesh const& mesh, double cz) {
    for (StructureVertex const& v : mesh.vertices) {
        Vec3f const d{v.position[0] - k_rcx, v.position[1] - k_rcy, v.position[2] - cz};
        EXPECT_GT(dotV(toVec3f(v.normal), d), 0.0);
    }
}

TEST(StructureMeshRevolutionTest, FrustumVerticesLieOnTheSurfaceWithOutwardConsistentNormals) {
    for (auto [b, t] : {std::pair{2000.0, 1000.0}, std::pair{1500.0, 1500.0},
                        std::pair{1000.0, 2000.0}, std::pair{2000.0, 0.0}}) {
        StructurePrimitive const f = frustumPrim(b, t);
        StructureMesh const mesh = buildStructureMesh(mapWith({f}), 16);
        for (StructureVertex const& v : mesh.vertices) {
            EXPECT_TRUE(onFrustum(v, f)) << b << "/" << t << " at " << v.position[0] << ","
                                         << v.position[1] << "," << v.position[2];
        }
        expectConsistentWindingAndUnitNormals(mesh);
        expectOutwardFromCentre(mesh, k_rcz);
    }
}

TEST(StructureMeshRevolutionTest, SphereVerticesLieOnTheSurfaceWithOutwardConsistentNormals) {
    StructurePrimitive const s = spherePrim();
    StructureMesh const mesh = buildStructureMesh(mapWith({s}), 16);
    for (StructureVertex const& v : mesh.vertices) {
        double const r =
            std::hypot(v.position[0] - k_rcx, v.position[1] - k_rcy, v.position[2] - k_rcz);
        EXPECT_NEAR(r, s.radius_mm, k_surface_tol_mm);
    }
    expectConsistentWindingAndUnitNormals(mesh);
    expectOutwardFromCentre(mesh, k_rcz);
}

TEST(StructureMeshRevolutionTest, OneBatchPerStructureCarryingItsStyle) {
    StructurePrimitive const f = frustumPrim(2000.0, 1000.0);
    StructurePrimitive const s = spherePrim();
    StructureMesh const mesh = buildStructureMesh(mapWith({f, s}), 16);
    ASSERT_EQ(mesh.batches.size(), 2u);
    EXPECT_EQ(mesh.batches[0].first_index, 0u);
    EXPECT_GT(mesh.batches[0].index_count, 0u);
    EXPECT_EQ(mesh.batches[0].style, f.style);
    EXPECT_EQ(mesh.batches[1].first_index, mesh.batches[0].index_count);
    EXPECT_GT(mesh.batches[1].index_count, 0u);
    EXPECT_EQ(mesh.batches[1].style, s.style);
    EXPECT_EQ(mesh.batches[0].index_count + mesh.batches[1].index_count, mesh.indices.size());
}

bool hasUpCap(StructureMesh const& mesh) {
    return std::any_of(mesh.vertices.begin(), mesh.vertices.end(),
                       [](StructureVertex const& v) { return v.normal[2] > 0.9999f; });
}

TEST(StructureMeshRevolutionTest, ZeroTopRadiusEmitsNoTopCap) {
    EXPECT_TRUE(hasUpCap(buildStructureMesh(mapWith({frustumPrim(2000.0, 1000.0)}), 16)));
    EXPECT_FALSE(hasUpCap(buildStructureMesh(mapWith({frustumPrim(2000.0, 0.0)}), 16)));
}

TEST(StructureMeshRevolutionTest, YawChangesNothing) {
    StructurePrimitive f = frustumPrim(2000.0, 1000.0);
    StructurePrimitive s = spherePrim();
    StructureMesh const a = buildStructureMesh(mapWith({f, s}), 16);
    f.yaw_rad = 0.8;
    s.yaw_rad = -1.3;
    StructureMesh const b = buildStructureMesh(mapWith({f, s}), 16);
    ASSERT_EQ(a.vertices.size(), b.vertices.size());
    ASSERT_EQ(a.indices, b.indices);
    for (std::size_t i = 0; i < a.vertices.size(); ++i) {
        EXPECT_EQ(a.vertices[i].position, b.vertices[i].position) << i;
        EXPECT_EQ(a.vertices[i].normal, b.vertices[i].normal) << i;
    }
}

// --- tapered box ---------------------------------------------------------------

StructurePrimitive taperedBoxAt(double cx, double cy, double cz) {
    StructurePrimitive s = boxAt(cx, cy, cz, 2000.0, 1000.0, 1500.0);
    s.top_inset_neg_x_mm = 300.0;
    s.top_inset_pos_x_mm = 300.0;
    return s;
}

TEST(StructureMeshTaperedBoxTest, SixPlanarFacesOnTheSolidSurfaceFacingOutward) {
    StructurePrimitive s = boxAt(500.0, -700.0, 2000.0, 2000.0, 1000.0, 1500.0);
    s.top_inset_neg_x_mm = 300.0;
    s.top_inset_pos_x_mm = -200.0;
    s.top_inset_neg_y_mm = 100.0;
    s.top_inset_pos_y_mm = 250.0;
    s.yaw_rad = 0.5;
    StructureMesh const mesh = buildStructureMesh(mapWith({s}));
    EXPECT_EQ(mesh.indices.size(), 36u);
    expectConsistentWindingAndUnitNormals(mesh);

    std::vector<std::array<float, 3>> normals;
    for (StructureVertex const& v : mesh.vertices) {
        bool seen = false;
        for (auto const& n : normals) seen = seen || normalNear(v.normal, n[0], n[1], n[2]);
        if (!seen) normals.push_back(v.normal);

        Vec3f const p = toVec3f(v.position);
        Vec3f const c{s.center_x_mm, s.center_y_mm, s.center_z_mm};
        Vec3f const out = sub(p, c);
        EXPECT_GT(dotV(toVec3f(v.normal), out), 0.0) << "normal points away from the centre";
        // On the surface: a hair toward the centre is solid, a hair away is not.
        constexpr double k_f = 1e-3;
        EXPECT_TRUE(
            structureContainsPoint(s, {p.x - out.x * k_f, p.y - out.y * k_f, p.z - out.z * k_f}))
            << p.x << "," << p.y << "," << p.z;
        EXPECT_FALSE(
            structureContainsPoint(s, {p.x + out.x * k_f, p.y + out.y * k_f, p.z + out.z * k_f}))
            << p.x << "," << p.y << "," << p.z;
    }
    EXPECT_EQ(normals.size(), 6u);
}

StructurePrimitive cornerBend(double bend_radius_mm) {
    StructurePrimitive s;
    s.kind = StructureKind::k_bend;
    s.radius_mm = 1000.0;
    s.thickness_mm = 0.0;
    s.arc_concave = true;
    s.sweep_start_rad = 0.0;
    s.sweep_rad = std::numbers::pi / 2.0;
    s.bend_radius_mm = bend_radius_mm;
    s.bend_rad = std::numbers::pi / 2.0;
    return s;
}

// The bendRevolutionSteps Doxygen formula, written out from the header.
int documentedSteps(StructurePrimitive const& b, int arc_segments) {
    double const thickness = std::max(0.0, b.thickness_mm);
    double const r_hi = b.arc_concave ? b.radius_mm + thickness : b.radius_mm;
    int const n = std::max(2, arc_segments);
    bool const closing_bowl = b.bend_radius_mm == 0.0 &&
                              std::abs(b.bend_rad - std::numbers::pi) <= 1e-6 &&
                              std::abs(b.sweep_start_rad) <= 1e-6;
    int const segs = closing_bowl ? (n + 1) / 2 : n;
    double const c = 2.0 * r_hi * std::sin(b.sweep_rad / (2.0 * segs));
    double const reach = b.bend_radius_mm + r_hi;
    int const by_angle = static_cast<int>(std::ceil(b.bend_rad / k_bend_step_rad));
    int const by_arc = static_cast<int>(std::ceil(b.bend_rad * reach / c));
    return std::min(k_bend_max_steps, std::max({2, by_angle, by_arc}));
}

TEST(BendRevolutionStepsTest, ArcLengthRegimeIsTheFewestStepsWithinTheChord) {
    StructurePrimitive const b = cornerBend(3000.0);
    int const r = bendRevolutionSteps(b, k_fixed_segments);
    double const c = 2.0 * b.radius_mm * std::sin(b.sweep_rad / (2.0 * k_fixed_segments));
    double const reach = b.bend_radius_mm + b.radius_mm;
    ASSERT_GT(r, static_cast<int>(std::ceil(b.bend_rad / k_bend_step_rad)));
    ASSERT_LT(r, k_bend_max_steps);
    EXPECT_LE(reach * b.bend_rad / r, c + 1e-9);
    EXPECT_GT(reach * b.bend_rad / (r - 1), c);
}

TEST(BendRevolutionStepsTest, AngleRegimeUsesTheStepAngle) {
    StructurePrimitive const b = cornerBend(1.0);
    int const by_angle = static_cast<int>(std::ceil(b.bend_rad / k_bend_step_rad));
    double const c = 2.0 * b.radius_mm * std::sin(b.sweep_rad / 4.0);
    ASSERT_LT(std::ceil(b.bend_rad * (b.bend_radius_mm + b.radius_mm) / c), by_angle);
    EXPECT_EQ(bendRevolutionSteps(b, 2), by_angle);
}

TEST(BendRevolutionStepsTest, TinyBendGivesTheFloorOfTwo) {
    StructurePrimitive b = cornerBend(1.0);
    b.bend_rad = 1.0e-4;
    EXPECT_EQ(bendRevolutionSteps(b, 2), 2);
}

TEST(BendRevolutionStepsTest, HugeBendIsCappedAtMaxSteps) {
    StructurePrimitive const b = cornerBend(1.0e7);
    EXPECT_EQ(bendRevolutionSteps(b), k_bend_max_steps);
}

TEST(BendRevolutionStepsTest, ClosingBowlUsesTheHalvedSegmentCount) {
    StructurePrimitive bowl = cornerBend(0.0);
    bowl.bend_rad = std::numbers::pi;
    for (int const n : {1, 2, 7, 24, 25}) {
        EXPECT_EQ(bendRevolutionSteps(bowl, n), documentedSteps(bowl, n)) << "arc_segments " << n;
    }
    StructurePrimitive corner = cornerBend(1.0e-3);
    corner.bend_rad = std::numbers::pi;
    EXPECT_EQ(bendRevolutionSteps(corner, 25), documentedSteps(corner, 25));
    EXPECT_NE(bendRevolutionSteps(bowl, 25), bendRevolutionSteps(corner, 25));
}

TEST(BendRevolutionStepsTest, AQuarterTurnBowlUsesTheFullSegmentCount) {
    StructurePrimitive const bowl = cornerBend(0.0);
    for (int const n : {1, 2, 7, 24, 25}) {
        EXPECT_EQ(bendRevolutionSteps(bowl, n), documentedSteps(bowl, n)) << "arc_segments " << n;
    }
}

// A hand-placed bowl turning a quarter at one end of a quarter-pipe, its phi = 0 half-plane on
// the pipe's end cross-section: both carry the same shell rim points there, so the join has no
// crack.
TEST(StructureMeshTest, ASingleEndBowlOnAQuarterPipeSharesItsEndRimPoints) {
    double const radius = 6000.0;
    double const thickness = 300.0;
    double const length = 4000.0;
    StructurePrimitive pipe = arcPrim(radius, std::numbers::pi / 2.0, length);
    pipe.thickness_mm = thickness;
    pipe.arc_concave = true;
    pipe.arc_edge = ArcEdge::k_straight;
    pipe.end_joined = true;
    StructurePrimitive bowl = pipe;
    bowl.kind = StructureKind::k_bend;
    bowl.center_y_mm = 0.5 * length;
    bowl.length_mm = 0.0;
    bowl.bend_radius_mm = 0.0;
    bowl.bend_rad = std::numbers::pi / 2.0;
    bowl.end_joined = false;
    bowl.start_joined = true;
    for (std::optional<int> const segments :
         {std::optional<int>{}, std::optional<int>{k_fixed_segments}}) {
        StructureMesh const mesh = buildStructureMesh(mapWith({pipe, bowl}), segments);
        ASSERT_EQ(mesh.batches.size(), 2u);

        double const tol = 0.5;
        auto const rim_points = [&](StructureBatch const& batch) {
            std::vector<Vec3f> out;
            for (std::uint32_t i = batch.first_index; i < batch.first_index + batch.index_count;
                 ++i) {
                Vec3f const p = toVec3f(mesh.vertices[mesh.indices[i]].position);
                if (std::abs(p.y - 0.5 * length) > tol) continue;
                double const r = std::hypot(p.x, p.z);
                if (std::abs(r - radius) > tol && std::abs(r - (radius + thickness)) > tol)
                    continue;
                out.push_back(p);
            }
            return out;
        };
        std::vector<Vec3f> const pipe_rim = rim_points(mesh.batches[0]);
        std::vector<Vec3f> const bowl_rim = rim_points(mesh.batches[1]);
        ASSERT_FALSE(pipe_rim.empty());
        ASSERT_FALSE(bowl_rim.empty());
        auto const covered = [&](std::vector<Vec3f> const& from, std::vector<Vec3f> const& in) {
            for (Vec3f const& p : from) {
                bool const hit = std::ranges::any_of(in, [&](Vec3f const& q) {
                    return std::abs(p.x - q.x) <= tol && std::abs(p.y - q.y) <= tol &&
                           std::abs(p.z - q.z) <= tol;
                });
                if (!hit) return false;
            }
            return true;
        };
        EXPECT_TRUE(covered(pipe_rim, bowl_rim))
            << "a pipe rim point the bowl lacks, segments " << segments.value_or(0);
        EXPECT_TRUE(covered(bowl_rim, pipe_rim))
            << "a bowl rim point the pipe lacks, segments " << segments.value_or(0);
    }
}

TEST(BendRevolutionStepsTest, ConcaveWallWidensOuterRadiusAndNegativeWallCountsAsZero) {
    StructurePrimitive walled = cornerBend(3000.0);
    walled.thickness_mm = 600.0;
    StructurePrimitive bare = walled;
    bare.thickness_mm = 0.0;
    StructurePrimitive negative = walled;
    negative.thickness_mm = -200.0;
    StructurePrimitive convex = walled;
    convex.arc_concave = false;
    EXPECT_EQ(bendRevolutionSteps(walled, k_fixed_segments),
              documentedSteps(walled, k_fixed_segments));
    EXPECT_EQ(bendRevolutionSteps(bare, k_fixed_segments), documentedSteps(bare, k_fixed_segments));
    EXPECT_NE(bendRevolutionSteps(walled, k_fixed_segments),
              bendRevolutionSteps(bare, k_fixed_segments));
    EXPECT_EQ(bendRevolutionSteps(negative, k_fixed_segments),
              bendRevolutionSteps(bare, k_fixed_segments));
    EXPECT_EQ(bendRevolutionSteps(convex, k_fixed_segments),
              bendRevolutionSteps(bare, k_fixed_segments));
}

TEST(BendRevolutionStepsTest, LargerBendRadiusNeverGivesFewerSteps) {
    int previous = 0;
    for (double radius = 0.0; radius <= 200000.0; radius = radius * 1.5 + 50.0) {
        int const steps = bendRevolutionSteps(cornerBend(radius));
        EXPECT_GE(steps, previous) << "bend_radius_mm " << radius;
        previous = steps;
    }
}

TEST(BendRevolutionStepsTest, MeshIndicesPerRevolutionStepDoNotDependOnBendRadius) {
    StructurePrimitive tight = cornerBend(1500.0);
    tight.start_joined = true;
    tight.end_joined = true;
    StructurePrimitive wide = tight;
    wide.bend_radius_mm = 12000.0;
    int const tight_steps = bendRevolutionSteps(tight);
    int const wide_steps = bendRevolutionSteps(wide);
    ASSERT_NE(tight_steps, wide_steps);
    StructureMesh const a = buildStructureMesh(mapWith({tight}));
    StructureMesh const b = buildStructureMesh(mapWith({wide}));
    ASSERT_FALSE(a.batches.empty());
    ASSERT_FALSE(b.batches.empty());
    EXPECT_EQ(a.batches[0].index_count % tight_steps, 0u);
    EXPECT_EQ(b.batches[0].index_count % wide_steps, 0u);
    EXPECT_EQ(a.batches[0].index_count / tight_steps, b.batches[0].index_count / wide_steps);
}

// --- structureArcSegments --------------------------------------------------------

constexpr double k_rel = 1e-6;  // one part in 10^6 inside the documented bounds

bool turnHolds(int n, double sweep) { return sweep / n <= k_structure_turn_rad * (1.0 + k_rel); }
bool gapHolds(int n, double radius, double sweep) {
    return radius * (1.0 - std::cos(sweep / (2.0 * n))) <= k_structure_gap_mm * (1.0 + k_rel);
}

// The documented properties of one result: even, in range, both bounds below the cap, and the
// fewest such (the formula's ceil): two segments fewer would break a bound.
void expectRuleCount(double radius, double sweep) {
    int const n = structureArcSegments(radius, sweep);
    EXPECT_EQ(n % 2, 0) << radius << " / " << sweep;
    EXPECT_GE(n, 2) << radius << " / " << sweep;
    EXPECT_LE(n, k_structure_max_segments) << radius << " / " << sweep;
    if (n < k_structure_max_segments) {
        EXPECT_TRUE(turnHolds(n, sweep)) << radius << " / " << sweep << " n " << n;
        EXPECT_TRUE(gapHolds(n, radius, sweep)) << radius << " / " << sweep << " n " << n;
    }
    if (n > 2) {
        EXPECT_FALSE(turnHolds(n - 2, sweep) && gapHolds(n - 2, radius, sweep))
            << radius << " / " << sweep << " n " << n;
    }
}

TEST(StructureArcSegmentsTest, NonPositiveOrNonFiniteInputGivesTwo) {
    double const nan = std::numeric_limits<double>::quiet_NaN();
    double const inf = std::numeric_limits<double>::infinity();
    for (double bad : {0.0, -1.0, -5000.0, nan, inf, -inf}) {
        EXPECT_EQ(structureArcSegments(bad, std::numbers::pi), 2) << "radius " << bad;
        EXPECT_EQ(structureArcSegments(4000.0, bad), 2) << "sweep " << bad;
    }
}

TEST(StructureArcSegmentsTest, AtOrBelowTheGapRadiusOnlyTheTurnBoundRules) {
    for (double radius : {1.0, 5.0, k_structure_gap_mm}) {
        for (double sweep : {std::numbers::pi / 2.0, std::numbers::pi, 2.0 * std::numbers::pi}) {
            expectRuleCount(radius, sweep);
            // The turn bound alone: the same count as a radius the turn bound rules.
            EXPECT_EQ(structureArcSegments(radius, sweep), structureArcSegments(500.0, sweep))
                << radius << " / " << sweep;
        }
    }
}

TEST(StructureArcSegmentsTest, SmallRadiusIsRuledByTheTurnBound) {
    for (double sweep : {std::numbers::pi / 2.0, std::numbers::pi, 2.0 * std::numbers::pi}) {
        int const n = structureArcSegments(500.0, sweep);
        expectRuleCount(500.0, sweep);
        ASSERT_GT(n, 2);
        EXPECT_FALSE(turnHolds(n - 2, sweep));
    }
}

TEST(StructureArcSegmentsTest, LargeRadiusIsRuledByTheGapBound) {
    for (double sweep : {std::numbers::pi / 2.0, std::numbers::pi}) {
        int const n = structureArcSegments(60000.0, sweep);
        ASSERT_LT(n, k_structure_max_segments);
        expectRuleCount(60000.0, sweep);
        EXPECT_FALSE(gapHolds(n - 2, 60000.0, sweep));
        EXPECT_GT(n, structureArcSegments(500.0, sweep));
    }
}

TEST(StructureArcSegmentsTest, HugeRadiusOrSweepIsCapped) {
    EXPECT_EQ(structureArcSegments(1.0e9, 2.0 * std::numbers::pi), k_structure_max_segments);
    EXPECT_EQ(structureArcSegments(500.0, 1000.0), k_structure_max_segments);
    EXPECT_EQ(structureArcSegments(1.0e12, 1000.0), k_structure_max_segments);
}

TEST(StructureArcSegmentsTest, QuarterHalfAndFullCircleSweepsKeepTheBounds) {
    for (double radius : {300.0, 2500.0, 6000.0, 20000.0}) {
        int const quarter = structureArcSegments(radius, std::numbers::pi / 2.0);
        int const half = structureArcSegments(radius, std::numbers::pi);
        int const full = structureArcSegments(radius, 2.0 * std::numbers::pi);
        EXPECT_LE(quarter, half) << radius;
        EXPECT_LE(half, full) << radius;
        for (double sweep : {std::numbers::pi / 2.0, std::numbers::pi, 2.0 * std::numbers::pi}) {
            expectRuleCount(radius, sweep);
        }
    }
}

TEST(StructureArcSegmentsTest, NeverFallsWhenRadiusOrSweepGrows) {
    for (double sweep : {0.05, 0.7, std::numbers::pi, 2.0 * std::numbers::pi, 9.0}) {
        int previous = 0;
        for (double radius = 0.5; radius < 1.0e8; radius = radius * 1.17 + 0.3) {
            int const n = structureArcSegments(radius, sweep);
            EXPECT_GE(n, previous) << "radius " << radius << " sweep " << sweep;
            previous = n;
            expectRuleCount(radius, sweep);
        }
    }
    for (double radius : {3.0, 400.0, 4000.0, 90000.0}) {
        int previous = 0;
        for (double sweep = 0.001; sweep < 40.0; sweep = sweep * 1.13 + 0.002) {
            int const n = structureArcSegments(radius, sweep);
            EXPECT_GE(n, previous) << "radius " << radius << " sweep " << sweep;
            previous = n;
        }
    }
}

// --- buildStructureMesh rule mode ------------------------------------------------

// The outer shell's radius as bendRevolutionSteps defines it.
double rHi(StructurePrimitive const& s) {
    return s.arc_concave ? s.radius_mm + std::max(0.0, s.thickness_mm) : s.radius_mm;
}

void expectSameMesh(StructureMesh const& a, StructureMesh const& b) {
    ASSERT_EQ(a.vertices.size(), b.vertices.size());
    EXPECT_EQ(a.indices, b.indices);
    for (std::size_t i = 0; i < a.vertices.size(); ++i) {
        EXPECT_EQ(a.vertices[i].position, b.vertices[i].position) << "vertex " << i;
        EXPECT_EQ(a.vertices[i].normal, b.vertices[i].normal) << "vertex " << i;
    }
}

// Every curved facet of a single shell of radius r about an axis: its plane lies at distance d
// from the axis, so its chord gap is r - d and its turn 2 acos(d / r). `axis_y` picks the y axis
// through `centre`, else the z axis through it; faces whose normal has a component along the axis
// (caps, end faces) are skipped.
void expectFacetsWithinBounds(StructureMesh const& mesh, double r, Vec3f centre, bool axis_y) {
    double const tol_mm = 1e-5 * r + 0.01;
    int facets = 0;
    for (std::size_t t = 0; t < mesh.indices.size(); t += 3) {
        StructureVertex const& v = mesh.vertices[mesh.indices[t]];
        Vec3f const n = toVec3f(v.normal);
        if (std::abs(axis_y ? n.y : n.z) > 1e-3) continue;
        Vec3f p = sub(toVec3f(v.position), centre);
        if (axis_y) {
            p.y = 0.0;
        } else {
            p.z = 0.0;
        }
        double const d = std::abs(dotV(n, p));
        ++facets;
        EXPECT_LE(r - d, k_structure_gap_mm * (1.0 + k_rel) + tol_mm) << "triangle " << t / 3;
        EXPECT_GE(d, r * std::cos(k_structure_turn_rad * (1.0 + k_rel) / 2.0) - tol_mm)
            << "triangle " << t / 3;
    }
    EXPECT_GT(facets, 0);
}

TEST(StructureMeshRuleTest, ArcFacetsKeepTheTurnAndGapBounds) {
    for (double radius : {800.0, 4000.0, 60000.0}) {
        StructurePrimitive a = arcPrim(radius, std::numbers::pi, 8000.0);
        a.thickness_mm = 0.0;
        expectFacetsWithinBounds(buildStructureMesh(mapWith({a})), radius, {}, true);
    }
}

TEST(StructureMeshRuleTest, CylinderFacetsKeepTheTurnAndGapBounds) {
    for (double radius : {800.0, 2500.0, 60000.0}) {
        StructurePrimitive const f = frustumPrim(radius, radius);
        expectFacetsWithinBounds(buildStructureMesh(mapWith({f})), radius, {k_rcx, k_rcy, k_rcz},
                                 false);
    }
}

TEST(StructureMeshRuleTest, ArcUsesTheRuleCountOfItsOuterShell) {
    for (bool concave : {true, false}) {
        StructurePrimitive a = arcPrim(4000.0, 2.0, 6000.0);
        a.thickness_mm = 900.0;
        a.arc_concave = concave;
        int const n = structureArcSegments(rHi(a), 2.0);
        expectSameMesh(buildStructureMesh(mapWith({a})), buildStructureMesh(mapWith({a}), n));
    }
    StructurePrimitive const ring = arcPrim(3000.0, 2.0 * std::numbers::pi + 0.5, 6000.0);
    int const n = structureArcSegments(rHi(ring), 2.0 * std::numbers::pi);
    expectSameMesh(buildStructureMesh(mapWith({ring})), buildStructureMesh(mapWith({ring}), n));
}

TEST(StructureMeshRuleTest, FrustumUsesTheRuleCountOfItsWiderRim) {
    for (auto [b, t] :
         {std::pair{2000.0, 1000.0}, std::pair{900.0, 30000.0}, std::pair{2000.0, 0.0}}) {
        StructurePrimitive const f = frustumPrim(b, t);
        int const n = structureArcSegments(std::max(b, t), 2.0 * std::numbers::pi);
        expectSameMesh(buildStructureMesh(mapWith({f})), buildStructureMesh(mapWith({f}), n));
    }
}

TEST(StructureMeshRuleTest, CornerAndBowlUseTheirRuleCounts) {
    StructurePrimitive corner = cornerBend(3000.0);
    corner.thickness_mm = 400.0;
    int const corner_n = structureArcSegments(rHi(corner), corner.sweep_rad);
    expectSameMesh(buildStructureMesh(mapWith({corner})),
                   buildStructureMesh(mapWith({corner}), corner_n));

    StructurePrimitive bowl = cornerBend(0.0);
    bowl.thickness_mm = 400.0;
    bowl.bend_rad = std::numbers::pi;
    // An even arc count n gives a bowl (n + 1) / 2 == n / 2 sections, the rule's bowl count.
    int const bowl_n = structureArcSegments(rHi(bowl), 2.0 * bowl.sweep_rad);
    expectSameMesh(buildStructureMesh(mapWith({bowl})),
                   buildStructureMesh(mapWith({bowl}), bowl_n));
}

TEST(StructureMeshRuleTest, AnArcAndACornerOfEqualCrossSectionShareTheirCount) {
    StructurePrimitive a = arcPrim(2500.0, 1.7, 9000.0);
    a.thickness_mm = 300.0;
    a.arc_concave = true;
    StructurePrimitive c = cornerBend(7000.0);
    c.radius_mm = a.radius_mm;
    c.sweep_rad = a.sweep_rad;
    c.thickness_mm = a.thickness_mm;
    c.arc_concave = a.arc_concave;
    int const n = structureArcSegments(rHi(a), a.sweep_rad);
    // Each built in rule mode is the mesh built with the one count n.
    expectSameMesh(buildStructureMesh(mapWith({a})), buildStructureMesh(mapWith({a}), n));
    expectSameMesh(buildStructureMesh(mapWith({c})), buildStructureMesh(mapWith({c}), n));
}

TEST(StructureMeshRuleTest, EqualCrossSectionsGiveEqualCountsWhateverTheRest) {
    StructurePrimitive a = arcPrim(2500.0, 1.7, 3000.0);
    a.thickness_mm = 300.0;
    StructurePrimitive b = a;
    b.length_mm = 15000.0;
    b.center_x_mm = 40000.0;
    b.center_z_mm = 9000.0;
    b.yaw_rad = 1.1;
    StructureMesh const mesh = buildStructureMesh(mapWith({a, b}));
    ASSERT_EQ(mesh.batches.size(), 2u);
    EXPECT_GT(mesh.batches[0].index_count, 0u);
    EXPECT_EQ(mesh.batches[0].index_count, mesh.batches[1].index_count);
}

TEST(StructureMeshRuleTest, TwoCornersOfEqualCrossSectionGetEqualCounts) {
    StructurePrimitive a = cornerBend(3000.0);
    a.thickness_mm = 300.0;
    a.start_joined = a.end_joined = true;
    StructurePrimitive b = a;
    b.bend_radius_mm = 3500.0;  // another bend radius and place
    b.center_x_mm = 50000.0;
    b.yaw_rad = 0.9;
    // The section count is what each is built with, so each equals its build at the one count.
    int const n = structureArcSegments(rHi(a), a.sweep_rad);
    expectSameMesh(buildStructureMesh(mapWith({a})), buildStructureMesh(mapWith({a}), n));
    expectSameMesh(buildStructureMesh(mapWith({b})), buildStructureMesh(mapWith({b}), n));
}

// An arc swept past 2 pi keeps the full-circle count over its whole sweep, so its facets turn
// more than k_structure_turn_rad.
TEST(StructureMeshRuleTest, AnArcSweptPastAFullTurnSpreadsItsCountAndTurnsMore) {
    StructurePrimitive a = arcPrim(800.0, 2.0 * std::numbers::pi + 2.0, 6000.0);
    a.thickness_mm = 0.0;
    StructureMesh const mesh = buildStructureMesh(mapWith({a}));
    expectSameMesh(mesh, buildStructureMesh(mapWith({a}),
                                            structureArcSegments(800.0, 2.0 * std::numbers::pi)));
    double max_turn = 0.0;
    for (std::size_t t = 0; t < mesh.indices.size(); t += 3) {
        StructureVertex const& v = mesh.vertices[mesh.indices[t]];
        Vec3f const n = toVec3f(v.normal);
        if (std::abs(n.y) > 1e-3) continue;
        Vec3f p = toVec3f(v.position);
        p.y = 0.0;
        double const d = std::min(1.0, std::abs(dotV(n, p)) / a.radius_mm);
        max_turn = std::max(max_turn, 2.0 * std::acos(d));
    }
    EXPECT_GT(max_turn, k_structure_turn_rad * 1.01);
}

// Distinct values, more than `tol` apart.
std::vector<double> clusters(std::vector<double> values, double tol) {
    std::sort(values.begin(), values.end());
    std::vector<double> out;
    for (double v : values) {
        if (out.empty() || v - out.back() > tol) out.push_back(v);
    }
    return out;
}

struct SphereGrid {
    int longitudes = 0;
    int bands = 0;
};

// Longitudes: distinct vertex angles on the equator; bands: distinct vertex heights less one.
SphereGrid sphereGridOf(StructureMesh const& mesh) {
    std::vector<double> zs;
    std::vector<double> equator_angles;
    for (StructureVertex const& v : mesh.vertices) {
        zs.push_back(v.position[2]);
        if (std::abs(v.position[2] - k_rcz) <= k_surface_tol_mm) {
            equator_angles.push_back(std::atan2(v.position[1] - k_rcy, v.position[0] - k_rcx));
        }
    }
    std::vector<double> angles = clusters(equator_angles, 1e-4);
    if (angles.size() > 1 && angles.back() - angles.front() > 2.0 * std::numbers::pi - 1e-4) {
        angles.pop_back();  // -pi and +pi are one longitude
    }
    return {static_cast<int>(angles.size()), static_cast<int>(clusters(zs, 0.5).size()) - 1};
}

TEST(StructureMeshRuleTest, SphereHasHalfAsManyBandsAsLongitudes) {
    for (double radius : {300.0, 2500.0, 40000.0}) {
        StructurePrimitive s = spherePrim();
        s.radius_mm = radius;
        StructureMesh const mesh = buildStructureMesh(mapWith({s}));
        SphereGrid const g = sphereGridOf(mesh);
        int const n = structureArcSegments(radius, 2.0 * std::numbers::pi);
        EXPECT_EQ(g.longitudes % 4, 0) << radius;
        EXPECT_GE(g.longitudes, n) << radius;
        EXPECT_LT(g.longitudes, n + 4) << radius;
        EXPECT_EQ(2 * g.bands, g.longitudes) << radius;
        expectConsistentWindingAndUnitNormals(mesh);
    }
}

TEST(StructureMeshOverrideTest, SphereWithACountHasTheFixedBandCount) {
    StructureMesh const mesh = buildStructureMesh(mapWith({spherePrim()}), 16);
    SphereGrid const g = sphereGridOf(mesh);
    EXPECT_EQ(g.longitudes, 16);
    EXPECT_EQ(g.bands, k_structure_fixed_sphere_rings);
}

TEST(BendRevolutionStepsTest, NulloptIsTheStepCountOfTheBendsRuleCount) {
    for (double bend_radius : {500.0, 3000.0, 40000.0}) {
        for (double thickness : {0.0, 600.0}) {
            for (bool concave : {true, false}) {
                StructurePrimitive b = cornerBend(bend_radius);
                b.thickness_mm = thickness;
                b.arc_concave = concave;
                int const n =
                    structureArcSegments(rHi(b), std::min(b.sweep_rad, 2.0 * std::numbers::pi));
                EXPECT_EQ(bendRevolutionSteps(b), bendRevolutionSteps(b, n))
                    << bend_radius << " " << thickness << " " << concave;
            }
        }
    }
    for (double sweep : {0.6, std::numbers::pi / 2.0}) {
        StructurePrimitive bowl = cornerBend(0.0);
        bowl.sweep_rad = sweep;
        bowl.bend_rad = std::numbers::pi;
        bowl.thickness_mm = 300.0;
        // An even arc count n gives a bowl (n + 1) / 2 == n / 2 sections, the rule's bowl count.
        int const n =
            structureArcSegments(rHi(bowl), std::min(2.0 * sweep, 2.0 * std::numbers::pi));
        EXPECT_EQ(bendRevolutionSteps(bowl), bendRevolutionSteps(bowl, n)) << sweep;
    }
}

// --- shipped maps ----------------------------------------------------------------

TEST(StructureMeshShippedMapsTest, EveryShippedMapBuildsInRuleModeWithOneBatchPerStructure) {
    int maps = 0;
    for (auto const& entry : std::filesystem::directory_iterator("maps")) {
        if (entry.path().extension() != ".ubdmap") continue;
        std::string const path = entry.path().string();
        GameMap const map = loadMap(path);
        StructureMesh const mesh = buildStructureMesh(map);
        ++maps;
        ASSERT_EQ(mesh.batches.size(), map.structures.size()) << path;
        std::uint32_t next = 0;
        for (std::size_t i = 0; i < mesh.batches.size(); ++i) {
            EXPECT_EQ(mesh.batches[i].first_index, next) << path << " structure " << i;
            EXPECT_EQ(mesh.batches[i].index_count % 3, 0u) << path << " structure " << i;
            EXPECT_EQ(mesh.batches[i].style, map.structures[i].style) << path << " structure " << i;
            next += mesh.batches[i].index_count;
        }
        EXPECT_EQ(next, mesh.indices.size()) << path;
        for (std::uint32_t idx : mesh.indices) {
            ASSERT_LT(idx, mesh.vertices.size()) << path;
        }
    }
    EXPECT_GT(maps, 0);
}

}  // namespace
}  // namespace unbound::render3d
