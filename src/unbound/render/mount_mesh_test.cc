// mount_mesh.hpp: the tube and arm-socket meshes against the exact solids of
// animation/thruster_mount.hpp, from the header's Doxygen.

#include "src/unbound/render/mount_mesh.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <tuple>
#include <vector>

#include "src/unbound/animation/pack_shell.hpp"
#include "src/unbound/animation/thruster_mount.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/suit_mesh.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

namespace unbound::render3d {
namespace {

using V3 = std::array<double, 3>;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr FrameOffsetMm k_joint{.right = 12 * mm, .forward = -40 * mm, .up = 1300 * mm};
constexpr double k_surface_tol = 1e-3;

V3 sub(V3 const& a, V3 const& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
V3 add(V3 const& a, V3 const& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
V3 scale(V3 const& a, double s) { return {a[0] * s, a[1] * s, a[2] * s}; }
double dotV(V3 const& a, V3 const& b) { return (a[0] * b[0]) + (a[1] * b[1]) + (a[2] * b[2]); }
double norm(V3 const& a) { return std::sqrt(dotV(a, a)); }
V3 crossV(V3 const& a, V3 const& b) {
    return {(a[1] * b[2]) - (a[2] * b[1]), (a[2] * b[0]) - (a[0] * b[2]),
            (a[0] * b[1]) - (a[1] * b[0])};
}

/// \brief Mesh vertex `v` (`(right, up, forward)` in the bone frame of rest joint `joint`) as a
///   body-frame point `(right, forward, up)`.
V3 bodyPoint(EntityVertex const& v, FrameOffsetMm joint) {
    return {v.position[0] + static_cast<double>(joint.right.numerical_value_in(mm)),
            v.position[2] + static_cast<double>(joint.forward.numerical_value_in(mm)),
            v.position[1] + static_cast<double>(joint.up.numerical_value_in(mm))};
}

double signedVolume(EntityMeshData const& m) {
    double vol = 0.0;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        auto const p = [&](std::size_t k) {
            auto const& q = m.vertices[m.indices[t + k]].position;
            return V3{q[0], q[1], q[2]};
        };
        vol += dotV(p(0), crossV(p(1), p(2))) / 6.0;
    }
    return vol;
}

std::size_t toneCount(EntityMeshData const& m, MeshTone tone) {
    return static_cast<std::size_t>(
        std::count_if(m.vertices.begin(), m.vertices.end(),
                      [&](auto const& v) { return v.tone == static_cast<std::uint32_t>(tone); }));
}

void expectWellFormed(EntityMeshData const& m) {
    ASSERT_FALSE(m.vertices.empty());
    ASSERT_EQ(m.indices.size() % 3, 0u);
    for (std::uint32_t const i : m.indices) ASSERT_LT(i, m.vertices.size());
    for (EntityVertex const& v : m.vertices) {
        V3 const n{v.normal[0], v.normal[1], v.normal[2]};
        EXPECT_NEAR(norm(n), 1.0, 1e-4);
    }
    EXPECT_GT(signedVolume(m), 0.0) << "counter-clockwise seen from outside";
}

std::vector<ThrusterStalk> allStalks() {
    std::vector<ThrusterStalk> out;
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterStalk const& m : thrusterStalks(suit)) out.push_back(m);
    }
    return out;
}

// --- buildTubeMesh ---

double segmentDistance(V3 const& p, V3 const& a, V3 const& b) {
    V3 const ab = sub(b, a);
    double const t = std::clamp(dotV(sub(p, a), ab) / dotV(ab, ab), 0.0, 1.0);
    return norm(sub(p, add(a, scale(ab, t))));
}

TEST(BuildTubeMeshTest, IsAClosedPrimaryTubeWithinItsRadiusOfTheSegment) {
    for (auto const& [from, to, radius] : {std::tuple{V3{10, -200, 1250}, V3{60, -230, 1310}, 9.0},
                                           std::tuple{V3{0, 0, 0}, V3{0, 0, 80}, 15.0},
                                           std::tuple{V3{-40, 5, 900}, V3{-40, 90, 900}, 4.0}}) {
        EntityMeshData const mesh = buildTubeMesh(from, to, radius, k_joint);
        expectWellFormed(mesh);
        EXPECT_EQ(toneCount(mesh, MeshTone::k_primary), mesh.vertices.size());
        double far = 0.0;
        for (EntityVertex const& v : mesh.vertices) {
            double const d = segmentDistance(bodyPoint(v, k_joint), from, to);
            EXPECT_LE(d, radius + k_surface_tol);
            far = std::max(far, d);
        }
        EXPECT_NEAR(far, radius, k_surface_tol) << "the rings lie on the radius";
    }
}

TEST(BuildTubeMeshTest, EveryStalkOfTheRowsBuilds) {
    for (ThrusterStalk const& m : allStalks()) {
        EntityMeshData const mesh = buildTubeMesh(m.from, m.to, m.radius_mm, k_joint);
        expectWellFormed(mesh);
        for (EntityVertex const& v : mesh.vertices) {
            EXPECT_LE(segmentDistance(bodyPoint(v, k_joint), m.from, m.to),
                      m.radius_mm + k_surface_tol);
        }
    }
}

// --- buildArmSocketMesh ---

TEST(BuildArmSocketMeshTest, IsAClosedPrimaryCupOnTheSocketsProfile) {
    for (suit::SuitType const suit : k_suits) {
        for (ArmSocket const& s : armSockets(suit)) {
            EntityMeshData const mesh = buildArmSocketMesh(s, k_joint);
            expectWellFormed(mesh);
            EXPECT_EQ(toneCount(mesh, MeshTone::k_primary), mesh.vertices.size());
            for (EntityVertex const& v : mesh.vertices) {
                V3 const p = bodyPoint(v, k_joint);
                EXPECT_LE(std::fabs(armSocketOutsideMm(s, p[0], p[1], p[2])), k_surface_tol)
                    << suit::name(suit);
            }
        }
    }
}

// --- buildPackShellMesh ---

TEST(BuildPackShellMeshTest, IsAClosedPrimaryMeshOnTheShellsZeroSetWithinTheVertexMaximum) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        EntityMeshData const mesh = buildPackShellMesh(suit, k_joint);
        expectWellFormed(mesh);
        EXPECT_LE(mesh.vertices.size(), k_suit_mesh_vertex_max);
        EXPECT_EQ(toneCount(mesh, MeshTone::k_primary), mesh.vertices.size());
        for (EntityVertex const& v : mesh.vertices) {
            V3 const p = bodyPoint(v, k_joint);
            EXPECT_LE(std::fabs(packShellOutsideMm(suit, p[0], p[1], p[2])),
                      k_pack_cell_mm + k_surface_tol);
        }
    }
}

