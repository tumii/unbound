#include "src/unbound/render/structure_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <numbers>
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

// --- creaseContinues -------------------------

StructurePlanarFace quadFace(std::array<float, 3> c0, std::array<float, 3> c1,
                             std::array<float, 3> c2, std::array<float, 3> c3,
                             std::array<float, 3> normal, std::size_t structure_index) {
    StructurePlanarFace face;
    face.corners = {c0, c1, c2, c3};
    face.normal = normal;
    face.structure_index = structure_index;
    return face;
}

// F: the top face (normal +z) of a 2000x2000 mm square at z=500 mm, structure 0. Every case below
// tests its "+x" edge (corners[1]-corners[2]) against a neighbour placed across it.
StructurePlanarFace touchingTopFaceF() {
    return quadFace({-1000.0f, -1000.0f, 500.0f}, {1000.0f, -1000.0f, 500.0f},
                    {1000.0f, 1000.0f, 500.0f}, {-1000.0f, 1000.0f, 500.0f}, {0.0f, 0.0f, 1.0f}, 0);
}

// (a) side-by-side boxes, shared top edge -> true.
TEST(StructureMeshTest, CreaseContinuesTrueForSideBySideBoxesSharedTopEdge) {
    StructurePlanarFace const f = touchingTopFaceF();
    StructurePlanarFace const g =
        quadFace({1000.0f, -1000.0f, 500.0f}, {3000.0f, -1000.0f, 500.0f},
                 {3000.0f, 1000.0f, 500.0f}, {1000.0f, 1000.0f, 500.0f}, {0.0f, 0.0f, 1.0f}, 1);
    std::array<StructurePlanarFace, 1> const faces{g};
    EXPECT_TRUE(creaseContinues(f, f.corners[1], f.corners[2], faces));
}

// (b) same edge with a 50 mm gap (over k_outline_touch_tolerance_mm) -> false.
TEST(StructureMeshTest, CreaseContinuesFalseForGapAboveTouchTolerance) {
    StructurePlanarFace const f = touchingTopFaceF();
    StructurePlanarFace const g =
        quadFace({1050.0f, -1000.0f, 500.0f}, {3050.0f, -1000.0f, 500.0f},
                 {3050.0f, 1000.0f, 500.0f}, {1050.0f, 1000.0f, 500.0f}, {0.0f, 0.0f, 1.0f}, 1);
    std::array<StructurePlanarFace, 1> const faces{g};
    EXPECT_FALSE(creaseContinues(f, f.corners[1], f.corners[2], faces));
}

// (c) a 5 mm gap (at or under k_outline_touch_tolerance_mm) -> true.
TEST(StructureMeshTest, CreaseContinuesTrueForGapAtOrBelowTouchTolerance) {
    StructurePlanarFace const f = touchingTopFaceF();
    StructurePlanarFace const g =
        quadFace({1005.0f, -1000.0f, 500.0f}, {3005.0f, -1000.0f, 500.0f},
                 {3005.0f, 1000.0f, 500.0f}, {1005.0f, 1000.0f, 500.0f}, {0.0f, 0.0f, 1.0f}, 1);
    std::array<StructurePlanarFace, 1> const faces{g};
    EXPECT_TRUE(creaseContinues(f, f.corners[1], f.corners[2], faces));
}

// (d) an otherwise-touching neighbour whose normal points the other way (a bottom face) -> false.
TEST(StructureMeshTest, CreaseContinuesFalseForFlippedNeighbourNormal) {
    StructurePlanarFace const f = touchingTopFaceF();
    StructurePlanarFace const g =
        quadFace({1000.0f, -1000.0f, 500.0f}, {3000.0f, -1000.0f, 500.0f},
                 {3000.0f, 1000.0f, 500.0f}, {1000.0f, 1000.0f, 500.0f}, {0.0f, 0.0f, -1.0f}, 1);
    std::array<StructurePlanarFace, 1> const faces{g};
    EXPECT_FALSE(creaseContinues(f, f.corners[1], f.corners[2], faces));
}

// (e) a neighbour narrow enough that only the midpoint sample falls inside it -> false (all three
// samples -- both inset endpoints and the midpoint -- must be covered).
TEST(StructureMeshTest, CreaseContinuesFalseWhenOnlyTheMidpointSampleIsCovered) {
    StructurePlanarFace const f = touchingTopFaceF();
    StructurePlanarFace const g =
        quadFace({1000.0f, -100.0f, 500.0f}, {3000.0f, -100.0f, 500.0f}, {3000.0f, 100.0f, 500.0f},
                 {1000.0f, 100.0f, 500.0f}, {0.0f, 0.0f, 1.0f}, 1);
    std::array<StructurePlanarFace, 1> const faces{g};
    EXPECT_FALSE(creaseContinues(f, f.corners[1], f.corners[2], faces));
}

