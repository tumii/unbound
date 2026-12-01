/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <map>
#include <numbers>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/animation/thruster_mount.hpp"
#include "src/unbound/render/arm_mesh.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/flag_mesh.hpp"
#include "src/unbound/render/loft_mesh.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "src/unbound/render/mount_mesh.hpp"
#include "src/unbound/render/suit_mesh.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"

// The round parts' segment counts at both mesh qualities, against loft_mesh.hpp, arm_mesh.hpp,
// mount_mesh.hpp, suit_mesh.hpp (buildThrusterOrb) and flag_mesh.hpp: the documented counts, finer
// at k_ultra, hard-edged parts unchanged, the default k_high; and a smoke over every suit and
// faction as the renderer builds them.
namespace unbound::render3d {
namespace {

using render::Faction;
using render::MeshQuality;
using P3 = std::array<double, 3>;

constexpr std::array<MeshQuality, 2> k_qualities = {MeshQuality::k_high, MeshQuality::k_ultra};
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<Faction, 3> k_factions = {Faction::k_merc, Faction::k_core, Faction::k_deep};
constexpr FrameOffsetMm k_joint{.right = 12 * mm, .forward = -40 * mm, .up = 1300 * mm};
constexpr double k_eps = 1e-3;

P3 pos(EntityVertex const& v) { return {v.position[0], v.position[1], v.position[2]}; }
double norm(P3 const& p) { return std::sqrt((p[0] * p[0]) + (p[1] * p[1]) + (p[2] * p[2])); }
std::size_t triangles(EntityMeshData const& m) { return m.indices.size() / 3; }

std::tuple<long, long, long> key(P3 const& p) {
    return {std::lround(p[0] * 1e4), std::lround(p[1] * 1e4), std::lround(p[2] * 1e4)};
}

// Closed: every directed edge (by welded position) is matched by as many reversed ones.
bool closedByPosition(EntityMeshData const& mesh) {
    std::map<std::pair<std::tuple<long, long, long>, std::tuple<long, long, long>>, int> edges;
    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        for (std::size_t e = 0; e < 3; ++e) {
            auto const a = key(pos(mesh.vertices[mesh.indices[t + e]]));
            auto const b = key(pos(mesh.vertices[mesh.indices[t + ((e + 1) % 3)]]));
            if (a == b) continue;
            ++edges[{a, b}];
        }
    }
    for (auto const& [edge, count] : edges) {
        auto const it = edges.find({edge.second, edge.first});
        if (it == edges.end() || it->second != count) return false;
    }
    return !edges.empty();
}

double signedVolume(EntityMeshData const& mesh) {
    double v = 0.0;
    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        P3 const a = pos(mesh.vertices[mesh.indices[t]]);
        P3 const b = pos(mesh.vertices[mesh.indices[t + 1]]);
        P3 const c = pos(mesh.vertices[mesh.indices[t + 2]]);
        v += (a[0] * ((b[1] * c[2]) - (b[2] * c[1]))) - (a[1] * ((b[0] * c[2]) - (b[2] * c[0]))) +
             (a[2] * ((b[0] * c[1]) - (b[1] * c[0])));
    }
    return v / 6.0;
}

void expectClosedOutward(EntityMeshData const& m) {
    EXPECT_TRUE(closedByPosition(m));
    EXPECT_GT(signedVolume(m), 0.0);
}

void expectValidIndices(EntityMeshData const& m) {
    ASSERT_FALSE(m.vertices.empty());
    ASSERT_FALSE(m.indices.empty());
    EXPECT_EQ(m.indices.size() % 3, 0u);
    for (auto const i : m.indices) ASSERT_LT(i, m.vertices.size());
}

void expectSameMesh(EntityMeshData const& a, EntityMeshData const& b) {
    ASSERT_EQ(a.vertices.size(), b.vertices.size());
    EXPECT_EQ(a.indices, b.indices);
    for (std::size_t i = 0; i < a.vertices.size(); ++i) {
        EXPECT_EQ(a.vertices[i].position, b.vertices[i].position) << i;
        EXPECT_EQ(a.vertices[i].normal, b.vertices[i].normal) << i;
        EXPECT_EQ(a.vertices[i].tone, b.vertices[i].tone) << i;
    }
}

LoftRing circle(float z, float r) { return {{0, 0, z}, {r, 0, 0}, {0, r, 0}}; }

// --- loftSegments ---

TEST(LoftSegmentsTest, RingsOfMixedRadiiTakeTheCountOfTheLargest) {
    std::array<LoftRing, 3> const rings = {circle(0, 6.0f), circle(10, 40.0f), circle(20, 15.0f)};
    for (MeshQuality const q : k_qualities) {
        EXPECT_EQ(loftSegments(rings, q), render::segmentsAround(40.0, q));
    }
}

