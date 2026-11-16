#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <random>
#include <utility>
#include <vector>

#include "src/unbound/render/structure_mesh.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

// buildStructureMesh for bends and joined pipe ends (structure_mesh.hpp): bend vertices on the
// solid's surface, face normals out of it, no end ring and no rim crease at a joined end, and the
// along-grid continuous across a join. Measured against structureContainsPoint, never against
// tessellation counts or exact vertex positions.
namespace unbound::render3d {
namespace {

/// \brief The explicit tessellation count these tests pass where they mean a fixed count.
constexpr int k_fixed_segments = 24;

constexpr double k_pi = std::numbers::pi;
constexpr double k_pipe_r = 6000.0;
constexpr double k_wall = 300.0;
constexpr double k_len = 20000.0;
constexpr double k_corner_r = 20000.0;

StructurePrimitive halfPipe(double cx, double cy, double yaw) {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = 6000.0;
    s.yaw_rad = yaw;
    s.radius_mm = k_pipe_r;
    s.thickness_mm = k_wall;
    s.sweep_start_rad = -k_pi / 2.0;
    s.sweep_rad = k_pi;
    s.length_mm = k_len;
    return s;
}

StructurePrimitive corner(double cx, double cy, double yaw, double bend_rad) {
    StructurePrimitive s = halfPipe(cx, cy, yaw);
    s.kind = StructureKind::k_bend;
    s.length_mm = 0.0;
    s.bend_radius_mm = k_corner_r;
    s.bend_rad = bend_rad;
    return s;
}

// The end bowl bowlEndsFor documents for `arc`'s +y end.
StructurePrimitive endBowlOf(StructurePrimitive const& arc) {
    StructurePrimitive b = arc;
    b.kind = StructureKind::k_bend;
    b.center_x_mm = arc.center_x_mm - std::sin(arc.yaw_rad) * arc.length_mm / 2.0;
    b.center_y_mm = arc.center_y_mm + std::cos(arc.yaw_rad) * arc.length_mm / 2.0;
    b.length_mm = 0.0;
    b.bend_radius_mm = 0.0;
    b.bend_rad = k_pi;
    b.sweep_start_rad = 0.0;
    b.sweep_rad = arc.sweep_rad / 2.0;
    b.grid_offset_y_mm = 0.0;
    return b;
}

GameMap mapOf(std::vector<StructurePrimitive> structures) {
    GameMap map;
    map.structures = std::move(structures);
    return map;
}

Vec3<double> asVec(std::array<float, 3> const& a) { return {a[0], a[1], a[2]}; }

// The vertices referenced by structure `i`'s batch, each once per index.
std::vector<StructureVertex> batchVertices(StructureMesh const& mesh, std::size_t i) {
    std::vector<StructureVertex> out;
    StructureBatch const& b = mesh.batches[i];
    for (std::uint32_t k = b.first_index; k < b.first_index + b.index_count; ++k) {
        out.push_back(mesh.vertices[mesh.indices[k]]);
    }
    return out;
}

std::vector<StructurePrimitive> bendShapes() {
    StructurePrimitive rounded = corner(1000.0, -2000.0, 0.4, k_pi / 2.0);
    rounded.arc_edge = ArcEdge::k_rounded;
    StructurePrimitive u_bowl = endBowlOf(halfPipe(0.0, 0.0, 0.3));
    StructurePrimitive minus_u_bowl = u_bowl;
    minus_u_bowl.sweep_start_rad = -minus_u_bowl.sweep_rad;
    minus_u_bowl.arc_edge = ArcEdge::k_rounded;
    return {corner(1000.0, -2000.0, 0.4, k_pi / 2.0), rounded, u_bowl, minus_u_bowl};
}

// Offsets filling the 0.5 mm ball: a vertex on the surface has solid and empty space within it,
// whatever the local shape (a shell, an edge, a corner of three faces).
std::vector<Vec3<double>> ballOffsets() {
    std::vector<Vec3<double>> offsets;
    std::mt19937 rng(5);
    std::uniform_real_distribution<double> c(-0.5, 0.5);
    while (offsets.size() < 400) {
        Vec3<double> const o{c(rng), c(rng), c(rng)};
        if (magnitude(o) <= 0.5) offsets.push_back(o);
    }
    return offsets;
}

bool onSurface(StructurePrimitive const& s, Vec3<double> const& p,
               std::vector<Vec3<double>> const& offsets) {
    bool inside = false;
    bool outside = false;
    for (Vec3<double> const& o : offsets) {
        (structureContainsPoint(s, p + o) ? inside : outside) = true;
        if (inside && outside) return true;
    }
    return false;
}

}  // namespace

TEST(BendMesh, EveryVertexLiesOnTheSolidsSurface) {
    std::vector<Vec3<double>> const offsets = ballOffsets();
    for (StructurePrimitive const& b : bendShapes()) {
        StructureMesh const mesh = buildStructureMesh(mapOf({b}));
        ASSERT_EQ(mesh.batches.size(), 1u);
        ASSERT_GT(mesh.batches[0].index_count, 0u);
        for (StructureVertex const& v : batchVertices(mesh, 0)) {
            Vec3<double> const p = asVec(v.position);
            EXPECT_TRUE(onSurface(b, p, offsets))
                << "R " << b.bend_radius_mm << " vertex " << p.x << ", " << p.y << ", " << p.z;
        }
    }
}

TEST(BendMesh, EveryFaceNormalPointsOutOfTheSolid) {
    for (StructurePrimitive const& b : bendShapes()) {
        StructureMesh const mesh = buildStructureMesh(mapOf({b}));
        for (StructureVertex const& v : batchVertices(mesh, 0)) {
            Vec3<double> const p = asVec(v.position);
            Vec3<double> const n = asVec(v.normal);
            EXPECT_NEAR(magnitude(n), 1.0, 1e-4);
            EXPECT_FALSE(structureContainsPoint(b, p + n * 2.0))
                << "R " << b.bend_radius_mm << " vertex " << p.x << ", " << p.y << ", " << p.z;
        }
    }
}

namespace {

// Whether some triangle of batch `i` has two vertices on the plane through `origin` with normal
// `axis` (within 0.01 mm) that share a zero edge slot: that edge is drawn as a crease.
bool hasCreaseOnPlane(StructureMesh const& mesh, std::size_t i, Vec3<double> origin,
                      Vec3<double> axis) {
    std::vector<StructureVertex> const v = batchVertices(mesh, i);
    for (std::size_t t = 0; t + 2 < v.size(); t += 3) {
        for (int a = 0; a < 3; ++a) {
            for (int b = a + 1; b < 3; ++b) {
                StructureVertex const& va = v[t + static_cast<std::size_t>(a)];
                StructureVertex const& vb = v[t + static_cast<std::size_t>(b)];
                if (std::abs(dot(asVec(va.position) - origin, axis)) > 0.01) continue;
                if (std::abs(dot(asVec(vb.position) - origin, axis)) > 0.01) continue;
                for (int k = 0; k < 4; ++k) {
                    if (va.edge_mm[static_cast<std::size_t>(k)] == 0.0f &&
                        vb.edge_mm[static_cast<std::size_t>(k)] == 0.0f) {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

// Whether some triangle of batch `i` lies wholly in that plane (an end cross-section face).
bool hasFaceInPlane(StructureMesh const& mesh, std::size_t i, Vec3<double> origin,
                    Vec3<double> axis) {
    std::vector<StructureVertex> const v = batchVertices(mesh, i);
    for (std::size_t t = 0; t + 2 < v.size(); t += 3) {
        bool all = true;
        for (std::size_t k = 0; k < 3; ++k) {
            all = all && std::abs(dot(asVec(v[t + k].position) - origin, axis)) <= 0.01;
        }
        if (all) return true;
    }
    return false;
}

}  // namespace

TEST(PipeMesh, AJoinedArcEndHasNoEndRingAndNoRimCrease) {
    StructurePrimitive open = halfPipe(0.0, 0.0, 0.0);
    StructurePrimitive joined = open;
    joined.end_joined = true;
    Vec3<double> const end{0.0, k_len / 2.0, 0.0};
    Vec3<double> const along{0.0, 1.0, 0.0};
    StructureMesh const m_open = buildStructureMesh(mapOf({open}));
    StructureMesh const m_joined = buildStructureMesh(mapOf({joined}));
    EXPECT_TRUE(hasFaceInPlane(m_open, 0, end, along));
    EXPECT_TRUE(hasCreaseOnPlane(m_open, 0, end, along));
    EXPECT_FALSE(hasFaceInPlane(m_joined, 0, end, along));
    EXPECT_FALSE(hasCreaseOnPlane(m_joined, 0, end, along));
    EXPECT_LT(m_joined.batches[0].index_count, m_open.batches[0].index_count);
    // The other end keeps both.
    Vec3<double> const start{0.0, -k_len / 2.0, 0.0};
    EXPECT_TRUE(hasFaceInPlane(m_joined, 0, start, along));
    EXPECT_TRUE(hasCreaseOnPlane(m_joined, 0, start, along));
}

TEST(PipeMesh, AJoinedBendEndHasNoEndCrossSectionAndNoRimCrease) {
    StructurePrimitive open = corner(0.0, 0.0, 0.0, k_pi / 2.0);
    StructurePrimitive joined = open;
    joined.end_joined = true;
    // phi = bend_rad = pi/2: the plane x = 0 (normal along x); phi = 0: the plane y = 0.
    Vec3<double> const origin{0.0, 0.0, 0.0};
    StructureMesh const m_open = buildStructureMesh(mapOf({open}));
    StructureMesh const m_joined = buildStructureMesh(mapOf({joined}));
    EXPECT_TRUE(hasFaceInPlane(m_open, 0, origin, {1.0, 0.0, 0.0}));
    EXPECT_TRUE(hasCreaseOnPlane(m_open, 0, origin, {1.0, 0.0, 0.0}));
    EXPECT_FALSE(hasFaceInPlane(m_joined, 0, origin, {1.0, 0.0, 0.0}));
    EXPECT_FALSE(hasCreaseOnPlane(m_joined, 0, origin, {1.0, 0.0, 0.0}));
    EXPECT_TRUE(hasFaceInPlane(m_joined, 0, origin, {0.0, 1.0, 0.0}));
    EXPECT_LT(m_joined.batches[0].index_count, m_open.batches[0].index_count);
}

namespace {

// Every pair of coincident vertices (within 0.01 mm) between batches `a` and `b` agrees on the
// along-grid coordinate within 0.01 mm; returns how many pairs were compared.
int expectAlongGridContinues(StructureMesh const& mesh, std::size_t a, std::size_t b) {
    std::vector<StructureVertex> const va = batchVertices(mesh, a);
    std::vector<StructureVertex> const vb = batchVertices(mesh, b);
    int pairs = 0;
    for (StructureVertex const& p : va) {
        for (StructureVertex const& q : vb) {
            if (magnitude(asVec(p.position) - asVec(q.position)) > 0.01) continue;
            ++pairs;
            EXPECT_NEAR(p.local_position[1], q.local_position[1], 0.01)
                << "at " << p.position[0] << ", " << p.position[1] << ", " << p.position[2];
        }
    }
    return pairs;
}

}  // namespace

TEST(PipeMesh, TheAlongGridContinuesFromAnArcIntoItsCorner) {
    StructurePrimitive a = halfPipe(0.0, 0.0, 0.0);
    a.grid_offset_y_mm = 250.0;
    a.end_joined = true;
    StructurePrimitive c = corner(-k_corner_r, k_len / 2.0, 0.0, k_pi / 2.0);
    c.start_joined = true;
    c.grid_offset_y_mm = k_len / 2.0 + a.grid_offset_y_mm;  // the arc's end coordinate
    StructureMesh const mesh = buildStructureMesh(mapOf({a, c}));
    EXPECT_GT(expectAlongGridContinues(mesh, 0, 1), 0);
}

TEST(PipeMesh, TheAlongGridContinuesFromAnArcIntoItsEndBowl) {
    StructurePrimitive a = halfPipe(1000.0, 2000.0, 0.3);
    a.grid_offset_y_mm = 250.0;
    a.end_joined = true;
    StructurePrimitive b = endBowlOf(a);
    b.start_joined = true;
    b.end_joined = true;
    b.grid_offset_y_mm = k_len / 2.0 + a.grid_offset_y_mm;  // the arc's end coordinate
    StructureMesh const mesh = buildStructureMesh(mapOf({a, b}));
    EXPECT_GT(expectAlongGridContinues(mesh, 0, 1), 0);
}

namespace {

// The start bowl bowlEndsFor documents for `arc`'s -y end (its section on the -u side).
StructurePrimitive startBowlOf(StructurePrimitive const& arc) {
    StructurePrimitive b = endBowlOf(arc);
    b.center_x_mm = arc.center_x_mm + std::sin(arc.yaw_rad) * arc.length_mm / 2.0;
    b.center_y_mm = arc.center_y_mm - std::cos(arc.yaw_rad) * arc.length_mm / 2.0;
    b.sweep_start_rad = -b.sweep_rad;
    return b;
}

}  // namespace

TEST(PipeMesh, TheAlongGridContinuesThroughBothBowlsOfAnArc) {
    StructurePrimitive a = halfPipe(1000.0, 2000.0, 0.3);
    a.grid_offset_y_mm = 250.0;
    a.start_joined = true;
    a.end_joined = true;
    StructurePrimitive start = startBowlOf(a);
    StructurePrimitive end = endBowlOf(a);
    for (StructurePrimitive* b : {&start, &end}) b->start_joined = b->end_joined = true;
    start.grid_offset_y_mm = -k_len / 2.0 + a.grid_offset_y_mm;  // the arc's start coordinate
    end.grid_offset_y_mm = k_len / 2.0 + a.grid_offset_y_mm;
    StructureMesh const mesh = buildStructureMesh(mapOf({start, a, end}));
    EXPECT_GT(expectAlongGridContinues(mesh, 0, 1), 0);
    EXPECT_GT(expectAlongGridContinues(mesh, 1, 2), 0);
}

TEST(PipeMesh, AJoinedBowlHasNoEndCrossSectionAndNoRimCreaseAtItsJoinPlane) {
    StructurePrimitive const a = halfPipe(1000.0, 2000.0, 0.3);
    Vec3<double> const along{-std::sin(a.yaw_rad), std::cos(a.yaw_rad), 0.0};
    for (StructurePrimitive open : {startBowlOf(a), endBowlOf(a)}) {
        StructurePrimitive joined = open;
        joined.start_joined = joined.end_joined = true;
        Vec3<double> const origin{open.center_x_mm, open.center_y_mm, 0.0};
        StructureMesh const m_open = buildStructureMesh(mapOf({open}));
        StructureMesh const m_joined = buildStructureMesh(mapOf({joined}));
        EXPECT_TRUE(hasFaceInPlane(m_open, 0, origin, along)) << open.sweep_start_rad;
        EXPECT_TRUE(hasCreaseOnPlane(m_open, 0, origin, along)) << open.sweep_start_rad;
        EXPECT_FALSE(hasFaceInPlane(m_joined, 0, origin, along)) << open.sweep_start_rad;
        EXPECT_FALSE(hasCreaseOnPlane(m_joined, 0, origin, along)) << open.sweep_start_rad;
    }
}

namespace {

// Positions of batch `i`'s vertices lying on the plane through `origin` with normal `axis`.
std::vector<Vec3<double>> verticesOnPlane(StructureMesh const& mesh, std::size_t i,
                                          Vec3<double> origin, Vec3<double> axis) {
    std::vector<Vec3<double>> out;
    for (StructureVertex const& v : batchVertices(mesh, i)) {
        if (std::abs(dot(asVec(v.position) - origin, axis)) <= 0.01)
            out.push_back(asVec(v.position));
    }
    return out;
}

// Whether every point of `from` has a point of `to` at the same position (within float rounding).
bool everyPointMatched(std::vector<Vec3<double>> const& from, std::vector<Vec3<double>> const& to) {
    for (Vec3<double> const& p : from) {
        bool found = false;
        for (Vec3<double> const& q : to) {
            if (magnitude(p - q) <= 0.01) {
                found = true;
                break;
            }
        }
        if (!found) return false;
    }
    return true;
}

}  // namespace

TEST(PipeMesh, AJoinedBowlsJoinPlaneVerticesAreTheArcEndRimsAtAnEvenSegmentCount) {
    for (int segments : {k_fixed_segments, 8}) {
        StructurePrimitive a = halfPipe(1000.0, 2000.0, 0.3);
        a.start_joined = a.end_joined = true;
        StructurePrimitive start = startBowlOf(a);
        StructurePrimitive end = endBowlOf(a);
        for (StructurePrimitive* b : {&start, &end}) b->start_joined = b->end_joined = true;
        StructureMesh const mesh = buildStructureMesh(mapOf({start, a, end}), segments);
        Vec3<double> const along{-std::sin(a.yaw_rad), std::cos(a.yaw_rad), 0.0};
        for (std::size_t bowl : {std::size_t{0}, std::size_t{2}}) {
            StructurePrimitive const& b = bowl == 0 ? start : end;
            Vec3<double> const origin{b.center_x_mm, b.center_y_mm, 0.0};
            std::vector<Vec3<double>> const bowl_pts = verticesOnPlane(mesh, bowl, origin, along);
            std::vector<Vec3<double>> const arc_pts = verticesOnPlane(mesh, 1, origin, along);
            ASSERT_FALSE(bowl_pts.empty()) << segments << " bowl " << bowl;
            ASSERT_FALSE(arc_pts.empty()) << segments << " bowl " << bowl;
            EXPECT_TRUE(everyPointMatched(bowl_pts, arc_pts)) << segments << " bowl " << bowl;
            EXPECT_TRUE(everyPointMatched(arc_pts, bowl_pts)) << segments << " bowl " << bowl;
        }
    }
}

// Rule mode: the bowls' section points are the arc's end rim points with no count passed.
TEST(PipeMesh, AJoinedBowlsJoinPlaneVerticesAreTheArcEndRimsInRuleMode) {
    StructurePrimitive a = halfPipe(1000.0, 2000.0, 0.3);
    a.start_joined = a.end_joined = true;
    StructurePrimitive start = startBowlOf(a);
    StructurePrimitive end = endBowlOf(a);
    for (StructurePrimitive* b : {&start, &end}) b->start_joined = b->end_joined = true;
    StructureMesh const mesh = buildStructureMesh(mapOf({start, a, end}));
    Vec3<double> const along{-std::sin(a.yaw_rad), std::cos(a.yaw_rad), 0.0};
    for (std::size_t bowl : {std::size_t{0}, std::size_t{2}}) {
        StructurePrimitive const& b = bowl == 0 ? start : end;
        Vec3<double> const origin{b.center_x_mm, b.center_y_mm, 0.0};
        std::vector<Vec3<double>> const bowl_pts = verticesOnPlane(mesh, bowl, origin, along);
        std::vector<Vec3<double>> const arc_pts = verticesOnPlane(mesh, 1, origin, along);
        ASSERT_FALSE(bowl_pts.empty()) << "bowl " << bowl;
        ASSERT_FALSE(arc_pts.empty()) << "bowl " << bowl;
        EXPECT_TRUE(everyPointMatched(bowl_pts, arc_pts)) << "bowl " << bowl;
        EXPECT_TRUE(everyPointMatched(arc_pts, bowl_pts)) << "bowl " << bowl;
    }
}

TEST(PipeMesh, ASlopedArcsVerticesLieOnItsShearedSolid) {
    StructurePrimitive arc = halfPipe(0.0, 0.0, 0.5);
    arc.slope = 1.0 / 3.0;
    StructureMesh const mesh = buildStructureMesh(mapOf({arc}));
    ASSERT_GT(mesh.batches[0].index_count, 0u);
    std::vector<Vec3<double>> const offsets = ballOffsets();
    for (StructureVertex const& v : batchVertices(mesh, 0)) {
        Vec3<double> const p = asVec(v.position);
        Vec3<double> const n = asVec(v.normal);
        EXPECT_FALSE(structureContainsPoint(arc, p + n * 2.0)) << p.x << ", " << p.y << ", " << p.z;
        EXPECT_TRUE(onSurface(arc, p, offsets)) << p.x << ", " << p.y << ", " << p.z;
    }
}

}  // namespace unbound::render3d