// (f) a geometrically-matching face from the SAME structure never counts.
TEST(StructureMeshTest, CreaseContinuesFalseForNeighbourFromOwnStructure) {
    StructurePlanarFace const f = touchingTopFaceF();
    StructurePlanarFace const own_structure_face = quadFace(
        {1000.0f, -1000.0f, 500.0f}, {3000.0f, -1000.0f, 500.0f}, {3000.0f, 1000.0f, 500.0f},
        {1000.0f, 1000.0f, 500.0f}, {0.0f, 0.0f, 1.0f}, f.structure_index);
    std::array<StructurePlanarFace, 1> const faces{own_structure_face};
    EXPECT_FALSE(creaseContinues(f, f.corners[1], f.corners[2], faces));
}

// (g) an edge with no candidate neighbour at all -> false.
TEST(StructureMeshTest, CreaseContinuesFalseForEdgeWithNoNeighbour) {
    StructurePlanarFace const f = touchingTopFaceF();
    std::vector<StructurePlanarFace> const empty_faces;
    EXPECT_FALSE(creaseContinues(f, f.corners[1], f.corners[2], empty_faces));
}

// The neighbour face of (a) and the solid it tops: a box spanning x 1000..3000, y -1000..1000,
// z -500..500.
StructurePlanarFace neighbourTopFace() {
    return quadFace({1000.0f, -1000.0f, 500.0f}, {3000.0f, -1000.0f, 500.0f},
                    {3000.0f, 1000.0f, 500.0f}, {1000.0f, 1000.0f, 500.0f}, {0.0f, 0.0f, 1.0f}, 1);
}

StructurePrimitive solidBox(double cx, double cy, double cz, double hx, double hy, double hz) {
    StructurePrimitive s = box();
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.half_x_mm = hx;
    s.half_y_mm = hy;
    s.half_z_mm = hz;
    return s;
}

// (h) the neighbour's coplanar face is visible (its own solid lies below it, another one far
// away) -> true.
TEST(StructureMeshTest, CreaseContinuesTrueForAVisibleCoplanarFaceGivenSolids) {
    StructurePlanarFace const f = touchingTopFaceF();
    std::array<StructurePlanarFace, 1> const faces{neighbourTopFace()};
    std::array<StructurePrimitive, 2> const solids{
        solidBox(2000.0, 0.0, 0.0, 1000.0, 1000.0, 500.0),
        solidBox(20000.0, 0.0, 0.0, 1000.0, 1000.0, 500.0)};
    EXPECT_TRUE(creaseContinues(f, f.corners[1], f.corners[2], faces, solids));
}

// (i) another solid sits on the neighbour's coplanar face, burying it -> false.
TEST(StructureMeshTest, CreaseContinuesFalseForABuriedCoplanarFace) {
    StructurePlanarFace const f = touchingTopFaceF();
    std::array<StructurePlanarFace, 1> const faces{neighbourTopFace()};
    std::array<StructurePrimitive, 2> const solids{
        solidBox(2000.0, 0.0, 0.0, 1000.0, 1000.0, 500.0),
        solidBox(2000.0, 0.0, 1000.0, 1000.0, 1000.0, 500.0)};
    EXPECT_FALSE(creaseContinues(f, f.corners[1], f.corners[2], faces, solids));
}

// --- buildStructureMesh outline suppression --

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

// True iff every component of `combined` matches `baseline`, except a component may instead be
// k_no_edge_mm where `baseline` was finite (a suppressed crease) -- never the other way around.
bool edgeMmIsBaselineOrSuppressed(std::array<float, 4> const& baseline,
                                  std::array<float, 4> const& combined) {
    for (int c = 0; c < 4; ++c) {
        if (combined[c] == k_no_edge_mm) continue;
        if (baseline[c] == k_no_edge_mm) return false;
        if (std::abs(combined[c] - baseline[c]) > 1e-3f) return false;
    }
    return true;
}

int suppressedComponentCount(std::array<float, 4> const& baseline,
                             std::array<float, 4> const& combined) {
    int count = 0;
    for (int c = 0; c < 4; ++c) {
        if (combined[c] == k_no_edge_mm && baseline[c] != k_no_edge_mm) ++count;
    }
    return count;
}

