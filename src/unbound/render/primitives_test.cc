/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/primitives.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"

namespace unbound::render3d {
namespace {

// --- small local vector helpers (mirrors terrain_mesh_test.cc's approach:
// this test stays independent of camera3d.hpp's Vec3). ------------------

struct Vec3d {
    double x = 0.0, y = 0.0, z = 0.0;
};
Vec3d toVec3d(std::array<float, 3> const& a) {
    return {static_cast<double>(a[0]), static_cast<double>(a[1]), static_cast<double>(a[2])};
}
Vec3d sub(Vec3d const& a, Vec3d const& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3d cross(Vec3d const& a, Vec3d const& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double dot(Vec3d const& a, Vec3d const& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
double length(Vec3d const& a) { return std::sqrt(dot(a, a)); }

// Every index is in range and every vertex is referenced by at least one
// triangle -- cheap sanity check shared by all shapes below.
void expectNoOrphansAndInRange(MeshData const& mesh) {
    ASSERT_EQ(mesh.indices.size() % 3, 0u);
    std::vector<bool> referenced(mesh.vertices.size(), false);
    for (std::uint32_t idx : mesh.indices) {
        ASSERT_LT(idx, mesh.vertices.size());
        referenced[idx] = true;
    }
    for (std::size_t i = 0; i < referenced.size(); ++i) {
        EXPECT_TRUE(referenced[i]) << "vertex " << i << " is never referenced by a triangle";
    }
}

// Per-triangle: normals are unit length, and the geometric face normal
// (cross of edges in index order) agrees with the average of the three
// stored vertex normals -- i.e. winding is CCW as seen from outside.
void expectNormalsUnitAndWindingOutward(MeshData const& mesh) {
    for (TerrainVertex const& v : mesh.vertices) {
        EXPECT_NEAR(length(toVec3d(v.normal)), 1.0, 1e-5);
    }
    for (std::size_t t = 0; t < mesh.indices.size(); t += 3) {
        std::uint32_t const i0 = mesh.indices[t];
        std::uint32_t const i1 = mesh.indices[t + 1];
        std::uint32_t const i2 = mesh.indices[t + 2];
        Vec3d const p0 = toVec3d(mesh.vertices[i0].position);
        Vec3d const p1 = toVec3d(mesh.vertices[i1].position);
        Vec3d const p2 = toVec3d(mesh.vertices[i2].position);
        Vec3d const face_normal = cross(sub(p1, p0), sub(p2, p0));

        Vec3d const n0 = toVec3d(mesh.vertices[i0].normal);
        Vec3d const n1 = toVec3d(mesh.vertices[i1].normal);
        Vec3d const n2 = toVec3d(mesh.vertices[i2].normal);
        Vec3d const avg_normal{(n0.x + n1.x + n2.x) / 3.0, (n0.y + n1.y + n2.y) / 3.0,
                               (n0.z + n1.z + n2.z) / 3.0};

        EXPECT_GT(dot(face_normal, avg_normal), 0.0) << "triangle=" << (t / 3);
    }
}

// --- Capsule -----------------------------------------------------------

TEST(BuildCapsuleTest, VertexAndIndexCountsMatchClosedForm) {
    constexpr int k_rings = 4;
    constexpr int k_segments = 10;
    MeshData const mesh = buildCapsule(500.0f, 1200.0f, k_rings, k_segments);

    EXPECT_EQ(mesh.vertices.size(), static_cast<std::size_t>(2 * (k_rings * k_segments + 1)));
    EXPECT_EQ(mesh.indices.size(), static_cast<std::size_t>(12 * k_rings * k_segments));
}

TEST(BuildCapsuleTest, PolesAtHalfHeightPlusRadius) {
    constexpr float k_radius = 500.0f;
    constexpr float k_height = 1200.0f;
    MeshData const mesh = buildCapsule(k_radius, k_height, 5, 8);

    double const expected_pole_z = k_height / 2.0 + k_radius;
    // Vertex 0 is the top pole, pushed first by buildCapsule.
    EXPECT_NEAR(mesh.vertices.front().position[0], 0.0, 1e-4);
    EXPECT_NEAR(mesh.vertices.front().position[1], 0.0, 1e-4);
    EXPECT_NEAR(mesh.vertices.front().position[2], expected_pole_z, 1e-3);

    // The bottom pole is the first vertex of the second cap's block:
    // 1 (top pole) + rings*segments (top ring vertices).
    std::size_t const bottom_pole_idx = 1 + static_cast<std::size_t>(5) * 8;
    TerrainVertex const& bottom_pole = mesh.vertices[bottom_pole_idx];
    EXPECT_NEAR(bottom_pole.position[0], 0.0, 1e-4);
    EXPECT_NEAR(bottom_pole.position[1], 0.0, 1e-4);
    EXPECT_NEAR(bottom_pole.position[2], -expected_pole_z, 1e-3);
}

TEST(BuildCapsuleTest, CylinderSectionVerticesAtExactRadiusFromAxis) {
    constexpr float k_radius = 500.0f;
    constexpr float k_height = 1200.0f;
    MeshData const mesh = buildCapsule(k_radius, k_height, 5, 8);

    double const half_h = k_height / 2.0;
    int checked = 0;
    for (TerrainVertex const& v : mesh.vertices) {
        // A "cylinder section" vertex is one at z == +-half_h (the shared
        // cap-equator / cylinder-rim ring).
        if (std::abs(v.position[2] - half_h) < 1e-3 || std::abs(v.position[2] + half_h) < 1e-3) {
            double const horiz = std::sqrt(static_cast<double>(v.position[0]) * v.position[0] +
                                           static_cast<double>(v.position[1]) * v.position[1]);
            EXPECT_NEAR(horiz, k_radius, 1e-3);
            ++checked;
        }
    }
    EXPECT_EQ(checked, 2 * 8);  // both rims, `segments` vertices each
}

TEST(BuildCapsuleTest, NormalsUnitLengthAndOutward) {
    MeshData const mesh = buildCapsule(500.0f, 1200.0f, 5, 8);
    expectNormalsUnitAndWindingOutward(mesh);

    // Outward: dot(normal, vertex_pos - nearest cap-center-or-axis-point) > 0.
    double const half_h = 1200.0f / 2.0;
    for (TerrainVertex const& v : mesh.vertices) {
        Vec3d const p = toVec3d(v.position);
        Vec3d const n = toVec3d(v.normal);
        Vec3d nearest;
        if (p.z > half_h) {
            nearest = {0.0, 0.0, half_h};  // top cap center
        } else if (p.z < -half_h) {
            nearest = {0.0, 0.0, -half_h};  // bottom cap center
        } else {
            nearest = {0.0, 0.0, p.z};  // nearest point on the z axis
        }
        EXPECT_GT(dot(n, sub(p, nearest)), 0.0);
    }
}

TEST(BuildCapsuleTest, WindingIsCounterClockwiseFromOutside) {
    MeshData const mesh = buildCapsule(500.0f, 1200.0f, 5, 8);
    expectNormalsUnitAndWindingOutward(mesh);
}

TEST(BuildCapsuleTest, NoOrphanOrOutOfRangeIndices) {
    MeshData const mesh = buildCapsule(500.0f, 1200.0f, 5, 8);
    expectNoOrphansAndInRange(mesh);
}

TEST(BuildCapsuleTest, InvalidParamsReturnEmptyMesh) {
    EXPECT_TRUE(buildCapsule(0.0f, 1000.0f, 4, 8).vertices.empty());
    EXPECT_TRUE(buildCapsule(-1.0f, 1000.0f, 4, 8).vertices.empty());
    EXPECT_TRUE(buildCapsule(500.0f, 1000.0f, 0, 8).vertices.empty());
    EXPECT_TRUE(buildCapsule(500.0f, 1000.0f, 4, 2).vertices.empty());
}

TEST(BuildCapsuleTest, ZeroHeightDegeneratesToSphereLikeShapeWithoutCrashing) {
    MeshData const mesh = buildCapsule(500.0f, 0.0f, 4, 8);
    expectNoOrphansAndInRange(mesh);
    expectNormalsUnitAndWindingOutward(mesh);
}

// --- UV sphere -----------------------------------------------------------

TEST(BuildUvSphereTest, VertexAndIndexCountsMatchClosedForm) {
    constexpr int k_rings = 6;
    constexpr int k_segments = 12;
    MeshData const mesh = buildUvSphere(750.0f, k_rings, k_segments);

    EXPECT_EQ(mesh.vertices.size(), static_cast<std::size_t>((k_rings - 1) * k_segments + 2));
    EXPECT_EQ(mesh.indices.size(), static_cast<std::size_t>(6 * k_segments * (k_rings - 1)));
}

TEST(BuildUvSphereTest, PolesAtPlusMinusRadius) {
    constexpr float k_radius = 750.0f;
    MeshData const mesh = buildUvSphere(k_radius, 6, 12);

    // North pole is vertex 0, south pole is the last vertex pushed.
    EXPECT_NEAR(mesh.vertices.front().position[0], 0.0, 1e-4);
    EXPECT_NEAR(mesh.vertices.front().position[1], 0.0, 1e-4);
    EXPECT_NEAR(mesh.vertices.front().position[2], k_radius, 1e-3);

    EXPECT_NEAR(mesh.vertices.back().position[0], 0.0, 1e-4);
    EXPECT_NEAR(mesh.vertices.back().position[1], 0.0, 1e-4);
    EXPECT_NEAR(mesh.vertices.back().position[2], -k_radius, 1e-3);
}

TEST(BuildUvSphereTest, AllVertexPositionsAtExactRadius) {
    constexpr float k_radius = 750.0f;
    MeshData const mesh = buildUvSphere(k_radius, 6, 12);
    for (TerrainVertex const& v : mesh.vertices) {
        Vec3d const p = toVec3d(v.position);
        EXPECT_NEAR(length(p), k_radius, 1e-2);
    }
}

TEST(BuildUvSphereTest, NormalsUnitLengthOutwardAndWindingCorrect) {
    MeshData const mesh = buildUvSphere(750.0f, 6, 12);
    expectNormalsUnitAndWindingOutward(mesh);

    for (TerrainVertex const& v : mesh.vertices) {
        Vec3d const p = toVec3d(v.position);
        Vec3d const n = toVec3d(v.normal);
        EXPECT_GT(dot(n, p), 0.0);  // outward from the origin-centered sphere
    }
}

TEST(BuildUvSphereTest, NoOrphanOrOutOfRangeIndices) {
    MeshData const mesh = buildUvSphere(750.0f, 6, 12);
    expectNoOrphansAndInRange(mesh);
}

TEST(BuildUvSphereTest, MinimalTwoRingsProducesTwoFansOnlyMesh) {
    // rings=2 => no middle bands, just north-pole and south-pole fans onto
    // the single equator ring.
    MeshData const mesh = buildUvSphere(100.0f, 2, 6);
    EXPECT_EQ(mesh.vertices.size(), 6u + 2u);
    EXPECT_EQ(mesh.indices.size(), 2u * 6u * 3u);
    expectNoOrphansAndInRange(mesh);
    expectNormalsUnitAndWindingOutward(mesh);
}

TEST(BuildUvSphereTest, InvalidParamsReturnEmptyMesh) {
    EXPECT_TRUE(buildUvSphere(0.0f, 6, 12).vertices.empty());
    EXPECT_TRUE(buildUvSphere(-5.0f, 6, 12).vertices.empty());
    EXPECT_TRUE(buildUvSphere(100.0f, 1, 12).vertices.empty());
    EXPECT_TRUE(buildUvSphere(100.0f, 6, 2).vertices.empty());
}

// --- Box (weapon models) ----------------

TEST(BuildBoxMeshTest, VertexAndIndexCountsMatchClosedForm) {
    MeshData const mesh = buildBoxMesh(60.0f, 70.0f, 200.0f);

    // 24 vertices (4 per face, one un-shared normal each), 12 triangles.
    EXPECT_EQ(mesh.vertices.size(), 24u);
    EXPECT_EQ(mesh.indices.size(), 36u);
}

TEST(BuildBoxMeshTest, EveryVertexSitsAtOneOfTheEightCornersOfTheHalfExtentBox) {
    constexpr float k_half_width = 60.0f;
    constexpr float k_half_height = 70.0f;
    constexpr float k_half_length = 200.0f;
    MeshData const mesh = buildBoxMesh(k_half_width, k_half_height, k_half_length);

    for (TerrainVertex const& v : mesh.vertices) {
        EXPECT_NEAR(std::abs(v.position[0]), k_half_width, 1e-3);
        EXPECT_NEAR(std::abs(v.position[1]), k_half_height, 1e-3);
        EXPECT_NEAR(std::abs(v.position[2]), k_half_length, 1e-3);
    }
}

TEST(BuildBoxMeshTest, NormalsAreUnitLengthAxisAlignedAndWindingIsOutward) {
    MeshData const mesh = buildBoxMesh(60.0f, 70.0f, 200.0f);
    expectNormalsUnitAndWindingOutward(mesh);

    // A box's face normals are exactly axis-aligned (one component +-1, the
    // other two exactly 0), unlike the capsule/sphere's continuously-varying
    // normals.
    for (TerrainVertex const& v : mesh.vertices) {
        int near_unit_components = 0;
        for (float component : v.normal) {
            if (std::abs(std::abs(component) - 1.0f) < 1e-5f)
                ++near_unit_components;
            else
                EXPECT_NEAR(component, 0.0f, 1e-5f);
        }
        EXPECT_EQ(near_unit_components, 1);
    }
}

TEST(BuildBoxMeshTest, NoOrphanOrOutOfRangeIndices) {
    MeshData const mesh = buildBoxMesh(60.0f, 70.0f, 200.0f);
    expectNoOrphansAndInRange(mesh);
}

TEST(BuildBoxMeshTest, InvalidExtentsReturnEmptyMesh) {
    EXPECT_TRUE(buildBoxMesh(0.0f, 70.0f, 200.0f).vertices.empty());
    EXPECT_TRUE(buildBoxMesh(60.0f, 0.0f, 200.0f).vertices.empty());
    EXPECT_TRUE(buildBoxMesh(60.0f, 70.0f, 0.0f).vertices.empty());
    EXPECT_TRUE(buildBoxMesh(-1.0f, 70.0f, 200.0f).vertices.empty());
}

// --- Wedge (the backpack's tapered sides) ---------

constexpr float k_wedge_hx = 40.0f;
constexpr float k_wedge_hy = 120.0f;
constexpr float k_wedge_hz = 60.0f;

TEST(BuildWedgeMeshTest, VertexAndIndexCountsMatchClosedForm) {
    MeshData const mesh = buildWedgeMesh(k_wedge_hx, k_wedge_hy, k_wedge_hz);
    EXPECT_EQ(mesh.vertices.size(), 18u);
    EXPECT_EQ(mesh.indices.size(), 24u);
    expectNoOrphansAndInRange(mesh);
}

TEST(BuildWedgeMeshTest, EveryVertexLiesInTheBoxAndOnTheCrossSectionTriangle) {
    MeshData const mesh = buildWedgeMesh(k_wedge_hx, k_wedge_hy, k_wedge_hz);
    for (TerrainVertex const& v : mesh.vertices) {
        Vec3d const p = toVec3d(v.position);
        EXPECT_LE(std::abs(p.x), k_wedge_hx + 1e-3);
        EXPECT_LE(std::abs(p.y), k_wedge_hy + 1e-3);
        EXPECT_NEAR(std::abs(p.z), k_wedge_hz, 1e-3);
        // A corner of the triangle (-hx, -hy), (-hx, +hy), (+hx, +hy).
        bool const bottom_edge =
            std::abs(p.x + k_wedge_hx) < 1e-3 && std::abs(p.y + k_wedge_hy) < 1e-3;
        bool const top_left =
            std::abs(p.x + k_wedge_hx) < 1e-3 && std::abs(p.y - k_wedge_hy) < 1e-3;
        bool const top_right =
            std::abs(p.x - k_wedge_hx) < 1e-3 && std::abs(p.y - k_wedge_hy) < 1e-3;
        EXPECT_TRUE(bottom_edge || top_left || top_right) << p.x << ", " << p.y;
    }
}

TEST(BuildWedgeMeshTest, TheTopFaceSpansTheFullWidthAndTheBottomIsTheSingleVerticalFaceEdge) {
    MeshData const mesh = buildWedgeMesh(k_wedge_hx, k_wedge_hy, k_wedge_hz);
    double min_top_x = 1e9;
    double max_top_x = -1e9;
    for (TerrainVertex const& v : mesh.vertices) {
        Vec3d const p = toVec3d(v.position);
        if (std::abs(p.y - k_wedge_hy) < 1e-3) {
            min_top_x = std::min(min_top_x, p.x);
            max_top_x = std::max(max_top_x, p.x);
        }
        if (std::abs(p.y + k_wedge_hy) < 1e-3) EXPECT_NEAR(p.x, -k_wedge_hx, 1e-3);
    }
    EXPECT_NEAR(min_top_x, -k_wedge_hx, 1e-3);
    EXPECT_NEAR(max_top_x, k_wedge_hx, 1e-3);
}

// Hard edges: every triangle's three stored normals are the same unit vector, pointing away from
// the prism's centroid (the triangle's centroid minus the prism centroid).
TEST(BuildWedgeMeshTest, EveryFaceNormalIsOutwardAndWindingIsCounterClockwiseFromOutside) {
    MeshData const mesh = buildWedgeMesh(k_wedge_hx, k_wedge_hy, k_wedge_hz);
    expectNormalsUnitAndWindingOutward(mesh);
    Vec3d const prism_centroid{-k_wedge_hx / 3.0, k_wedge_hy / 3.0, 0.0};
    for (std::size_t t = 0; t < mesh.indices.size(); t += 3) {
        Vec3d const n = toVec3d(mesh.vertices[mesh.indices[t]].normal);
        Vec3d centroid{};
        for (std::size_t k = 0; k < 3; ++k) {
            TerrainVertex const& v = mesh.vertices[mesh.indices[t + k]];
            Vec3d const nk = toVec3d(v.normal);
            EXPECT_NEAR(nk.x, n.x, 1e-5);
            EXPECT_NEAR(nk.y, n.y, 1e-5);
            EXPECT_NEAR(nk.z, n.z, 1e-5);
            Vec3d const p = toVec3d(v.position);
            centroid = {centroid.x + p.x / 3.0, centroid.y + p.y / 3.0, centroid.z + p.z / 3.0};
        }
        EXPECT_GT(dot(n, sub(centroid, prism_centroid)), 0.0) << "triangle=" << (t / 3);
    }
}

TEST(BuildWedgeMeshTest, HasTheFiveFacesOfTheDocumentedPrism) {
    MeshData const mesh = buildWedgeMesh(k_wedge_hx, k_wedge_hy, k_wedge_hz);
    double const slant = std::hypot(2.0 * k_wedge_hx, 2.0 * k_wedge_hy);
    std::array<Vec3d, 5> const faces{
        Vec3d{0.0, 0.0, 1.0}, Vec3d{0.0, 0.0, -1.0}, Vec3d{0.0, 1.0, 0.0}, Vec3d{-1.0, 0.0, 0.0},
        Vec3d{2.0 * k_wedge_hy / slant, -2.0 * k_wedge_hx / slant, 0.0}};
    for (Vec3d const& face : faces) {
        int found = 0;
        for (TerrainVertex const& v : mesh.vertices) {
            if (dot(toVec3d(v.normal), face) > 1.0 - 1e-5) ++found;
        }
        EXPECT_GE(found, 3) << face.x << ", " << face.y << ", " << face.z;
    }
}

TEST(BuildWedgeMeshTest, InvalidExtentsReturnEmptyMesh) {
    EXPECT_TRUE(buildWedgeMesh(0.0f, k_wedge_hy, k_wedge_hz).vertices.empty());
    EXPECT_TRUE(buildWedgeMesh(k_wedge_hx, 0.0f, k_wedge_hz).vertices.empty());
    EXPECT_TRUE(buildWedgeMesh(k_wedge_hx, k_wedge_hy, 0.0f).vertices.empty());
    EXPECT_TRUE(buildWedgeMesh(-1.0f, k_wedge_hy, k_wedge_hz).vertices.empty());
    EXPECT_TRUE(buildWedgeMesh(k_wedge_hx, k_wedge_hy, -1.0f).indices.empty());
}

// --- Cone (thruster flames / addOrientedCone) ---

TEST(BuildConeTest, VertexAndIndexCountsMatchClosedForm) {
    constexpr int k_segments = 10;
    MeshData const mesh = buildCone(500.0f, 1000.0f, k_segments);

    EXPECT_EQ(mesh.vertices.size(), static_cast<std::size_t>(6 * k_segments));
    EXPECT_EQ(mesh.indices.size(), static_cast<std::size_t>(6 * k_segments));
}

TEST(BuildConeTest, ApexSitsAtOriginPlusHeightAlongZ) {
    constexpr float k_height = 1000.0f;
    MeshData const mesh = buildCone(500.0f, k_height, 10);

    bool found_apex = false;
    for (TerrainVertex const& v : mesh.vertices) {
        if (std::abs(v.position[2] - k_height) < 1e-3) {
            EXPECT_NEAR(v.position[0], 0.0f, 1e-4);
            EXPECT_NEAR(v.position[1], 0.0f, 1e-4);
            found_apex = true;
        }
    }
    EXPECT_TRUE(found_apex);
}

TEST(BuildConeTest, BaseRimVerticesAtExactRadiusFromAxisAtZZero) {
    constexpr float k_radius = 500.0f;
    MeshData const mesh = buildCone(k_radius, 1000.0f, 10);

    int rim_checked = 0;
    for (TerrainVertex const& v : mesh.vertices) {
        if (std::abs(v.position[2]) > 1e-3) continue;
        double const horiz = std::sqrt(static_cast<double>(v.position[0]) * v.position[0] +
                                       static_cast<double>(v.position[1]) * v.position[1]);
        if (horiz < 1e-3) continue;  // the base cap's own center vertex, not a rim vertex
        EXPECT_NEAR(horiz, k_radius, 1e-3);
        ++rim_checked;
    }
    EXPECT_GT(rim_checked, 0);
}

// "the reversed vertex order on the cap is what flips its flat normal to
// point outward (-z) instead of into the solid" -- a base-cap triangle is
// identified geometrically (all three vertices at z == 0), independent of
// where in the buffer it falls.
TEST(BuildConeTest, BaseCapTriangleNormalsPointAwayFromTheApex) {
    constexpr int k_segments = 10;
    MeshData const mesh = buildCone(500.0f, 1000.0f, k_segments);

    int cap_triangles_found = 0;
    for (std::size_t t = 0; t < mesh.indices.size(); t += 3) {
        std::array<std::uint32_t, 3> const idx{mesh.indices[t], mesh.indices[t + 1],
                                               mesh.indices[t + 2]};
        bool all_at_base = true;
        for (std::uint32_t i : idx) all_at_base &= std::abs(mesh.vertices[i].position[2]) < 1e-3;
        if (!all_at_base) continue;

        for (std::uint32_t i : idx) EXPECT_LT(mesh.vertices[i].normal[2], 0.0f);
        ++cap_triangles_found;
    }
    // Closed form: exactly `segments` base-cap triangles.
    EXPECT_EQ(cap_triangles_found, k_segments);
}

TEST(BuildConeTest, NormalsUnitLengthAndWindingIsOutward) {
    MeshData const mesh = buildCone(500.0f, 1000.0f, 10);
    expectNormalsUnitAndWindingOutward(mesh);
}

TEST(BuildConeTest, NoOrphanOrOutOfRangeIndices) {
    MeshData const mesh = buildCone(500.0f, 1000.0f, 10);
    expectNoOrphansAndInRange(mesh);
}

TEST(BuildConeTest, InvalidParamsReturnEmptyMesh) {
    EXPECT_TRUE(buildCone(0.0f, 1000.0f, 10).vertices.empty());
    EXPECT_TRUE(buildCone(-1.0f, 1000.0f, 10).vertices.empty());
    EXPECT_TRUE(buildCone(500.0f, 0.0f, 10).vertices.empty());
    EXPECT_TRUE(buildCone(500.0f, -1.0f, 10).vertices.empty());
    EXPECT_TRUE(buildCone(500.0f, 1000.0f, 2).vertices.empty());
}

// --- Cylinder (weapon barrels, arm segments, discs) ---

TEST(BuildCylinderTest, VertexAndIndexCountsMatchClosedFormForSegments3And16) {
    for (int const segments : {3, 16}) {
        MeshData const mesh = buildCylinder(50.0f, 200.0f, segments);
        EXPECT_EQ(mesh.vertices.size(), static_cast<std::size_t>(4 * segments + 2 * (segments + 1)))
            << "segments=" << segments;
        EXPECT_EQ(mesh.indices.size(), static_cast<std::size_t>(12 * segments))
            << "segments=" << segments;
    }
}

TEST(BuildCylinderTest, EveryOffAxisVertexSitsAtExactRadius) {
    constexpr float k_radius = 50.0f;
    MeshData const mesh = buildCylinder(k_radius, 200.0f, 12);
    int checked = 0;
    for (TerrainVertex const& v : mesh.vertices) {
        double const horiz = std::sqrt(static_cast<double>(v.position[0]) * v.position[0] +
                                       static_cast<double>(v.position[1]) * v.position[1]);
        if (horiz < 1e-3) continue;  // a cap's own center vertex
        EXPECT_NEAR(horiz, k_radius, 1e-3);
        ++checked;
    }
    EXPECT_GT(checked, 0);
}

TEST(BuildCylinderTest, CapCenterVerticesSitAtPlusMinusHalfLength) {
    constexpr float k_half_length = 200.0f;
    MeshData const mesh = buildCylinder(50.0f, k_half_length, 12);
    int top_centers = 0;
    int bottom_centers = 0;
    for (TerrainVertex const& v : mesh.vertices) {
        double const horiz = std::sqrt(static_cast<double>(v.position[0]) * v.position[0] +
                                       static_cast<double>(v.position[1]) * v.position[1]);
        if (horiz > 1e-3) continue;
        if (std::abs(v.position[2] - k_half_length) < 1e-3) ++top_centers;
        if (std::abs(v.position[2] + k_half_length) < 1e-3) ++bottom_centers;
    }
    EXPECT_EQ(top_centers, 1);
    EXPECT_EQ(bottom_centers, 1);
}

// "side quads with radial normals normalize(x, y, 0), two cap fans with normals (0, 0, +-1)."
TEST(BuildCylinderTest, SideNormalsAreHorizontalAndRadialCapNormalsArePlusMinusZ) {
    MeshData const mesh = buildCylinder(50.0f, 200.0f, 12);
    for (TerrainVertex const& v : mesh.vertices) {
        Vec3d const n = toVec3d(v.normal);
        EXPECT_NEAR(length(n), 1.0, 1e-5);
        if (std::abs(n.z) > 0.5) {
            EXPECT_NEAR(std::abs(n.z), 1.0, 1e-5);
            EXPECT_NEAR(n.x, 0.0, 1e-5);
            EXPECT_NEAR(n.y, 0.0, 1e-5);
            continue;
        }
        EXPECT_NEAR(n.z, 0.0, 1e-5);
        Vec3d const p = toVec3d(v.position);
        double const horiz = std::sqrt(p.x * p.x + p.y * p.y);
        ASSERT_GT(horiz, 1e-3);
        EXPECT_NEAR(n.x, p.x / horiz, 1e-4);
        EXPECT_NEAR(n.y, p.y / horiz, 1e-4);
    }
}

// "the first 6*segments indices are the side quads' two triangles each and reference only side
// vertices, the caps' 6*segments follow."
TEST(BuildCylinderTest, TheFirstSixPerSegmentIndicesAreTheSideAndTheRestTheCaps) {
    for (int const segments : {3, 12}) {
        MeshData const mesh = buildCylinder(50.0f, 200.0f, segments);
        auto const side_count = static_cast<std::size_t>(6 * segments);
        ASSERT_EQ(mesh.indices.size(), 2 * side_count);
        for (std::size_t i = 0; i < mesh.indices.size(); ++i) {
            double const nz = static_cast<double>(mesh.vertices[mesh.indices[i]].normal[2]);
            if (i < side_count) {
                EXPECT_NEAR(nz, 0.0, 1e-5) << "segments=" << segments << " index=" << i;
            } else {
                EXPECT_NEAR(std::abs(nz), 1.0, 1e-5) << "segments=" << segments << " index=" << i;
            }
        }
    }
}

TEST(BuildCylinderTest, WindingIsCounterClockwiseFromOutside) {
    MeshData const mesh = buildCylinder(50.0f, 200.0f, 12);
    expectNormalsUnitAndWindingOutward(mesh);
}

TEST(BuildCylinderTest, NoOrphanOrOutOfRangeIndices) {
    MeshData const mesh = buildCylinder(50.0f, 200.0f, 12);
    expectNoOrphansAndInRange(mesh);
}

TEST(BuildCylinderTest, InvalidParamsReturnEmptyMesh) {
    EXPECT_TRUE(buildCylinder(0.0f, 200.0f, 12).vertices.empty());
    EXPECT_TRUE(buildCylinder(-1.0f, 200.0f, 12).vertices.empty());
    EXPECT_TRUE(buildCylinder(50.0f, 0.0f, 12).vertices.empty());
    EXPECT_TRUE(buildCylinder(50.0f, -1.0f, 12).vertices.empty());
    EXPECT_TRUE(buildCylinder(50.0f, 200.0f, 2).vertices.empty());
}

// --- Spherical cap ---------------------------------------------------------

TEST(BuildSphericalCapMeshTest, VertexAndIndexCountsMatchClosedForm) {
    constexpr int k_segments = 12;
    constexpr int k_rings = 5;
    MeshData const mesh = buildSphericalCapMesh(0.3f, k_segments, k_rings);
    EXPECT_EQ(mesh.vertices.size(), static_cast<std::size_t>(k_rings * k_segments + 1));
    EXPECT_EQ(mesh.indices.size(), static_cast<std::size_t>(3 * k_segments * (2 * k_rings - 1)));
    expectNoOrphansAndInRange(mesh);
}

TEST(BuildSphericalCapMeshTest, EveryVertexLiesOnTheDocumentedSphereBetweenPoleAndRim) {
    for (float const rim_height : {0.1f, 0.25f, 1.0f}) {
        MeshData const mesh = buildSphericalCapMesh(rim_height, 16, 6);
        ASSERT_FALSE(mesh.vertices.empty());
        double const h = rim_height;
        double const big_r = (1.0 + h * h) / (2.0 * h);
        Vec3d const centre{0.0, 0.0, big_r};
        for (TerrainVertex const& v : mesh.vertices) {
            Vec3d const p = toVec3d(v.position);
            EXPECT_NEAR(length(sub(p, centre)), big_r, 1e-5 * big_r) << "rim_height " << h;
            EXPECT_GE(p.z, -1e-6);
            EXPECT_LE(p.z, h + 1e-6);
        }
    }
}

TEST(BuildSphericalCapMeshTest, HasThePoleAtTheOriginAndAFullRimAtRadiusOne) {
    constexpr int k_segments = 10;
    float const rim_height = 0.25f;
    MeshData const mesh = buildSphericalCapMesh(rim_height, k_segments, 4);
    int pole = 0;
    int rim = 0;
    for (TerrainVertex const& v : mesh.vertices) {
        Vec3d const p = toVec3d(v.position);
        if (length(p) < 1e-6) ++pole;
        if (std::abs(std::hypot(p.x, p.y) - 1.0) < 1e-5 && std::abs(p.z - rim_height) < 1e-5) ++rim;
    }
    EXPECT_EQ(pole, 1);
    EXPECT_EQ(rim, k_segments);
}

TEST(BuildSphericalCapMeshTest, NormalsPointAwayFromTheCentreAndWindingIsOutward) {
    float const rim_height = 0.4f;
    MeshData const mesh = buildSphericalCapMesh(rim_height, 12, 5);
    double const big_r = (1.0 + 0.4 * 0.4) / (2.0 * 0.4);
    for (TerrainVertex const& v : mesh.vertices) {
        Vec3d const radial = sub(toVec3d(v.position), Vec3d{0.0, 0.0, big_r});
        EXPECT_GT(dot(toVec3d(v.normal), radial), 0.0);
    }
    expectNormalsUnitAndWindingOutward(mesh);
}

TEST(BuildSphericalCapMeshTest, ViolatedPreconditionsReturnAnEmptyMesh) {
    EXPECT_TRUE(buildSphericalCapMesh(0.0f, 12, 4).vertices.empty());
    EXPECT_TRUE(buildSphericalCapMesh(1.5f, 12, 4).vertices.empty());
    EXPECT_TRUE(buildSphericalCapMesh(0.3f, 2, 4).vertices.empty());
    EXPECT_TRUE(buildSphericalCapMesh(0.3f, 12, 0).vertices.empty());
}

}  // namespace
}  // namespace unbound::render3d
