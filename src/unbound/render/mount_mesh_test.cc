// mount_mesh.hpp (PLAN-compact-pods S5): the pan, tube, yoke and arm-socket meshes against the
// exact solids of animation/thruster_mount.hpp, from the header's Doxygen.

#include "src/unbound/render/mount_mesh.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <tuple>
#include <vector>

#include "src/unbound/animation/thruster_mount.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

namespace unbound::render3d {
namespace {

using V3 = std::array<double, 3>;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
MilliMeterF64 const k_len = 3000.0 * mm;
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

std::vector<ThrusterMount> allMounts() {
    std::vector<ThrusterMount> out;
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterMount const& m : thrusterMounts(suit, k_len)) out.push_back(m);
    }
    return out;
}

// --- buildPanMesh ---

TEST(BuildPanMeshTest, EveryVertexLiesOnThePanZonesSurface) {
    int pans = 0;
    for (ThrusterMount const& m : allMounts()) {
        if (m.pan_deg <= 0.0) continue;
        ++pans;
        EntityMeshData const mesh = buildPanMesh(m, k_joint);
        expectWellFormed(mesh);
        double const inner = m.pan_inner_mm;
        double const outer = m.pan_inner_mm + m.pan_thickness_mm;
        double const beta = m.pan_deg * std::numbers::pi / 180.0;
        for (EntityVertex const& v : mesh.vertices) {
            V3 const d = sub(bodyPoint(v, k_joint), m.center);
            double const r = norm(d);
            double const polar = std::acos(std::clamp(dotV(d, m.axis) / r, -1.0, 1.0));
            EXPECT_GE(r, inner - k_surface_tol);
            EXPECT_LE(r, outer + k_surface_tol);
            EXPECT_LE(polar * r, (beta * r) + k_surface_tol);
            bool const on = std::fabs(r - inner) <= k_surface_tol ||
                            std::fabs(r - outer) <= k_surface_tol ||
                            std::fabs(polar - beta) * r <= k_surface_tol;
            EXPECT_TRUE(on) << "r " << r << " polar " << polar;
        }
    }
    EXPECT_GT(pans, 0);
}

TEST(BuildPanMeshTest, CapsArePrimaryWithRadialNormalsAndTheRimIsTheGlowingLip) {
    for (ThrusterMount const& m : allMounts()) {
        if (m.pan_deg <= 0.0) continue;
        EntityMeshData const mesh = buildPanMesh(m, k_joint);
        EXPECT_EQ(toneCount(mesh, MeshTone::k_emissive), 48u);
        EXPECT_EQ(toneCount(mesh, MeshTone::k_primary) + 48u, mesh.vertices.size());
        double const outer = m.pan_inner_mm + m.pan_thickness_mm;
        for (EntityVertex const& v : mesh.vertices) {
            if (v.tone != static_cast<std::uint32_t>(MeshTone::k_primary)) continue;
            V3 const d = sub(bodyPoint(v, k_joint), m.center);
            V3 const radial = scale(d, 1.0 / norm(d));
            V3 const n{v.normal[0], v.normal[2], v.normal[1]};  // to (right, forward, up)
            double const sign = std::fabs(norm(d) - outer) <= k_surface_tol ? 1.0 : -1.0;
            EXPECT_NEAR(dotV(n, radial), sign, 1e-3)
                << "outward on the outer cap, inward on the inner";
        }
    }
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

TEST(BuildTubeMeshTest, EveryConnectorOfTheRowsBuilds) {
    for (ThrusterMount const& m : allMounts()) {
        if (!m.connector) continue;
        EntityMeshData const mesh =
            buildTubeMesh((*m.connector)[0], (*m.connector)[1], m.connector_radius_mm, k_joint);
        expectWellFormed(mesh);
        for (EntityVertex const& v : mesh.vertices) {
            EXPECT_LE(segmentDistance(bodyPoint(v, k_joint), (*m.connector)[0], (*m.connector)[1]),
                      m.connector_radius_mm + k_surface_tol);
        }
    }
}

// --- buildYokeMesh ---

// The yoke is a loft along its arc plus two pivot balls: every vertex lies on or inside the yoke
// solid (`yokeOutsideMm <= 1e-3`), a tube ring vertex at exactly `fork_tube_mm` from the arc and a
// ball vertex on its ball.
TEST(BuildYokeMeshTest, EveryVertexIsUndersuitAndOnOrInsideTheYoke) {
    int yokes = 0;
    for (ThrusterMount const& m : allMounts()) {
        if (m.kind != ThrusterMountKind::k_yoked) continue;
        ++yokes;
        EntityMeshData const mesh = buildYokeMesh(m);
        expectWellFormed(mesh);
        EXPECT_EQ(toneCount(mesh, MeshTone::k_undersuit), mesh.vertices.size());
        Vec3<double> const axis{m.axis[0], m.axis[1], m.axis[2]};
        Vec3<double> const pivot = yokePivotAxis(axis, Vec3<double>{0, -1, 0},
                                                 Vec3<double>{0, 0, 1}, Vec3<double>{1, 0, 0});
        V3 const x{pivot.x, pivot.y, pivot.z};
        V3 const z = m.axis;
        V3 const y = crossV(x, z);  // the draw's up = cross(right, forward)
        for (EntityVertex const& v : mesh.vertices) {
            V3 const p = add(m.center, add(add(scale(x, v.position[0]), scale(y, v.position[1])),
                                           scale(z, v.position[2])));
            EXPECT_LE(yokeOutsideMm(m, pivot, p[0], p[1], p[2]), 1e-3);
        }
    }
    EXPECT_GT(yokes, 0);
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

}  // namespace
}  // namespace unbound::render3d