// Acceptance: "Two equal, touching boxes: the vertices of each top face carry k_no_edge_mm for the
// shared edge; the outer top edges keep finite distances; the same for the front/back faces'
// shared vertical edge." Two equal boxes touch at x=0 along their +x/-x faces; the vertex data for
// box A (structure 0, added first) is compared against A built alone.
TEST(StructureMeshTest, TouchingBoxesSuppressSharedTopAndSideSeamsOnly) {
    StructurePrimitive const a = boxAt(-2000.0, 0.0, 0.0, 2000.0, 1000.0, 1500.0);
    StructurePrimitive const b = boxAt(2000.0, 0.0, 0.0, 2000.0, 1000.0, 1500.0);
    StructureMesh const solo = buildStructureMesh(mapWith({a}));
    StructureMesh const combined = buildStructureMesh(mapWith({a, b}));
    ASSERT_EQ(solo.vertices.size(), 24u);
    ASSERT_GE(combined.vertices.size(), 24u);

    int top_suppressed = 0;
    int front_suppressed = 0;
    int back_suppressed = 0;
    for (std::size_t i = 0; i < 24; ++i) {
        StructureVertex const& base_v = solo.vertices[i];
        StructureVertex const& comb_v = combined.vertices[i];
        EXPECT_TRUE(edgeMmIsBaselineOrSuppressed(base_v.edge_mm, comb_v.edge_mm)) << "vertex " << i;
        int const suppressed = suppressedComponentCount(base_v.edge_mm, comb_v.edge_mm);
        if (normalNear(base_v.normal, 0.0f, 0.0f, 1.0f)) {
            top_suppressed += suppressed;
        } else if (normalNear(base_v.normal, 0.0f, -1.0f, 0.0f)) {
            front_suppressed += suppressed;
        } else if (normalNear(base_v.normal, 0.0f, 1.0f, 0.0f)) {
            back_suppressed += suppressed;
        } else if (normalNear(base_v.normal, 1.0f, 0.0f, 0.0f)) {
            EXPECT_EQ(suppressed, 0) << "the two boxes' directly-touching, opposite-facing faces "
                                        "must not suppress their own edges";
        } else if (normalNear(base_v.normal, -1.0f, 0.0f, 0.0f)) {
            EXPECT_EQ(suppressed, 0) << "the far outer face has no neighbour";
        }
    }
    EXPECT_EQ(top_suppressed, 4);
    EXPECT_EQ(front_suppressed, 4);
    EXPECT_EQ(back_suppressed, 4);
}

// Acceptance: "Structures with different `style` still batch separately; suppression is
// independent of style." Same touching-boxes geometry as
// TouchingBoxesSuppressSharedTopAndSideSeamsOnly, but the two boxes carry different
// style.fill_color: the shared top-face edge still suppresses, and the two structures keep their
// own batch (and their own style) rather than merging into one.
TEST(StructureMeshTest, DifferentStyleStructuresStillSuppressTheSeamAndBatchSeparately) {
    StructurePrimitive a = boxAt(-2000.0, 0.0, 0.0, 2000.0, 1000.0, 1500.0);
    a.style.fill_color = LayerRgba{1.0f, 0.0f, 0.0f, 1.0f};
    StructurePrimitive b = boxAt(2000.0, 0.0, 0.0, 2000.0, 1000.0, 1500.0);
    b.style.fill_color = LayerRgba{0.0f, 0.0f, 1.0f, 1.0f};
    StructureMesh const solo = buildStructureMesh(mapWith({a}));
    StructureMesh const combined = buildStructureMesh(mapWith({a, b}));
    ASSERT_EQ(solo.vertices.size(), 24u);

    int top_suppressed = 0;
    for (std::size_t i = 0; i < 24; ++i) {
        StructureVertex const& base_v = solo.vertices[i];
        StructureVertex const& comb_v = combined.vertices[i];
        EXPECT_TRUE(edgeMmIsBaselineOrSuppressed(base_v.edge_mm, comb_v.edge_mm)) << "vertex " << i;
        if (normalNear(base_v.normal, 0.0f, 0.0f, 1.0f)) {
            top_suppressed += suppressedComponentCount(base_v.edge_mm, comb_v.edge_mm);
        }
    }
    EXPECT_EQ(top_suppressed, 4);

    ASSERT_EQ(combined.batches.size(), 2u);
    EXPECT_EQ(combined.batches[0].style, a.style);
    EXPECT_EQ(combined.batches[1].style, b.style);
    EXPECT_NE(combined.batches[0].style, combined.batches[1].style);
}