TEST(LoftSegmentsTest, AnEllipseCountsItsLongerAxis) {
    std::array<LoftRing, 2> const rings = {LoftRing{{0, 0, 0}, {5, 0, 0}, {0, 400, 0}},
                                           LoftRing{{0, 0, 9}, {300, 0, 0}, {0, 4, 0}}};
    for (MeshQuality const q : k_qualities) {
        EXPECT_EQ(loftSegments(rings, q), render::segmentsAround(400.0, q));
    }
}

TEST(LoftSegmentsTest, AnEmptySpanGivesTheFewestSegments) {
    for (MeshQuality const q : k_qualities) {
        EXPECT_EQ(loftSegments(std::span<LoftRing const>{}, q), render::k_mesh_min_segments);
    }
}

TEST(LoftSegmentsTest, ALoftAtThatCountFollowsBuildLoftsFormula) {
    std::array<LoftRing, 3> const rings = {circle(0, 20.0f), circle(10, 30.0f), circle(20, 25.0f)};
    for (MeshQuality const q : k_qualities) {
        int const s = loftSegments(rings, q);
        EntityMeshData const m = buildLoft(rings, s, MeshTone::k_primary);
        auto const su = static_cast<std::size_t>(s);
        EXPECT_EQ(m.vertices.size(), (rings.size() * su) + 2);
        EXPECT_EQ(triangles(m), (2 * su * (rings.size() - 1)) + (2 * su));
        expectClosedOutward(m);
    }
}

// --- buildArmSegmentMesh, buildArmBallMesh, armMeshSet ---

constexpr double k_arm_r = 30.0;

TEST(ArmSegmentQualityTest, UltraHasMoreTrianglesAndStaysClosedInsideTheCylinder) {
    for (double const length : {10.0 * k_arm_r, 1.2 * k_arm_r}) {
        SCOPED_TRACE(length);
        EntityMeshData const high = buildArmSegmentMesh(length, k_arm_r, MeshQuality::k_high);
        EntityMeshData const ultra = buildArmSegmentMesh(length, k_arm_r, MeshQuality::k_ultra);
        EXPECT_GT(triangles(ultra), triangles(high));
        expectClosedOutward(ultra);
        for (EntityVertex const& v : ultra.vertices) {
            P3 const p = pos(v);
            EXPECT_LE(std::hypot(p[0], p[1]), k_arm_r + k_eps);
            EXPECT_GE(p[2], -k_eps);
            EXPECT_LE(p[2], length + k_eps);
        }
    }
}

TEST(ArmSegmentQualityTest, TheDefaultIsHigh) {
    expectSameMesh(buildArmSegmentMesh(10.0 * k_arm_r, k_arm_r),
                   buildArmSegmentMesh(10.0 * k_arm_r, k_arm_r, MeshQuality::k_high));
}

TEST(ArmBallQualityTest, HasTheDocumentedRingsAndPointsOnTheSphereAtBothLevels) {
    for (MeshQuality const q : k_qualities) {
        for (double const radius : {12.0, 33.0, 120.0}) {
            SCOPED_TRACE(radius);
            EntityMeshData const m = buildArmBallMesh(radius, q);
            auto const s = static_cast<std::size_t>(render::segmentsAround(radius, q));
            auto const rings =
                static_cast<std::size_t>(render::bandsOverArc(radius, std::numbers::pi, q) + 1);
            EXPECT_EQ(m.vertices.size(), (rings * s) + 2);
            EXPECT_EQ(triangles(m), 2 * s * rings);
            for (EntityVertex const& v : m.vertices) EXPECT_NEAR(norm(pos(v)), radius, k_eps);
            expectClosedOutward(m);
        }
    }
}

TEST(ArmBallQualityTest, UltraHasMoreTrianglesAndTheDefaultIsHigh) {
    EXPECT_GT(triangles(buildArmBallMesh(33.0, MeshQuality::k_ultra)),
              triangles(buildArmBallMesh(33.0, MeshQuality::k_high)));
    expectSameMesh(buildArmBallMesh(33.0), buildArmBallMesh(33.0, MeshQuality::k_high));
}

