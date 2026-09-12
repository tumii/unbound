#include "src/unbound/render/structure_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_primitive.hpp"
#include "src/unbound/world/structure_style.hpp"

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

// Every box vertex sits on exactly two of its face's four edges (component ==
// 0) and the other two components equal the face's two side lengths (the
// distance to the opposite edge, 2*half along each in-plane axis); none is
// k_no_edge_mm (every box edge is a crease). The box's three half-extents are
// deliberately distinct (2000/1000/1500 mm) so a face's two side lengths are
// pinned to the two AXES its own normal is perpendicular to (via the stored
// flat normal), not merely checked for membership in the box's three side
// lengths -- catching a bug that attaches the wrong pair of lengths to a face
// while still drawing both values from the valid set.
TEST(StructureMeshTest, BoxEdgeDistancesMatchTheFacesOwnTwoSideLengths) {
    StructurePrimitive const b = box();
    StructureMesh const mesh = buildStructureMesh(mapWith({b}));
    std::array<double, 3> const half = {b.half_x_mm, b.half_y_mm, b.half_z_mm};
    for (StructureVertex const& v : mesh.vertices) {
        int normal_axis = -1;
        for (int a = 0; a < 3; ++a) {
            if (std::abs(v.normal[a]) > 0.99f) normal_axis = a;
        }
        ASSERT_NE(normal_axis, -1) << "no axis-aligned normal found";
        std::vector<double> expected_sides;
        for (int a = 0; a < 3; ++a) {
            if (a != normal_axis) expected_sides.push_back(2.0 * half[a]);
        }
        ASSERT_EQ(expected_sides.size(), 2u);
        std::sort(expected_sides.begin(), expected_sides.end());

        int zero_count = 0;
        std::vector<double> nonzero;
        for (int c = 0; c < 4; ++c) {
            float const d = v.edge_mm[c];
            EXPECT_NE(d, k_no_edge_mm) << "component " << c;
            if (std::abs(d) < 1e-3) {
                ++zero_count;
            } else {
                nonzero.push_back(static_cast<double>(d));
            }
        }
        EXPECT_EQ(zero_count, 2);
        ASSERT_EQ(nonzero.size(), 2u);
        std::sort(nonzero.begin(), nonzero.end());
        EXPECT_NEAR(nonzero[0], expected_sides[0], 1e-3);
        EXPECT_NEAR(nonzero[1], expected_sides[1], 1e-3);
    }
}

TEST(StructureMeshTest, WedgeHasThreeQuadsAndTwoTriangles) {
    StructurePrimitive w = box();
    w.kind = StructureKind::k_wedge;
    StructureMesh const mesh = buildStructureMesh(mapWith({w}));
    EXPECT_EQ(mesh.vertices.size(), 3u * 4u + 2u * 3u);  // 18
    EXPECT_EQ(mesh.indices.size(), 3u * 6u + 2u * 3u);   // 24
    expectConsistentWindingAndUnitNormals(mesh);
}

// A wedge's two triangle faces have component 3 == k_no_edge_mm (a triangle
// has no fourth edge) and no other k_no_edge_mm (every triangle/quad edge is
// a crease); the three quads follow the box rule (two zero components).
TEST(StructureMeshTest, WedgeTriangleFourthComponentIsNoEdgeAndNoOtherIs) {
    StructurePrimitive w = box();
    w.kind = StructureKind::k_wedge;
    StructureMesh const mesh = buildStructureMesh(mapWith({w}));
    // First 3 quads = 12 vertices, remaining 6 = the two triangles.
    ASSERT_EQ(mesh.vertices.size(), 18u);
    for (std::size_t i = 12; i < mesh.vertices.size(); ++i) {
        StructureVertex const& v = mesh.vertices[i];
        EXPECT_EQ(v.edge_mm[3], k_no_edge_mm);
        for (int c = 0; c < 3; ++c) EXPECT_NE(v.edge_mm[c], k_no_edge_mm) << "component " << c;
    }
    for (std::size_t i = 0; i < 12; ++i) {
        StructureVertex const& v = mesh.vertices[i];
        int zero_count = 0;
        for (int c = 0; c < 4; ++c) {
            EXPECT_NE(v.edge_mm[c], k_no_edge_mm) << "component " << c;
            if (std::abs(v.edge_mm[c]) < 1e-3) ++zero_count;
        }
        EXPECT_EQ(zero_count, 2);
    }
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

// An open shell (half-pipe, degenerate zero-thickness wall so addArcShell is
// the only contributor): the two rim components (1: y=+half_len, 3:
// y=-half_len, in the quad's own edge numbering -- see structure_mesh.cpp)
// are a crease on every segment; the two seam components (0: this segment's
// start angle, 2: its end angle) are a crease only on the first/last segment
// (the sweep ends), k_no_edge_mm on every interior seam. Because addQuad
// swaps the WHOLE vertex (position + edge_mm) to fix winding, this per-column
// "is it a crease" pattern holds for all 4 output vertices of a quad
// regardless of the swap.
TEST(StructureMeshTest, OpenArcSweepEndAndSeamCreaseMaskPerSegment) {
    constexpr int k_segs = 8;
    StructurePrimitive a = arcPrim(4000.0, 3.14159265358979323846, 8000.0);  // half-pipe, sweep pi
    a.thickness_mm = 0.0;                                                    // degenerate wall
    StructureMesh const mesh = buildStructureMesh(mapWith({a}), k_segs);
    ASSERT_EQ(mesh.vertices.size(), static_cast<std::size_t>(k_segs) * 4u);
    for (int i = 0; i < k_segs; ++i) {
        bool const sweep_start = (i == 0);
        bool const sweep_end = (i == k_segs - 1);
        for (int slot = 0; slot < 4; ++slot) {
            StructureVertex const& v = mesh.vertices[static_cast<std::size_t>(i) * 4 + slot];
            EXPECT_NE(v.edge_mm[1], k_no_edge_mm) << "segment " << i << " slot " << slot;
            EXPECT_NE(v.edge_mm[3], k_no_edge_mm) << "segment " << i << " slot " << slot;
            EXPECT_EQ(v.edge_mm[0] == k_no_edge_mm, !sweep_start)
                << "segment " << i << " slot " << slot;
            EXPECT_EQ(v.edge_mm[2] == k_no_edge_mm, !sweep_end)
                << "segment " << i << " slot " << slot;
        }
    }
}

// A closed ring (sweep >= 2*pi) has no sweep ends at all: every segment's
// seam components (0 and 2) are k_no_edge_mm, only the two rim components
// stay finite.
TEST(StructureMeshTest, ClosedRingHasNoFiniteSeamComponents) {
    constexpr int k_segs = 16;
    StructurePrimitive a = arcPrim(3000.0, 2.0 * 3.14159265358979323846, 8000.0);
    a.thickness_mm = 0.0;  // degenerate wall
    StructureMesh const mesh = buildStructureMesh(mapWith({a}), k_segs);
    ASSERT_EQ(mesh.vertices.size(), static_cast<std::size_t>(k_segs) * 4u);
    for (StructureVertex const& v : mesh.vertices) {
        EXPECT_NE(v.edge_mm[1], k_no_edge_mm);
        EXPECT_NE(v.edge_mm[3], k_no_edge_mm);
        EXPECT_EQ(v.edge_mm[0], k_no_edge_mm);
        EXPECT_EQ(v.edge_mm[2], k_no_edge_mm);
    }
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

}  // namespace
}  // namespace unbound::render3d