// Acceptance: "50 mm gap -> no suppression."
TEST(StructureMeshTest, GapAboveTouchToleranceSuppressesNothing) {
    constexpr double k_gap_mm = 50.0;  // > k_outline_touch_tolerance_mm
    StructurePrimitive const a = boxAt(-2000.0, 0.0, 0.0, 2000.0, 1000.0, 1500.0);
    StructurePrimitive const b = boxAt(2000.0 + k_gap_mm, 0.0, 0.0, 2000.0, 1000.0, 1500.0);
    StructureMesh const solo = buildStructureMesh(mapWith({a}));
    StructureMesh const combined = buildStructureMesh(mapWith({a, b}));
    ASSERT_EQ(solo.vertices.size(), 24u);
    for (std::size_t i = 0; i < 24; ++i) {
        EXPECT_EQ(solo.vertices[i].edge_mm, combined.vertices[i].edge_mm) << "vertex " << i;
    }
}

// Acceptance: "5 mm gap -> suppression" (like touching).
TEST(StructureMeshTest, GapAtOrBelowTouchToleranceSuppressesLikeTouching) {
    constexpr double k_gap_mm = 5.0;  // <= k_outline_touch_tolerance_mm
    StructurePrimitive const a = boxAt(-2000.0, 0.0, 0.0, 2000.0, 1000.0, 1500.0);
    StructurePrimitive const b = boxAt(2000.0 + k_gap_mm, 0.0, 0.0, 2000.0, 1000.0, 1500.0);
    StructureMesh const solo = buildStructureMesh(mapWith({a}));
    StructureMesh const combined = buildStructureMesh(mapWith({a, b}));
    ASSERT_EQ(solo.vertices.size(), 24u);
    int top_suppressed = 0;
    for (std::size_t i = 0; i < 24; ++i) {
        StructureVertex const& base_v = solo.vertices[i];
        StructureVertex const& comb_v = combined.vertices[i];
        EXPECT_TRUE(edgeMmIsBaselineOrSuppressed(base_v.edge_mm, comb_v.edge_mm)) << "vertex " << i;
        if (normalNear(base_v.normal, 0.0f, 0.0f, 1.0f)) {
            top_suppressed += suppressedComponentCount(base_v.edge_mm, comb_v.edge_mm);
        }
    }
    EXPECT_EQ(top_suppressed, 4);
}

// Acceptance: "Box on a deck: all four bottom edges of the box keep finite distances; the deck's
// top keeps its perimeter." The box sits flush on a deck far larger than its own footprint, well
// clear of the deck's own edges -- the concave crease the Design "Rule" documents (the sample
// points beyond the box's bottom edges land inside the deck's solid, under a face whose normal
// points the other way, never a coplanar face).
TEST(StructureMeshTest, BoxOnDeckKeepsAllFourBottomEdgesFinite) {
    StructurePrimitive const deck = boxAt(0.0, 0.0, 0.0, 10000.0, 10000.0, 500.0);
    double const deck_top_z_mm = deck.center_z_mm + deck.half_z_mm;
    StructurePrimitive const box_on_deck =
        boxAt(0.0, 0.0, deck_top_z_mm + 500.0, 500.0, 500.0, 500.0);

    StructureMesh const solo_box = buildStructureMesh(mapWith({box_on_deck}));
    StructureMesh const combined = buildStructureMesh(mapWith({box_on_deck, deck}));
    ASSERT_EQ(solo_box.vertices.size(), 24u);
    ASSERT_EQ(combined.vertices.size(), 48u);
    for (std::size_t i = 0; i < 24; ++i) {
        StructureVertex const& base_v = solo_box.vertices[i];
        StructureVertex const& comb_v = combined.vertices[i];
        if (normalNear(base_v.normal, 0.0f, 0.0f, -1.0f)) {
            EXPECT_EQ(base_v.edge_mm, comb_v.edge_mm) << "bottom-face vertex " << i;
        }
    }

    StructureMesh const solo_deck = buildStructureMesh(mapWith({deck}));
    for (std::size_t i = 0; i < 24; ++i) {
        EXPECT_EQ(solo_deck.vertices[i].edge_mm, combined.vertices[24 + i].edge_mm)
            << "deck vertex " << i;
    }
}