TEST(ArmMeshSetQualityTest, BlocksAreIdenticalAndSegmentsAndBallsFinerAtUltra) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        ArmMeshSet const high = armMeshSet(suit, MeshQuality::k_high);
        ArmMeshSet const ultra = armMeshSet(suit, MeshQuality::k_ultra);
        ASSERT_EQ(ultra.blocks.size(), high.blocks.size());
        for (std::size_t i = 0; i < high.blocks.size(); ++i) {
            EXPECT_EQ(ultra.blocks[i].half_mm, high.blocks[i].half_mm);
            expectSameMesh(ultra.blocks[i].mesh, high.blocks[i].mesh);
        }
        ASSERT_EQ(ultra.segments.size(), high.segments.size());
        for (std::size_t i = 0; i < high.segments.size(); ++i) {
            EXPECT_GT(triangles(ultra.segments[i].mesh), triangles(high.segments[i].mesh));
        }
        ASSERT_EQ(ultra.balls.size(), high.balls.size());
        for (std::size_t i = 0; i < high.balls.size(); ++i) {
            EXPECT_GT(triangles(ultra.balls[i].mesh), triangles(high.balls[i].mesh));
        }
    }
}

TEST(ArmMeshSetQualityTest, TheDefaultIsHigh) {
    for (suit::SuitType const suit : k_suits) {
        ArmMeshSet const plain = armMeshSet(suit);
        ArmMeshSet const high = armMeshSet(suit, MeshQuality::k_high);
        ASSERT_EQ(plain.segments.size(), high.segments.size());
        for (std::size_t i = 0; i < high.segments.size(); ++i) {
            expectSameMesh(plain.segments[i].mesh, high.segments[i].mesh);
        }
        ASSERT_EQ(plain.balls.size(), high.balls.size());
        for (std::size_t i = 0; i < high.balls.size(); ++i) {
            expectSameMesh(plain.balls[i].mesh, high.balls[i].mesh);
        }
    }
}

// --- buildTubeMesh, buildArmSocketMesh ---

TEST(TubeMeshQualityTest, TwoRingsOfTheRadiusCountAtBothLevels) {
    P3 const from{0, 0, 0};
    P3 const to{0, 0, 80};
    for (MeshQuality const q : k_qualities) {
        for (double const radius : {4.0, 15.0, 60.0}) {
            SCOPED_TRACE(radius);
            EntityMeshData const m = buildTubeMesh(from, to, radius, k_joint, q);
            auto const s = static_cast<std::size_t>(render::segmentsAround(radius, q));
            EXPECT_EQ(m.vertices.size(), (2 * s) + 2);
            EXPECT_EQ(triangles(m), 4 * s);
            expectClosedOutward(m);
        }
    }
}

TEST(TubeMeshQualityTest, UltraHasMoreTrianglesAndTheDefaultIsHigh) {
    P3 const from{10, -200, 1250};
    P3 const to{60, -230, 1310};
    EXPECT_GT(triangles(buildTubeMesh(from, to, 15.0, k_joint, MeshQuality::k_ultra)),
              triangles(buildTubeMesh(from, to, 15.0, k_joint, MeshQuality::k_high)));
    expectSameMesh(buildTubeMesh(from, to, 15.0, k_joint),
                   buildTubeMesh(from, to, 15.0, k_joint, MeshQuality::k_high));
}

TEST(ArmSocketMeshQualityTest, UltraIsFinerOnTheSameProfileAndTheDefaultIsHigh) {
    for (suit::SuitType const suit : k_suits) {
        for (ArmSocket const& s : armSockets(suit)) {
            SCOPED_TRACE(suit::name(suit));
            EntityMeshData const high = buildArmSocketMesh(s, k_joint, MeshQuality::k_high);
            EntityMeshData const ultra = buildArmSocketMesh(s, k_joint, MeshQuality::k_ultra);
            EXPECT_GT(triangles(ultra), triangles(high));
            expectClosedOutward(ultra);
            for (EntityVertex const& v : ultra.vertices) {
                double const r = static_cast<double>(k_joint.right.numerical_value_in(mm));
                double const f = static_cast<double>(k_joint.forward.numerical_value_in(mm));
                double const u = static_cast<double>(k_joint.up.numerical_value_in(mm));
                EXPECT_LE(std::fabs(armSocketOutsideMm(s, v.position[0] + r, v.position[2] + f,
                                                       v.position[1] + u)),
                          k_eps);
            }
            expectSameMesh(buildArmSocketMesh(s, k_joint), high);
        }
    }
}

// --- buildThrusterOrb ---

TEST(ThrusterOrbQualityTest, UltraIsFinerClosedAndWithinTheRadius) {
    for (float const r : {12.5f, 35.0f, 45.0f}) {
        SCOPED_TRACE(r);
        EntityMeshData const high = buildThrusterOrb(r, MeshQuality::k_high);
        EntityMeshData const ultra = buildThrusterOrb(r, MeshQuality::k_ultra);
        EXPECT_GT(triangles(ultra), triangles(high));
        expectValidIndices(ultra);
        EXPECT_TRUE(closedByPosition(ultra));
        for (EntityVertex const& v : ultra.vertices) {
            EXPECT_LE(norm(pos(v)), static_cast<double>(r) + k_eps);
        }
    }
}