TEST(BuildPackShellMeshTest, TheJointOnlyShiftsTheVertices) {
    constexpr FrameOffsetMm k_origin{};
    for (suit::SuitType const suit : k_suits) {
        EntityMeshData const a = buildPackShellMesh(suit, k_origin);
        EntityMeshData const b = buildPackShellMesh(suit, k_joint);
        // The same body-frame shell: the extents of the vertices moved back agree.
        auto extents = [](EntityMeshData const& m, FrameOffsetMm joint) {
            std::array<V3, 2> box{V3{1e9, 1e9, 1e9}, V3{-1e9, -1e9, -1e9}};
            for (EntityVertex const& v : m.vertices) {
                V3 const p = bodyPoint(v, joint);
                for (int k = 0; k < 3; ++k) {
                    box[0][k] = std::min(box[0][k], p[k]);
                    box[1][k] = std::max(box[1][k], p[k]);
                }
            }
            return box;
        };
        std::array<V3, 2> const ea = extents(a, k_origin);
        std::array<V3, 2> const eb = extents(b, k_joint);
        for (int e = 0; e < 2; ++e) {
            for (int k = 0; k < 3; ++k) EXPECT_NEAR(ea[e][k], eb[e][k], 1e-2) << suit::name(suit);
        }
    }
}

TEST(BuildPackShellMeshTest, IsDeterministic) {
    for (suit::SuitType const suit : k_suits) {
        EntityMeshData const a = buildPackShellMesh(suit, k_joint);
        EntityMeshData const b = buildPackShellMesh(suit, k_joint);
        ASSERT_EQ(a.vertices.size(), b.vertices.size());
        EXPECT_EQ(a.indices, b.indices);
        for (std::size_t i = 0; i < a.vertices.size(); ++i) {
            EXPECT_EQ(a.vertices[i].position, b.vertices[i].position);
            EXPECT_EQ(a.vertices[i].normal, b.vertices[i].normal);
            EXPECT_EQ(a.vertices[i].tone, b.vertices[i].tone);
        }
    }
}

}  // namespace
}  // namespace unbound::render3d