// Acceptance: "A wedge's sloped face against a [coplanar sloped face], yawed identically,
// suppresses the shared edge." A box face is always exactly horizontal or exactly vertical (see
// StructurePrimitive), so it can never be coplanar-normal with a non-degenerate wedge's sloped
// face; the achievable case is two identically-oriented wedges positioned end to end so their
// ramps form one continuous incline, tested here.
TEST(StructureMeshTest, TwoAlignedWedgesFormingOneRampSuppressTheJoint) {
    double const half_x_mm = 2000.0;
    double const half_y_mm = 1000.0;
    double const half_z_mm = 500.0;
    StructurePrimitive const low = wedgeAt(-half_x_mm, 0.0, 0.0, half_x_mm, half_y_mm, half_z_mm);
    StructurePrimitive const high =
        wedgeAt(low.center_x_mm + 2.0 * half_x_mm, 0.0, low.center_z_mm + 2.0 * half_z_mm,
                half_x_mm, half_y_mm, half_z_mm);

    StructureMesh const solo = buildStructureMesh(mapWith({low}));
    StructureMesh const combined = buildStructureMesh(mapWith({low, high}));
    ASSERT_EQ(solo.vertices.size(), 18u);

    // Every wedge face but the sloped one is exactly horizontal (bottom) or exactly vertical (the
    // back wall, the two triangular ends): the sloped face's vertices are the ones whose normal
    // has a z component strictly between 0 and 1.
    int slope_suppressed = 0;
    for (std::size_t i = 0; i < 18; ++i) {
        StructureVertex const& base_v = solo.vertices[i];
        StructureVertex const& comb_v = combined.vertices[i];
        EXPECT_TRUE(edgeMmIsBaselineOrSuppressed(base_v.edge_mm, comb_v.edge_mm)) << "vertex " << i;
        bool const on_sloped_face =
            std::abs(base_v.normal[2]) > 1e-3f && std::abs(base_v.normal[2]) < 0.999f;
        int const suppressed = suppressedComponentCount(base_v.edge_mm, comb_v.edge_mm);
        if (on_sloped_face) {
            slope_suppressed += suppressed;
        } else {
            EXPECT_EQ(suppressed, 0) << "non-sloped-face vertex " << i;
        }
    }
    EXPECT_EQ(slope_suppressed, 4);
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
        EXPECT_EQ(first.vertices[i].edge_mm, second.vertices[i].edge_mm) << "vertex " << i;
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

int finiteSlots(StructureVertex const& v) {
    int n = 0;
    for (float e : v.edge_mm) n += e != k_no_edge_mm ? 1 : 0;
    return n;
}

bool hasZeroSlot(StructureVertex const& v) {
    for (float e : v.edge_mm) {
        if (e != k_no_edge_mm && std::abs(e) <= k_surface_tol_mm) return true;
    }
    return false;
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

TEST(StructureMeshRevolutionTest, FrustumCreasesAreOnlyItsRims) {
    for (double top : {1000.0, 0.0}) {
        StructurePrimitive const f = frustumPrim(2000.0, top);
        double const z0 = f.center_z_mm - f.half_z_mm;
        double const z1 = f.center_z_mm + f.half_z_mm;
        StructureMesh const mesh = buildStructureMesh(mapWith({f}), 16);
        int const rims = top > 0.0 ? 2 : 1;
        for (StructureVertex const& v : mesh.vertices) {
            // No seam or spoke is a crease: at most the rims are finite, and every facet has one.
            EXPECT_GE(finiteSlots(v), 1);
            EXPECT_LE(finiteSlots(v), rims);
            bool const on_bottom_rim = std::abs(v.position[2] - z0) <= k_surface_tol_mm &&
                                       std::abs(rhoOf(v) - f.radius_mm) <= k_surface_tol_mm;
            bool const on_top_rim = top > 0.0 && std::abs(v.position[2] - z1) <= k_surface_tol_mm &&
                                    std::abs(rhoOf(v) - top) <= k_surface_tol_mm;
            if (on_bottom_rim || on_top_rim) EXPECT_TRUE(hasZeroSlot(v));
            if (!on_bottom_rim && !on_top_rim) EXPECT_FALSE(hasZeroSlot(v));
        }
    }
}

TEST(StructureMeshRevolutionTest, SphereCreaseIsOnlyItsEquator) {
    StructurePrimitive const s = spherePrim();
    StructureMesh const mesh = buildStructureMesh(mapWith({s}), 16);
    auto at_equator = [&](StructureVertex const& v) {
        return std::abs(v.position[2] - k_rcz) <= k_surface_tol_mm;
    };
    bool any_equator = false;
    for (std::size_t t = 0; t < mesh.indices.size(); t += 3) {
        bool const touches = at_equator(mesh.vertices[mesh.indices[t]]) ||
                             at_equator(mesh.vertices[mesh.indices[t + 1]]) ||
                             at_equator(mesh.vertices[mesh.indices[t + 2]]);
        any_equator = any_equator || touches;
        for (int k = 0; k < 3; ++k) {
            StructureVertex const& v = mesh.vertices[mesh.indices[t + k]];
            EXPECT_EQ(finiteSlots(v), touches ? 1 : 0) << "triangle " << t / 3;
            EXPECT_EQ(hasZeroSlot(v), at_equator(v)) << "triangle " << t / 3;
        }
    }
    EXPECT_TRUE(any_equator);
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

// Two tapered boxes side by side along y whose sloped +x faces are coplanar: the edge where the
// first box's +x face meets the second's is suppressed, on that face's vertices only once each.
TEST(StructureMeshTaperedBoxTest, CoplanarSlopedFacesSuppressTheSharedEdge) {
    StructurePrimitive const a = taperedBoxAt(0.0, -1000.0, 0.0);
    StructurePrimitive const b = taperedBoxAt(0.0, 1000.0, 0.0);
    StructureMesh const solo = buildStructureMesh(mapWith({a}));
    StructureMesh const combined = buildStructureMesh(mapWith({a, b}));
    ASSERT_GE(combined.vertices.size(), solo.vertices.size());

    int sloped_pos_x_suppressed = 0;
    int sloped_pos_x_vertices = 0;
    for (std::size_t i = 0; i < solo.vertices.size(); ++i) {
        StructureVertex const& base_v = solo.vertices[i];
        StructureVertex const& comb_v = combined.vertices[i];
        EXPECT_TRUE(edgeMmIsBaselineOrSuppressed(base_v.edge_mm, comb_v.edge_mm)) << i;
        bool const sloped_pos_x = base_v.normal[0] > 0.5f && base_v.normal[2] > 0.01f;
        if (!sloped_pos_x) continue;
        ++sloped_pos_x_vertices;
        int const suppressed = suppressedComponentCount(base_v.edge_mm, comb_v.edge_mm);
        EXPECT_LE(suppressed, 1) << i;
        sloped_pos_x_suppressed += suppressed;
        if (suppressed == 1) {
            int slot = 0;
            while (comb_v.edge_mm[slot] == base_v.edge_mm[slot]) ++slot;
            EXPECT_EQ(comb_v.edge_mm[slot], k_no_edge_mm);
        }
    }
    EXPECT_EQ(sloped_pos_x_vertices, 4);
    EXPECT_EQ(sloped_pos_x_suppressed, 4);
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
    int const segs = b.bend_radius_mm > 0.0 ? n : (n + 1) / 2;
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

TEST(BendRevolutionStepsTest, BowlUsesTheHalvedSegmentCount) {
    StructurePrimitive const bowl = cornerBend(0.0);
    for (int const n : {1, 2, 7, 24, 25}) {
        EXPECT_EQ(bendRevolutionSteps(bowl, n), documentedSteps(bowl, n)) << "arc_segments " << n;
    }
    StructurePrimitive const corner = cornerBend(1.0e-3);
    EXPECT_EQ(bendRevolutionSteps(corner, 25), documentedSteps(corner, 25));
    EXPECT_NE(bendRevolutionSteps(bowl, 25), bendRevolutionSteps(corner, 25));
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

void expectEquatorIsTheOnlyCrease(StructureMesh const& mesh) {
    auto at_equator = [](StructureVertex const& v) {
        return std::abs(v.position[2] - k_rcz) <= k_surface_tol_mm;
    };
    bool any_equator = false;
    for (std::size_t t = 0; t < mesh.indices.size(); t += 3) {
        bool const touches = at_equator(mesh.vertices[mesh.indices[t]]) ||
                             at_equator(mesh.vertices[mesh.indices[t + 1]]) ||
                             at_equator(mesh.vertices[mesh.indices[t + 2]]);
        any_equator = any_equator || touches;
        for (int k = 0; k < 3; ++k) {
            StructureVertex const& v = mesh.vertices[mesh.indices[t + k]];
            EXPECT_EQ(finiteSlots(v), touches ? 1 : 0) << "triangle " << t / 3;
            EXPECT_EQ(hasZeroSlot(v), at_equator(v)) << "triangle " << t / 3;
        }
    }
    EXPECT_TRUE(any_equator);
}

TEST(StructureMeshRuleTest, SphereHasHalfAsManyBandsAsLongitudesAndOnlyItsEquatorCreases) {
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
        expectEquatorIsTheOnlyCrease(mesh);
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
        if (entry.path().extension() != ".fpsmap") continue;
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

// --- frustum cap triangles in the crease suppression (box-into-cylinder join) ---

// Scene J: frustum F (straight cylinder, z 0..3000, radius 2000 at the origin) and box B from F's
// centre line to 1 m past F's front, with the same top and bottom.
StructurePrimitive joinFrustum() {
    StructurePrimitive f;
    f.kind = StructureKind::k_frustum;
    f.center_z_mm = 1500.0;
    f.half_z_mm = 1500.0;
    f.radius_mm = 2000.0;
    f.top_radius_mm = 2000.0;
    return f;
}

StructurePrimitive joinBox() {
    StructurePrimitive b;
    b.kind = StructureKind::k_box;
    b.center_y_mm = -1500.0;
    b.center_z_mm = 1500.0;
    b.half_x_mm = 2000.0;
    b.half_y_mm = 1500.0;
    b.half_z_mm = 1500.0;
    return b;
}

constexpr double k_join_tol_mm = 0.5;

// Whether the edge between face vertices `a` and `b` is a crease: some edge slot is finite and 0 at
// both ends (the slot of the edge they share), slot-order agnostic.
bool edgeIsCrease(StructureVertex const& a, StructureVertex const& b) {
    for (std::size_t c = 0; c < 4; ++c) {
        if (a.edge_mm[c] == k_no_edge_mm || b.edge_mm[c] == k_no_edge_mm) continue;
        if (std::abs(a.edge_mm[c]) <= k_join_tol_mm && std::abs(b.edge_mm[c]) <= k_join_tol_mm)
            return true;
    }
    return false;
}

// The triangles of batch `batch` whose stored normal's z is `nz` (+1 or -1).
std::vector<std::array<StructureVertex, 3>> batchTris(StructureMesh const& mesh, std::size_t batch,
                                                      float nz) {
    std::vector<std::array<StructureVertex, 3>> out;
    StructureBatch const& bt = mesh.batches.at(batch);
    for (std::uint32_t t = bt.first_index; t < bt.first_index + bt.index_count; t += 3) {
        std::array<StructureVertex, 3> tri{mesh.vertices[mesh.indices[t]],
                                           mesh.vertices[mesh.indices[t + 1]],
                                           mesh.vertices[mesh.indices[t + 2]]};
        if (std::abs(tri[0].normal[2] - nz) < 1e-4f) out.push_back(tri);
    }
    return out;
}

// Whether box face `nz` (top +1, bottom -1) of batch `batch` creases its edge along the line where
// `on_edge` holds, found as two vertices of one triangle both satisfying `on_edge`. Fails the test
// when no triangle has such a pair.
template <typename Pred>
bool boxEdgeCrease(StructureMesh const& mesh, std::size_t batch, float nz, Pred on_edge) {
    bool found = false;
    bool crease = false;
    for (auto const& tri : batchTris(mesh, batch, nz)) {
        for (int i = 0; i < 3; ++i) {
            StructureVertex const& a = tri[i];
            StructureVertex const& b = tri[(i + 1) % 3];
            if (!on_edge(a) || !on_edge(b)) continue;
            found = true;
            crease = crease || edgeIsCrease(a, b);
        }
    }
    EXPECT_TRUE(found) << "no edge of the face lies on the line";
    return crease;
}

bool atY(StructureVertex const& v, double y) {
    return std::abs(v.position[1] - y) <= k_join_tol_mm;
}
bool atX(StructureVertex const& v, double x) {
    return std::abs(v.position[0] - x) <= k_join_tol_mm;
}

struct RimCounts {
    int front = 0, front_creased = 0, back = 0, back_creased = 0;
};

// For each cap triangle (normal z `nz`) of frustum batch `batch`: its rim segment is the edge
// between its two vertices off the cap's centre; classed front (both ends y <= -20) or back (both
// ends y >= +20) and counted with whether the segment is a crease.
RimCounts capRims(StructureMesh const& mesh, std::size_t batch, float nz, double cx, double cy) {
    RimCounts r;
    for (auto const& tri : batchTris(mesh, batch, nz)) {
        std::vector<StructureVertex> rim;
        for (StructureVertex const& v : tri) {
            if (std::hypot(v.position[0] - cx, v.position[1] - cy) > 1.0) rim.push_back(v);
        }
        if (rim.size() != 2) {
            ADD_FAILURE() << "cap triangle without exactly two rim vertices";
            continue;
        }
        bool const crease = edgeIsCrease(rim[0], rim[1]);
        if (rim[0].position[1] <= -20.0f && rim[1].position[1] <= -20.0f) {
            ++r.front;
            r.front_creased += crease ? 1 : 0;
        } else if (rim[0].position[1] >= 20.0f && rim[1].position[1] >= 20.0f) {
            ++r.back;
            r.back_creased += crease ? 1 : 0;
        }
    }
    return r;
}

constexpr std::size_t k_f = 0;  // frustum batch
constexpr std::size_t k_b = 1;  // box batch

TEST(StructureMeshFrustumJoinTest, BoxTopEdgeOnTheCapLosesItsCreaseOthersKeepIt) {
    StructureMesh const mesh = buildStructureMesh(mapWith({joinFrustum(), joinBox()}), 16);
    ASSERT_EQ(mesh.batches.size(), 2u);
    for (float nz : {1.0f, -1.0f}) {
        EXPECT_FALSE(boxEdgeCrease(mesh, k_b, nz, [](auto const& v) { return atY(v, 0.0); }))
            << "nz " << nz;
        EXPECT_TRUE(boxEdgeCrease(mesh, k_b, nz, [](auto const& v) { return atY(v, -3000.0); }))
            << "nz " << nz;
        EXPECT_TRUE(boxEdgeCrease(mesh, k_b, nz, [](auto const& v) { return atX(v, 2000.0); }))
            << "nz " << nz;
        EXPECT_TRUE(boxEdgeCrease(mesh, k_b, nz, [](auto const& v) { return atX(v, -2000.0); }))
            << "nz " << nz;
    }
}

TEST(StructureMeshFrustumJoinTest, TopCapRimLosesItsCreaseOnlyWhereTheBoxTopContinuesIt) {
    StructureMesh const mesh = buildStructureMesh(mapWith({joinFrustum(), joinBox()}), 16);
    RimCounts const r = capRims(mesh, k_f, 1.0f, 0.0, 0.0);
    ASSERT_GT(r.front, 0);
    ASSERT_GT(r.back, 0);
    EXPECT_EQ(r.front_creased, 0);
    EXPECT_EQ(r.back_creased, r.back);
}

TEST(StructureMeshFrustumJoinTest, BottomCapRimLosesItsCreaseOnlyWhereTheBoxBottomContinuesIt) {
    StructureMesh const mesh = buildStructureMesh(mapWith({joinFrustum(), joinBox()}), 16);
    RimCounts const r = capRims(mesh, k_f, -1.0f, 0.0, 0.0);
    ASSERT_GT(r.front, 0);
    ASSERT_GT(r.back, 0);
    EXPECT_EQ(r.front_creased, 0);
    EXPECT_EQ(r.back_creased, r.back);
}

TEST(StructureMeshFrustumJoinTest, RaisedCapIsNotCoplanarSoTopCreasesStayAndBottomsStillJoin) {
    StructurePrimitive f = joinFrustum();
    f.half_z_mm = 1501.0;
    f.center_z_mm = 1501.0;
    StructureMesh const mesh = buildStructureMesh(mapWith({f, joinBox()}), 16);
    EXPECT_TRUE(boxEdgeCrease(mesh, k_b, 1.0f, [](auto const& v) { return atY(v, 0.0); }));
    int top_rims = 0;
    int top_creased = 0;
    for (auto const& tri : batchTris(mesh, k_f, 1.0f)) {
        std::vector<StructureVertex> rim;
        for (StructureVertex const& v : tri) {
            if (std::hypot(v.position[0], v.position[1]) > 1.0) rim.push_back(v);
        }
        ASSERT_EQ(rim.size(), 2u);
        ++top_rims;
        top_creased += edgeIsCrease(rim[0], rim[1]) ? 1 : 0;
    }
    ASSERT_GT(top_rims, 0);
    EXPECT_EQ(top_creased, top_rims);
    EXPECT_FALSE(boxEdgeCrease(mesh, k_b, -1.0f, [](auto const& v) { return atY(v, 0.0); }));
    RimCounts const bottom = capRims(mesh, k_f, -1.0f, 0.0, 0.0);
    ASSERT_GT(bottom.front, 0);
    EXPECT_EQ(bottom.front_creased, 0);
    EXPECT_EQ(bottom.back_creased, bottom.back);
}

TEST(StructureMeshFrustumJoinTest, BuriedCapDoesNotSuppressTheBoxTopEdge) {
    StructurePrimitive c;
    c.kind = StructureKind::k_box;
    c.center_z_mm = 3500.0;
    c.half_x_mm = 2500.0;
    c.half_y_mm = 2500.0;
    c.half_z_mm = 500.0;
    StructureMesh const mesh = buildStructureMesh(mapWith({joinFrustum(), joinBox(), c}), 16);
    ASSERT_EQ(mesh.batches.size(), 3u);
    EXPECT_TRUE(boxEdgeCrease(mesh, k_b, 1.0f, [](auto const& v) { return atY(v, 0.0); }));
}

}  // namespace
}  // namespace unbound::render3d
