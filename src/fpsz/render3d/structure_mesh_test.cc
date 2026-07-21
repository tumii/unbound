#include "src/fpsz/render3d/structure_mesh.hpp"

#include <cmath>
#include <cstddef>
#include <vector>

#include "gtest/gtest.h"
#include "src/fpsz/world/map_data.hpp"
#include "src/fpsz/world/structure_primitive.hpp"

namespace fpsz::render3d {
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

TEST(StructureMeshTest, ArcTessellatesIntoSegmentQuads) {
    StructurePrimitive a;
    a.kind = StructureKind::k_arc;
    a.radius_mm = 4000.0;
    a.sweep_rad = 3.14159265358979323846;  // half-pipe
    a.length_mm = 8000.0;
    constexpr int k_segs = 12;
    StructureMesh const mesh = buildStructureMesh(mapWith({a}), k_segs);
    EXPECT_EQ(mesh.vertices.size(), static_cast<std::size_t>(k_segs) * 4u);
    EXPECT_EQ(mesh.indices.size(), static_cast<std::size_t>(k_segs) * 6u);
    expectConsistentWindingAndUnitNormals(mesh);
}

TEST(StructureMeshTest, ConvexArcFlipsNormalRelativeToConcave) {
    StructurePrimitive a;
    a.kind = StructureKind::k_arc;
    a.radius_mm = 4000.0;
    a.sweep_rad = 1.5;
    a.length_mm = 6000.0;
    a.arc_concave = true;
    StructureMesh const concave = buildStructureMesh(mapWith({a}), 8);
    a.arc_concave = false;
    StructureMesh const convex = buildStructureMesh(mapWith({a}), 8);

    ASSERT_EQ(concave.vertices.size(), convex.vertices.size());
    // The first quad's stored normal must point opposite between the two.
    Vec3f const cn = toVec3f(concave.vertices[0].normal);
    Vec3f const vn = toVec3f(convex.vertices[0].normal);
    EXPECT_LT(dotV(cn, vn), 0.0);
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
}  // namespace fpsz::render3d