TEST(ThrusterOrbQualityTest, TheDefaultIsHighAndANonPositiveRadiusIsEmptyAtUltra) {
    expectSameMesh(buildThrusterOrb(40.0f), buildThrusterOrb(40.0f, MeshQuality::k_high));
    EXPECT_TRUE(buildThrusterOrb(0.0f, MeshQuality::k_ultra).vertices.empty());
    EXPECT_TRUE(buildThrusterOrb(0.0f, MeshQuality::k_ultra).indices.empty());
}

TEST(ThrusterOrbQualityTest, HasTheDocumentedVertexCountAtBothLevels) {
    double const h = k_pod_rim_height_share;
    double const rim_angle = std::atan2(k_pod_outlet_radius_share, k_pod_cut_center_share - h);
    for (MeshQuality const q : k_qualities) {
        for (float const r : {12.5f, 35.0f, 45.0f}) {
            SCOPED_TRACE(r);
            double const rd = r;
            auto const s = static_cast<std::size_t>(render::segmentsAround(rd, q));
            auto const b = static_cast<std::size_t>(
                render::bandsOverArc(rd, std::numbers::pi - std::acos(h), q));
            auto const d = static_cast<std::size_t>(
                render::bandsOverArc(k_pod_cut_radius_share * rd, rim_angle, q));
            EXPECT_EQ(buildThrusterOrb(r, q).vertices.size(), (s * b) + 1 + (s * d) + 1);
        }
    }
}

TEST(ThrusterOrbQualityTest, IsWoundOutwardAtUltra) {
    for (float const r : {12.5f, 35.0f, 45.0f}) {
        EXPECT_GT(signedVolume(buildThrusterOrb(r, MeshQuality::k_ultra)), 0.0) << r;
    }
}

// --- buildFlagMesh ---

TEST(FlagMeshQualityTest, TheMercFlagIsTheSameAtBothLevels) {
    expectSameMesh(buildFlagMesh(Faction::k_merc, MeshQuality::k_ultra),
                   buildFlagMesh(Faction::k_merc, MeshQuality::k_high));
}

TEST(FlagMeshQualityTest, CoreAndDeepFlagsHaveMoreTrianglesAtUltra) {
    for (Faction const f : {Faction::k_core, Faction::k_deep}) {
        SCOPED_TRACE(static_cast<int>(f));
        EntityMeshData const ultra = buildFlagMesh(f, MeshQuality::k_ultra);
        expectValidIndices(ultra);
        EXPECT_GT(triangles(ultra), triangles(buildFlagMesh(f, MeshQuality::k_high)));
    }
}

TEST(FlagMeshQualityTest, EveryFlagIsClosedByPositionAndOutwardAtBothLevels) {
    for (MeshQuality const q : k_qualities) {
        for (Faction const f : k_factions) {
            SCOPED_TRACE(static_cast<int>(f));
            EntityMeshData const m = buildFlagMesh(f, q);
            expectValidIndices(m);
            expectClosedOutward(m);
        }
    }
}

TEST(FlagMeshQualityTest, TheDefaultIsHigh) {
    for (Faction const f : k_factions) {
        expectSameMesh(buildFlagMesh(f), buildFlagMesh(f, MeshQuality::k_high));
    }
}

// --- Smoke: the round parts as the renderer's mesh upload builds them, at k_high ---

TEST(RoundPartsSmokeTest, EverySuitsArmsAndOrbAndEveryFlagBuildNonEmptyAndClosed) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        ArmMeshSet const arms = armMeshSet(suit, MeshQuality::k_high);
        ASSERT_FALSE(arms.segments.empty());
        ASSERT_FALSE(arms.balls.empty());
        for (auto const& s : arms.segments) {
            expectValidIndices(s.mesh);
            EXPECT_TRUE(closedByPosition(s.mesh));
        }
        for (auto const& b : arms.balls) {
            expectValidIndices(b.mesh);
            EXPECT_TRUE(closedByPosition(b.mesh));
        }
        float const r =
            static_cast<float>(suitThrusters(suit).front().radius.numerical_value_in(mm));
        EntityMeshData const orb = buildThrusterOrb(r, MeshQuality::k_high);
        expectValidIndices(orb);
        EXPECT_TRUE(closedByPosition(orb));
    }
    for (Faction const f : k_factions) {
        SCOPED_TRACE(static_cast<int>(f));
        EntityMeshData const flag = buildFlagMesh(f, MeshQuality::k_high);
        expectValidIndices(flag);
        EXPECT_TRUE(closedByPosition(flag));
    }
}

}  // namespace
}  // namespace unbound::render3d
