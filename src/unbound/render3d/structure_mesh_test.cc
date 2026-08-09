#include "src/unbound/render3d/structure_mesh.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_primitive.hpp"

namespace unbound::render3d {
namespace {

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
    for (TerrainVertex const& v : mesh.vertices) {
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
    for (TerrainVertex const& v : mesh.vertices) {
        best = std::max(best, std::hypot(static_cast<double>(v.position[0]),
                                         static_cast<double>(v.position[2])));
    }
    return best;
}
double minRadialFromAxis(StructureMesh const& mesh) {
    double best = 1e30;
    for (TerrainVertex const& v : mesh.vertices) {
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

// A closed pipe (sweep 2*pi) is a ring: two shells only, no annular end faces
// and no edge lips (which would be interior seam artifacts).
TEST(StructureMeshTest, ClosedPipeHasTwoShellsAndNoEndFaces) {
    constexpr int k_segs = 16;
    StructurePrimitive a = arcPrim(3000.0, 2.0 * 3.14159265358979323846, 8000.0);
    a.thickness_mm = 300.0;
    a.arc_edge = ArcEdge::k_rounded;  // ignored on a closed ring
    StructureMesh const mesh = buildStructureMesh(mapWith({a}), k_segs);
    std::size_t const quads = 2u * k_segs;  // inner + outer shell only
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
    for (TerrainVertex const& v : mesh.vertices) {
        if (v.normal[0] < 1e-3 && v.normal[1] > 0.99 && std::abs(v.normal[2]) < 1e-3) found = true;
    }
    EXPECT_TRUE(found);
    expectConsistentWindingAndUnitNormals(mesh);
}

}  // namespace
}  // namespace unbound::render3d
