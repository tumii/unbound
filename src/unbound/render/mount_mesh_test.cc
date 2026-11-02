// mount_mesh.hpp: the tube and arm-socket meshes against the exact solids of
// animation/thruster_mount.hpp, from the header's Doxygen.

#include "src/unbound/render/mount_mesh.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <numbers>
#include <tuple>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/pack_wings.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_housing.hpp"
#include "src/unbound/animation/thruster_layout_check.hpp"
#include "src/unbound/animation/thruster_mount.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/suit_mesh.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

namespace unbound::render3d {
namespace {

using V3 = std::array<double, 3>;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr FrameOffsetMm k_joint{.right = 12 * mm, .forward = -40 * mm, .up = 1300 * mm};
constexpr double k_surface_tol = 1e-3;

double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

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

// The shell's value is never below its carve and every vertex lies within one cell of its zero
// set, so no vertex lies more than a cell inside a firable rest column.
TEST(BuildPackShellMeshTest, NoVertexLiesMoreThanACellInsideAFirableRestColumn) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
        EntityMeshData const mesh = buildPackShellMesh(suit, k_joint);
        for (EntityVertex const& v : mesh.vertices) {
            V3 const p = bodyPoint(v, k_joint);
            EXPECT_LE(exhaustCarveMm(rays, Vec3<double>{p[0], p[1], p[2]}),
                      k_pack_cell_mm + k_surface_tol)
                << suit::name(suit);
        }
    }
}

// Likewise no vertex lies within the stow gap less a millimetre and a cell of a stow solid.
TEST(BuildPackShellMeshTest, NoVertexLiesWithinTheStowGapLessACellOfAStowSolid) {
    double const keep = mmOf(k_stow_gap) - 1.0 - k_pack_cell_mm;
    for (suit::SuitType const suit : k_suits) {
        std::vector<WeaponBoxPose> solids;
        for (ArmLayoutStow const& stow : armLayoutStows(suit)) {
            for (std::size_t s = 0; s < stow.solid_count; ++s) {
                WeaponBoxPose mirrored = stow.solids[s];
                mirrored.center.x = -mirrored.center.x;
                mirrored.right.x = -mirrored.right.x;
                mirrored.up.x = -mirrored.up.x;
                mirrored.forward.x = -mirrored.forward.x;
                solids.push_back(stow.solids[s]);
                solids.push_back(mirrored);
            }
        }
        EntityMeshData const mesh = buildPackShellMesh(suit, k_joint);
        for (EntityVertex const& v : mesh.vertices) {
            V3 const p = bodyPoint(v, k_joint);
            for (WeaponBoxPose const& box : solids) {
                EXPECT_GE(weaponBoxOutsideMm(box, Vec3<double>{p[0], p[1], p[2]}),
                          keep - k_surface_tol)
                    << suit::name(suit);
            }
        }
    }
}

// --- buildPackSurfaceMesh ---

TEST(BuildPackSurfaceMeshTest, OverTheShellItIsTheShellMeshByteForByte) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        EntityMeshData const shell = buildPackShellMesh(suit, k_joint);
        EntityMeshData const surface = buildPackSurfaceMesh(
            packShellBounds(suit),
            [suit](double r, double f, double u) { return packShellOutsideMm(suit, r, f, u); },
            k_joint);
        ASSERT_EQ(surface.vertices.size(), shell.vertices.size());
        EXPECT_EQ(surface.indices, shell.indices);
        EXPECT_EQ(std::memcmp(surface.vertices.data(), shell.vertices.data(),
                              shell.vertices.size() * sizeof(EntityVertex)),
                  0);
    }
}

TEST(BuildPackSurfaceMeshTest, AnySolidBuildsAClosedPrimaryMeshOnItsZeroSetInTheBonesFrame) {
    constexpr V3 k_center{20.0, -130.0, 1250.0};
    constexpr double k_radius = 50.0;
    PackBounds const bounds{.low = {-40.0, -190.0, 1190.0}, .high = {80.0, -70.0, 1310.0}};
    auto const ball = [&](double r, double f, double u) {
        return norm(sub({r, f, u}, k_center)) - k_radius;
    };
    EntityMeshData const mesh = buildPackSurfaceMesh(bounds, ball, k_joint);
    expectWellFormed(mesh);
    EXPECT_EQ(toneCount(mesh, MeshTone::k_primary), mesh.vertices.size());
    for (EntityVertex const& v : mesh.vertices) {
        V3 const p = bodyPoint(v, k_joint);
        EXPECT_LE(std::fabs(ball(p[0], p[1], p[2])), k_pack_cell_mm + k_surface_tol);
    }
}

// --- buildThrusterHousingMesh ---

TEST(BuildThrusterHousingMeshTest, EveryChestHousingIsClosedPrimaryAndClearOfOrbAndColumns) {
    std::size_t built = 0;
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
        for (std::size_t const pod : packChestHousings(suit)) {
            ++built;
            ThrusterHousing const h = thrusterHousing(suit, pod);
            EntityMeshData const mesh = buildThrusterHousingMesh(suit, pod, k_joint);
            expectWellFormed(mesh);
            EXPECT_EQ(toneCount(mesh, MeshTone::k_primary), mesh.vertices.size());
            double const keep = h.ball_radius_mm + k_pack_orb_gap_mm - k_housing_cell_mm;
            V3 const c{h.center.x, h.center.y, h.center.z};
            for (EntityVertex const& v : mesh.vertices) {
                V3 const p = bodyPoint(v, k_joint);
                Vec3<double> const q{p[0], p[1], p[2]};
                EXPECT_LE(exhaustCarveMm(rays, q), k_housing_cell_mm + k_surface_tol)
                    << "pod " << pod;
                EXPECT_GE(norm(sub(p, c)), keep - k_surface_tol) << "pod " << pod;
            }
        }
    }
    EXPECT_GT(built, 0U) << "some suit has a chest housing";
}

std::vector<std::array<std::size_t, 2>> footOrbs() {
    std::vector<std::array<std::size_t, 2>> out;
    for (std::size_t s = 0; s < k_suits.size(); ++s) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(k_suits[s]);
        for (std::size_t i = 0; i < pods.size(); ++i) {
            if (pods[i].role == ThrusterRole::k_foot_rear ||
                pods[i].role == ThrusterRole::k_foot_outer) {
                out.push_back({s, i});
            }
        }
    }
    return out;
}

TEST(BuildThrusterHousingMeshTest, IsAClosedPrimaryMeshOnTheHousingClearOfOrbAndColumns) {
    std::vector<std::array<std::size_t, 2>> const orbs = footOrbs();
    ASSERT_FALSE(orbs.empty());
    for (auto const& [s, pod] : orbs) {
        suit::SuitType const suit = k_suits[s];
        SCOPED_TRACE(suit::name(suit));
        ThrusterHousing const h = thrusterHousing(suit, pod);
        std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
        EntityMeshData const mesh = buildThrusterHousingMesh(suit, pod, k_joint);
        expectWellFormed(mesh);
        EXPECT_EQ(toneCount(mesh, MeshTone::k_primary), mesh.vertices.size());
        double const keep = h.ball_radius_mm + k_pack_orb_gap_mm - k_housing_cell_mm;
        for (EntityVertex const& v : mesh.vertices) {
            V3 const p = bodyPoint(v, k_joint);
            Vec3<double> const q{p[0], p[1], p[2]};
            EXPECT_LE(std::fabs(thrusterHousingOutsideMm(h, rays, q)),
                      k_housing_cell_mm + k_surface_tol)
                << "pod " << pod;
            V3 const c{h.center.x, h.center.y, h.center.z};
            EXPECT_GE(norm(sub(p, c)), keep - k_surface_tol) << "pod " << pod;
            EXPECT_LE(exhaustCarveMm(rays, q), k_housing_cell_mm + k_surface_tol) << "pod " << pod;
        }
    }
}

TEST(BuildThrusterHousingMeshTest, TheJointOnlyShiftsTheVertices) {
    constexpr FrameOffsetMm k_origin{};
    for (auto const& [s, pod] : footOrbs()) {
        EntityMeshData const a = buildThrusterHousingMesh(k_suits[s], pod, k_origin);
        EntityMeshData const b = buildThrusterHousingMesh(k_suits[s], pod, k_joint);
        ASSERT_FALSE(a.vertices.empty());
        // The same body-frame mesh: equal topology, every vertex moved back to the body frame
        // at the same point.
        ASSERT_EQ(a.vertices.size(), b.vertices.size()) << "pod " << pod;
        EXPECT_EQ(a.indices, b.indices) << "pod " << pod;
        for (std::size_t i = 0; i < a.vertices.size(); ++i) {
            V3 const pa = bodyPoint(a.vertices[i], k_origin);
            V3 const pb = bodyPoint(b.vertices[i], k_joint);
            EXPECT_LE(norm(sub(pa, pb)), 1e-2) << "pod " << pod << " vertex " << i;
        }
    }
}

// The housing meets the leg: some vertex lies inside the drawn shin, ankle or foot part.
TEST(BuildThrusterHousingMeshTest, SomeVertexLiesInsideTheDrawnShinAnkleOrFoot) {
    for (auto const& [s, pod] : footOrbs()) {
        suit::SuitType const suit = k_suits[s];
        EntityMeshData const mesh = buildThrusterHousingMesh(suit, pod, k_joint);
        bool touches = false;
        for (EntityVertex const& v : mesh.vertices) {
            V3 const p = bodyPoint(v, k_joint);
            for (BodyPart const& part : suitBody(suit)) {
                if (part.kind != BodyPartKind::k_shin && part.kind != BodyPartKind::k_ankle_joint &&
                    part.kind != BodyPartKind::k_foot) {
                    continue;
                }
                if (bodyPartOutsideMm(part, p[0], p[1], p[2]) <= 0.0) touches = true;
            }
        }
        EXPECT_TRUE(touches) << suit::name(suit) << " pod " << pod;
    }
}

TEST(BuildThrusterHousingMeshTest, IsDeterministic) {
    for (auto const& [s, pod] : footOrbs()) {
        EntityMeshData const a = buildThrusterHousingMesh(k_suits[s], pod, k_joint);
        EntityMeshData const b = buildThrusterHousingMesh(k_suits[s], pod, k_joint);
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
