/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// pack_ridge.hpp against its Doxygen and the k_backpack and k_shin clauses of buildSuitMeshes, on
// every suit and faction. Relations only: the suits are re-tuned by hand.
#include "src/unbound/render/pack_ridge.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/pack_shell.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_housing.hpp"
#include "src/unbound/animation/thruster_layout_check.hpp"
#include "src/unbound/animation/thruster_mount.hpp"
#include "src/unbound/render/anatomy_mesh.hpp"
#include "src/unbound/render/core_muscle.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/mount_mesh.hpp"
#include "src/unbound/render/spine_foot.hpp"
#include "src/unbound/render/suit_mesh.hpp"
#include "src/unbound/render/thruster_root.hpp"
#include "src/unbound/render/thruster_stalk.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"

namespace unbound::render3d {
namespace {

using V3 = std::array<double, 3>;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<render::Faction, 3> k_factions = {
    render::Faction::k_merc, render::Faction::k_core, render::Faction::k_deep};
constexpr FrameOffsetMm k_joint{.right = 12 * mm, .forward = -40 * mm, .up = 1300 * mm};
constexpr double k_tol = 1e-3;

double whole(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }
double floorOf(suit::SuitType suit) { return whole(suitGeometry(suit).stow_floor_up); }

// The lowest whole height of the band in which the ridge's rear is held to the rule: half the fall
// below the floor.
double bandLow(suit::SuitType suit) {
    return std::ceil((floorOf(suit) + spineRidgeBottomMm(suit)) / 2.0);
}

FrameOffsetMm chestJoint(suit::SuitType suit) {
    return suitSkeleton(suit).joint[static_cast<std::size_t>(Bone::k_chest)];
}

// One ridge mesh build costs seconds and many tests read the same one, so `buildPackRidgeMesh` and
// `buildSpineRidgeMesh` are built once per argument set for the whole test binary. A test that
// checks a build against another build builds one side fresh.
using MeshKey =
    std::tuple<suit::SuitType, std::int32_t, std::int32_t, std::int32_t, std::optional<double>>;

MeshKey meshKey(suit::SuitType suit, FrameOffsetMm joint, std::optional<double> inset) {
    return {suit, joint.right.numerical_value_in(mm), joint.forward.numerical_value_in(mm),
            joint.up.numerical_value_in(mm), inset};
}

EntityMeshData const& cachedPackRidge(suit::SuitType suit, FrameOffsetMm joint) {
    static std::map<MeshKey, EntityMeshData> cache;
    MeshKey const key = meshKey(suit, joint, std::nullopt);
    auto it = cache.find(key);
    if (it == cache.end()) it = cache.emplace(key, buildPackRidgeMesh(suit, joint)).first;
    return it->second;
}

// `inset` empty builds with the default inset, through the two-argument call.
EntityMeshData const& cachedSpineRidge(suit::SuitType suit, FrameOffsetMm joint,
                                       std::optional<double> inset = std::nullopt) {
    static std::map<MeshKey, EntityMeshData> cache;
    MeshKey const key = meshKey(suit, joint, inset);
    auto it = cache.find(key);
    if (it == cache.end()) {
        it = cache
                 .emplace(key, inset ? buildSpineRidgeMesh(suit, joint, *inset)
                                     : buildSpineRidgeMesh(suit, joint))
                 .first;
    }
    return it->second;
}

// Mesh vertex `(right, up, forward)` in the bone frame of `joint` as `(right, forward, up)`.
V3 bodyPoint(EntityVertex const& v, FrameOffsetMm joint) {
    return {v.position[0] + whole(joint.right), v.position[2] + whole(joint.forward),
            v.position[1] + whole(joint.up)};
}

// Calls `check(r, f, u)` on a grid over the pack's bounds grown by a margin.
template <typename Check>
void forPackGrid(suit::SuitType suit, Check const& check) {
    constexpr double k_step = 11.0;
    constexpr double k_margin = 40.0;
    PackBounds const box = packShellBounds(suit);
    for (double r = box.low[0] - k_margin; r <= box.high[0] + k_margin; r += k_step) {
        for (double f = box.low[1] - k_margin; f <= box.high[1] + k_margin; f += k_step) {
            for (double u = box.low[2] - k_margin; u <= box.high[2] + k_margin; u += k_step) {
                check(r, f, u);
            }
        }
    }
}

double signedVolume(EntityMeshData const& m) {
    double volume = 0.0;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        auto const& a = m.vertices[m.indices[t]].position;
        auto const& b = m.vertices[m.indices[t + 1]].position;
        auto const& c = m.vertices[m.indices[t + 2]].position;
        volume += (a[0] * ((b[1] * c[2]) - (b[2] * c[1]))) -
                  (a[1] * ((b[0] * c[2]) - (b[2] * c[0]))) +
                  (a[2] * ((b[0] * c[1]) - (b[1] * c[0])));
    }
    return volume / 6.0;
}

void expectClosed(EntityMeshData const& m) {
    std::map<std::pair<std::uint32_t, std::uint32_t>, int> edges;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        for (std::size_t k = 0; k < 3; ++k) {
            ++edges[{m.indices[t + k], m.indices[t + ((k + 1) % 3)]}];
        }
    }
    for (auto const& [edge, count] : edges) {
        auto const reverse = edges.find({edge.second, edge.first});
        ASSERT_TRUE(reverse != edges.end()) << "open edge";
        EXPECT_EQ(reverse->second, count);
    }
}

void expectSameGeometry(EntityMeshData const& got, EntityMeshData const& want) {
    ASSERT_EQ(got.vertices.size(), want.vertices.size());
    EXPECT_EQ(got.indices, want.indices);
    for (std::size_t v = 0; v < want.vertices.size(); ++v) {
        ASSERT_EQ(got.vertices[v].position, want.vertices[v].position) << v;
        ASSERT_EQ(got.vertices[v].normal, want.vertices[v].normal) << v;
    }
}

// The same triangles, whatever the vertex numbering: corner by corner the same place and normal.
void expectSameCorners(EntityMeshData const& got, EntityMeshData const& want) {
    ASSERT_EQ(got.indices.size(), want.indices.size());
    for (std::size_t k = 0; k < want.indices.size(); ++k) {
        ASSERT_LT(got.indices[k], got.vertices.size()) << k;
        ASSERT_EQ(got.vertices[got.indices[k]].position, want.vertices[want.indices[k]].position)
            << k;
        ASSERT_EQ(got.vertices[got.indices[k]].normal, want.vertices[want.indices[k]].normal) << k;
    }
}

// Every stow solid and its mirror image.
std::vector<WeaponBoxPose> stowSolids(suit::SuitType suit) {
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
    return solids;
}

class PackRidgeTest : public ::testing::TestWithParam<suit::SuitType> {};

INSTANTIATE_TEST_SUITE_P(EverySuit, PackRidgeTest, ::testing::ValuesIn(k_suits));

// --- packRidgeOutsideMm ---

TEST_P(PackRidgeTest, EveryPointBelowTheRidgeBottomIsOutside) {
    suit::SuitType const suit = GetParam();
    double const below = spineRidgeBottomMm(suit) - 0.5;
    PackBounds const box = packShellBounds(suit);
    for (double r = box.low[0]; r <= box.high[0]; r += 5.0) {
        for (double f = box.low[1]; f <= box.high[1]; f += 5.0) {
            ASSERT_GT(packRidgeOutsideMm(suit, r, f, below), 0.0) << r << " " << f;
        }
    }
    forPackGrid(suit, [&](double r, double f, double u) {
        if (u < below) ASSERT_GT(packRidgeOutsideMm(suit, r, f, u), 0.0);
    });
}

TEST_P(PackRidgeTest, MirrorsExactlyInRight) {
    suit::SuitType const suit = GetParam();
    forPackGrid(suit, [&](double r, double f, double u) {
        ASSERT_EQ(packRidgeOutsideMm(suit, r, f, u), packRidgeOutsideMm(suit, -r, f, u));
    });
}

TEST_P(PackRidgeTest, AlongEveryExhaustColumnBelowTheFloorTheRidgeIsOutside) {
    suit::SuitType const suit = GetParam();
    double const top = floorOf(suit) + (2.0 * k_pack_shell_mm);
    std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
    ASSERT_FALSE(rays.empty());
    int checked = 0;
    for (ExhaustRay const& ray : rays) {
        for (double along = 0.0; along <= ray.length; along += 5.0) {
            Vec3<double> const p = ray.origin + (ray.direction * along);
            // On a firable column's axis past its outlet, so inside the column.
            if (p.z >= top) continue;
            ++checked;
            ASSERT_GT(packRidgeOutsideMm(suit, p.x, p.y, p.z), 0.0) << "pod " << ray.pod;
        }
    }
    EXPECT_GT(checked, 0);
}

// --- buildPackRidgeMesh ---

TEST_P(PackRidgeTest, TheMeshIsClosedOutwardUnitNormalPrimaryAndWithinTheMaximum) {
    EntityMeshData const& mesh = cachedPackRidge(GetParam(), k_joint);
    ASSERT_FALSE(mesh.vertices.empty());
    ASSERT_EQ(mesh.indices.size() % 3, 0U);
    for (std::uint32_t const i : mesh.indices) ASSERT_LT(i, mesh.vertices.size());
    expectClosed(mesh);
    EXPECT_GT(signedVolume(mesh), 0.0);
    EXPECT_LE(mesh.vertices.size(), k_suit_mesh_vertex_max);
    for (EntityVertex const& v : mesh.vertices) {
        EXPECT_NEAR(std::hypot(v.normal[0], v.normal[1], v.normal[2]), 1.0, 1e-4);
        EXPECT_EQ(v.tone, static_cast<std::uint32_t>(MeshTone::k_primary));
    }
}

TEST_P(PackRidgeTest,
       NoVertexLiesACellBelowTheRidgeBottomTheFallIsDrawnAndTheRidgeStandsAboveTheFloor) {
    suit::SuitType const suit = GetParam();
    double const floor = floorOf(suit);
    double lowest = std::numeric_limits<double>::infinity();
    double highest = -lowest;
    for (EntityVertex const& v : cachedPackRidge(suit, k_joint).vertices) {
        double const up = bodyPoint(v, k_joint)[2];
        lowest = std::min(lowest, up);
        highest = std::max(highest, up);
    }
    EXPECT_GE(lowest, spineRidgeBottomMm(suit) - k_pack_cell_mm - k_tol);
    EXPECT_GT(highest, floor + (3.0 * k_pack_shell_mm));
    EXPECT_LT(lowest, floor - k_pack_shell_mm) << "the fall is drawn";
}

TEST_P(PackRidgeTest, EveryVertexLiesWithinOneCellOfTheZeroSet) {
    suit::SuitType const suit = GetParam();
    for (EntityVertex const& v : cachedPackRidge(suit, k_joint).vertices) {
        V3 const p = bodyPoint(v, k_joint);
        EXPECT_LE(std::fabs(packRidgeOutsideMm(suit, p[0], p[1], p[2])), k_pack_cell_mm + k_tol);
    }
}

// --- the clearances of the k_backpack clause ---

TEST_P(PackRidgeTest, EveryRidgeVertexKeepsTheStowGapLessOneMillimetreFromEveryStowSolid) {
    suit::SuitType const suit = GetParam();
    double const keep = whole(k_stow_gap) - 1.0;
    std::vector<WeaponBoxPose> const solids = stowSolids(suit);
    ASSERT_FALSE(solids.empty());
    FrameOffsetMm const chest = chestJoint(suit);
    for (EntityVertex const& v : cachedPackRidge(suit, chest).vertices) {
        V3 const p = bodyPoint(v, chest);
        for (WeaponBoxPose const& box : solids) {
            EXPECT_GE(weaponBoxOutsideMm(box, Vec3<double>{p[0], p[1], p[2]}), keep);
        }
    }
}

TEST_P(PackRidgeTest, EveryRidgeVertexLiesOutsideEveryFirableColumn) {
    suit::SuitType const suit = GetParam();
    std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
    FrameOffsetMm const chest = chestJoint(suit);
    for (EntityVertex const& v : cachedPackRidge(suit, chest).vertices) {
        V3 const p = bodyPoint(v, chest);
        EXPECT_LE(exhaustCarveMm(rays, Vec3<double>{p[0], p[1], p[2]}), 0.0);
    }
}

// --- the spine ridge ---

BodyProportions const& proportions(suit::SuitType suit) {
    return suitGeometry(suit).body_proportions;
}
double topOf(suit::SuitType suit) { return whole(bodyLandmarks(proportions(suit)).backpack_top); }
double rearPlane(suit::SuitType suit) {
    return whole(bodyLandmarks(proportions(suit)).backpack_rear);
}
double topHalfWidth(suit::SuitType suit) {
    return k_spine_ridge_width_share * whole(bodySilhouette(proportions(suit)).chest);
}
// The core back's `forward` on the mirror plane at the whole-millimetre height `up`.
double coreBack(suit::SuitType suit, double up) {
    return -whole(torsoHalfForwardAt(proportions(suit), static_cast<int>(up) * mm));
}
// True on a suit with a shoulder arm (`end != corner`) where `(r, f, u)` lies within the arm's
// capsule, either side, grown by `grow`.
bool nearArm(suit::SuitType suit, double r, double f, double u, double grow) {
    SpineShoulderArm const arm = spineShoulderArm(suit);
    if (arm.end == arm.corner) return false;
    V3 const ab{arm.end[0] - arm.corner[0], arm.end[1] - arm.corner[1], arm.end[2] - arm.corner[2]};
    V3 const ap{std::fabs(r) - arm.corner[0], f - arm.corner[1], u - arm.corner[2]};
    double const s = std::clamp(((ap[0] * ab[0]) + (ap[1] * ab[1]) + (ap[2] * ab[2])) /
                                    ((ab[0] * ab[0]) + (ab[1] * ab[1]) + (ab[2] * ab[2])),
                                0.0, 1.0);
    return std::hypot(ap[0] - (s * ab[0]), ap[1] - (s * ab[1]), ap[2] - (s * ab[2])) <=
           k_spine_arm_radius_mm + grow;
}
// The lowest `up` of a shoulder arm's capsule grown by two walls; +infinity without an arm.
double armBandLow(suit::SuitType suit) {
    SpineShoulderArm const arm = spineShoulderArm(suit);
    if (arm.end == arm.corner) return std::numeric_limits<double>::infinity();
    return std::min(arm.corner[2], arm.end[2]) - k_spine_arm_radius_mm - (2.0 * k_pack_shell_mm);
}

// Calls `check(r, f, u)` on a grid over the spine ridge's bounds grown by a margin.
template <typename Check>
void forSpineGrid(suit::SuitType suit, Check const& check) {
    constexpr double k_step = 7.0;
    constexpr double k_margin = 30.0;
    PackBounds const box = spineRidgeBounds(suit);
    for (double r = box.low[0] - k_margin; r <= box.high[0] + k_margin; r += k_step) {
        for (double f = box.low[1] - k_margin; f <= box.high[1] + k_margin; f += k_step) {
            for (double u = box.low[2] - k_margin; u <= box.high[2] + k_margin; u += k_step) {
                check(r, f, u);
            }
        }
    }
}

// True when an arm socket's root stands on the ridge; the other suits end in the crown.
bool hasSocketOnRidge(suit::SuitType suit) {
    return std::ranges::any_of(armSockets(suit), [&](ArmSocket const& socket) {
        return std::fabs(socket.root[0]) < topHalfWidth(suit);
    });
}
// True when an arm socket's root stands off the ridge's top, so the ridge carries the anvil.
bool hasAnvil(suit::SuitType suit) {
    return std::ranges::any_of(armSockets(suit), [&](ArmSocket const& socket) {
        return std::fabs(socket.root[0]) >= topHalfWidth(suit);
    });
}
// The anvil's half width `X` and top `U` as `spineRidgeOutsideMm` defines them.
double anvilHalfWidth(suit::SuitType suit) {
    double x = 0.0;
    for (ArmSocket const& s : armSockets(suit)) {
        if (std::fabs(s.root[0]) < topHalfWidth(suit)) continue;
        x = std::max(x, std::fabs(s.root[0]) + (k_arm_pad_radius_share * s.joint_radius_mm) +
                            (2.0 * k_pack_shell_mm));
    }
    return x;
}
double anvilTop(suit::SuitType suit) {
    double top = -std::numeric_limits<double>::infinity();
    for (ArmSocket const& s : armSockets(suit)) {
        if (std::fabs(s.root[0]) < topHalfWidth(suit)) continue;
        top = std::max(top, s.root[2] - (k_socket_depth_share[0] * s.joint_radius_mm));
    }
    return top + k_pack_shell_mm;
}
// The anvil's rear-to-front reach `G` as `spineRidgeOutsideMm` defines it.
double anvilFront(suit::SuitType suit) {
    double front = -std::numeric_limits<double>::infinity();
    for (ArmSocket const& s : armSockets(suit)) {
        if (std::fabs(s.root[0]) < topHalfWidth(suit)) continue;
        front = std::max(
            front, s.root[1] + k_socket_sink_mm + (k_arm_pad_radius_share * s.joint_radius_mm));
    }
    return front + k_pack_shell_mm;
}
// True within the ridge's top extension's box grown by `grow`: the anvil's box, or the arm's
// capsule (either side).
bool nearTopExtension(suit::SuitType suit, double r, double f, double u, double grow) {
    if (hasAnvil(suit)) {
        return std::fabs(r) <= anvilHalfWidth(suit) + grow && f >= rearPlane(suit) - grow &&
               f <= anvilFront(suit) + grow && u >= topOf(suit) - grow &&
               u <= anvilTop(suit) + grow;
    }
    return nearArm(suit, r, f, u, grow);
}

TEST_P(PackRidgeTest, ThreeWallsAboveTheFloorTheRidgeIsExactlyTheBodyAndHasAnInside) {
    suit::SuitType const suit = GetParam();
    double const clear = floorOf(suit) + (3.0 * k_pack_shell_mm);
    std::size_t inside = 0;
    // Grid points whose sign is not the body's, split by the body's sign, with the first of each:
    // the clause promises none.
    std::array<std::size_t, 2> differ{};
    std::array<std::string, 2> first;
    forPackGrid(suit, [&](double r, double f, double u) {
        if (u < clear) return;
        if (nearTopExtension(suit, r, f, u, 2.0 * k_pack_shell_mm)) return;
        double const value = packRidgeOutsideMm(suit, r, f, u);
        double const body = packBodyOutsideMm(suit, r, f, u);
        if (body <= u - floorOf(suit) - (2.0 * k_pack_shell_mm)) {
            std::size_t const k = body < 0.0 ? 0 : 1;
            if ((value < 0.0) != (body < 0.0) && differ[k]++ == 0) {
                first[k] = ::testing::PrintToString(std::array<double, 5>{r, f, u, body, value});
            }
        } else {
            ASSERT_GT(value, 0.0) << r << " " << f << " " << u;
        }
        if (value < 0.0) ++inside;
    });
    EXPECT_EQ(differ[0], 0U) << "body-inside points outside; first (r, f, u, body, value) "
                             << first[0];
    EXPECT_EQ(differ[1], 0U) << "body-outside points inside; first (r, f, u, body, value) "
                             << first[1];
    EXPECT_GT(inside, 0U) << "the spine stands above the floor";
}

// True where `spineRidgeOutsideMm`'s width clauses promise the point outside.
bool outsideByWidth(suit::SuitType suit, double r, double u) {
    double const t = k_pack_shell_mm;
    bool const past_top = std::fabs(r) >= topHalfWidth(suit) + t;
    if (!hasAnvil(suit)) return past_top;
    return (past_top && u <= topOf(suit) - (2.0 * t)) || std::fabs(r) >= anvilHalfWidth(suit) + t ||
           u >= anvilTop(suit) + t;
}
// The largest `|right|` `buildSpineRidgeMesh` promises a vertex at height `u` (before tolerance).
double meshWidthLimit(suit::SuitType suit, double u) {
    double const t = k_pack_shell_mm;
    if (!hasAnvil(suit)) return topHalfWidth(suit) + t;
    if (u < topOf(suit) - (2.0 * t)) {
        return std::min(topHalfWidth(suit), anvilHalfWidth(suit)) + t;
    }
    return anvilHalfWidth(suit) + t;
}
// The height `c` the crown starts at.
double crownBottom(suit::SuitType suit) {
    return topOf(suit) - (k_spine_ridge_crown_share * topHalfWidth(suit));
}
// The largest `|right|` inside the ridge at height `u`, 0 when nothing is.
double widestInside(suit::SuitType suit, double u, double inset = 0.0) {
    PackBounds const box = spineRidgeBounds(suit);
    double widest = 0.0;
    for (double f = box.low[1]; f <= box.high[1]; f += 2.0) {
        for (double r = box.high[0]; r > widest; r -= 0.5) {
            if (spineRidgeOutsideMm(suit, r, f, u, inset) < 0.0) {
                widest = r;
                break;
            }
        }
    }
    return widest;
}

// True within a column's rounded rim, where the two "is inside" clauses do not hold.
bool inColumnRim(std::span<ExhaustRay const> rays, double r, double f, double u) {
    return exhaustCarveMm(rays, Vec3<double>{r, f, u}) >
           -(k_pack_cell_mm + (2.0 * k_pack_shell_mm));
}

class SpineRidgeTest : public ::testing::TestWithParam<suit::SuitType> {};

INSTANTIATE_TEST_SUITE_P(EverySuit, SpineRidgeTest, ::testing::ValuesIn(k_suits));

TEST_P(SpineRidgeTest, TheHalfWidthIsTheTopShareAtAndAboveTheTopAndHalfOfItAtAndBelowTheFloor) {
    suit::SuitType const suit = GetParam();
    double const top = topOf(suit);
    double const floor = floorOf(suit);
    double const wide = topHalfWidth(suit);
    EXPECT_NEAR(spineRidgeHalfWidthMm(suit, top), wide, k_tol);
    EXPECT_NEAR(spineRidgeHalfWidthMm(suit, top + 50.0), wide, k_tol);
    EXPECT_NEAR(spineRidgeHalfWidthMm(suit, floor), wide / 2.0, k_tol);
    EXPECT_NEAR(spineRidgeHalfWidthMm(suit, floor - 50.0), wide / 2.0, k_tol);
    EXPECT_NEAR(spineRidgeHalfWidthMm(suit, (top + floor) / 2.0), 0.75 * wide, k_tol);
}

TEST_P(SpineRidgeTest, TheHalfWidthNarrowsStrictlyDownwardsBetweenTopAndFloor) {
    suit::SuitType const suit = GetParam();
    for (double u = floorOf(suit) + 1.0; u < topOf(suit); u += 1.0) {
        ASSERT_LT(spineRidgeHalfWidthMm(suit, u - 1.0), spineRidgeHalfWidthMm(suit, u)) << u;
    }
}

TEST_P(SpineRidgeTest, TheRearNeverRetreatsAsTheHeightFallsAndNeverLiesBehindThePlane) {
    suit::SuitType const suit = GetParam();
    double const rear = rearPlane(suit);
    double previous = spineRidgeRearMm(suit, topOf(suit) + 20.0);
    for (double u = topOf(suit) + 20.0; u >= floorOf(suit) - 20.0; u -= 1.0) {
        double const here = spineRidgeRearMm(suit, u);
        ASSERT_GE(here, previous) << u;
        ASSERT_GE(here, rear) << u;
        previous = here;
    }
}

TEST_P(SpineRidgeTest, TheValueMirrorsExactly) {
    suit::SuitType const suit = GetParam();
    forSpineGrid(suit, [&](double r, double f, double u) {
        double const value = spineRidgeOutsideMm(suit, r, f, u);
        ASSERT_EQ(value, spineRidgeOutsideMm(suit, -r, f, u));
    });
}

TEST_P(SpineRidgeTest, EveryPointBelowTheBottomIsOutsideAndTheFallHasAnInside) {
    suit::SuitType const suit = GetParam();
    double const bottom = spineRidgeBottomMm(suit);
    PackBounds const box = spineRidgeBounds(suit);
    for (double r = box.low[0]; r <= box.high[0]; r += 3.0) {
        for (double f = box.low[1]; f <= box.high[1]; f += 3.0) {
            ASSERT_GE(spineRidgeOutsideMm(suit, r, f, bottom - 0.01), 0.0) << r << " " << f;
        }
    }
    forSpineGrid(suit, [&](double r, double f, double u) {
        if (u < bottom) ASSERT_GE(spineRidgeOutsideMm(suit, r, f, u), 0.0);
    });
    EXPECT_LT(bottom, floorOf(suit));
    EXPECT_LT(spineRidgeRearMm(suit, floorOf(suit) - 1.0), coreBack(suit, floorOf(suit)));
    double const middle = (floorOf(suit) + bottom) / 2.0;
    EXPECT_LT(spineRidgeOutsideMm(suit, 0.0, spineRidgeRearMm(suit, middle) + 1.0, middle), 0.0);
}

TEST_P(SpineRidgeTest, EveryPointAWallPastTheTopHalfWidthBelowTheTopOrPastTheAnvilIsOutside) {
    suit::SuitType const suit = GetParam();
    double const limit = topHalfWidth(suit) + k_pack_shell_mm;
    forSpineGrid(suit, [&](double r, double f, double u) {
        if (outsideByWidth(suit, r, u) && !nearArm(suit, r, f, u, 2.0 * k_pack_shell_mm)) {
            ASSERT_GE(spineRidgeOutsideMm(suit, r, f, u), 0.0) << r << " " << f << " " << u;
        }
        if (outsideByWidth(suit, limit, u) && !nearArm(suit, limit, f, u, 2.0 * k_pack_shell_mm)) {
            ASSERT_GE(spineRidgeOutsideMm(suit, limit, f, u), 0.0) << "on the limit " << u;
        }
        if (hasAnvil(suit)) {
            double const wide = anvilHalfWidth(suit) + k_pack_shell_mm;
            ASSERT_GE(spineRidgeOutsideMm(suit, wide, f, u), 0.0) << "on the anvil's limit";
        }
    });
}

TEST_P(SpineRidgeTest, EveryPointBehindTheRearPlaneBelowThreeWallsUnderTheTopIsOutside) {
    suit::SuitType const suit = GetParam();
    double const rear = rearPlane(suit);
    double const low = topOf(suit) - (3.0 * k_pack_shell_mm);
    forSpineGrid(suit, [&](double r, double f, double u) {
        if (f < rear && u < low) ASSERT_GE(spineRidgeOutsideMm(suit, r, f, u), 0.0);
        if (u < low) ASSERT_GE(spineRidgeOutsideMm(suit, r, rear - 0.01, u), 0.0) << "on the plane";
    });
}

TEST_P(SpineRidgeTest, EveryPointInACarvedColumnIsOutside) {
    suit::SuitType const suit = GetParam();
    std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
    ASSERT_FALSE(rays.empty());
    forSpineGrid(suit, [&](double r, double f, double u) {
        if (exhaustCarveMm(rays, Vec3<double>{r, f, u}) > -k_pack_cell_mm) {
            ASSERT_GE(spineRidgeOutsideMm(suit, r, f, u), 0.0);
        }
    });
    for (ExhaustRay const& ray : rays) {
        for (double along = 0.0; along <= ray.length; along += 5.0) {
            Vec3<double> const p = ray.origin + (ray.direction * along);
            ASSERT_GE(spineRidgeOutsideMm(suit, p.x, p.y, p.z), 0.0) << "pod " << ray.pod;
        }
    }
}

TEST_P(SpineRidgeTest, OneMillimetreInsideTheCoreBackIsInsideSoNoGapShows) {
    suit::SuitType const suit = GetParam();
    std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
    double const low = bandLow(suit);
    double const high = std::floor(topOf(suit) - (3.0 * k_pack_shell_mm));
    int checked = 0;
    int in_crown = 0;
    for (double u = low; u <= high; u += 1.0) {
        double const f = coreBack(suit, u) + 1.0;
        if (inColumnRim(rays, 0.0, f, u)) continue;
        ++checked;
        if (u > crownBottom(suit)) ++in_crown;
        EXPECT_LT(spineRidgeOutsideMm(suit, 0.0, f, u), 0.0) << u;
    }
    EXPECT_GT(checked, 0);
    if (!hasSocketOnRidge(suit)) EXPECT_GT(in_crown, 0) << "the clause reaches into the crown";
}

// Every cup bottom inside, and with an anvil 36 points of each off-ridge cup's bottom circle.
void expectCupsInside(suit::SuitType suit, double inset) {
    for (ArmSocket const& socket : armSockets(suit)) {
        double const j = socket.joint_radius_mm;
        double const f = socket.root[1] + k_socket_sink_mm;
        double const u = socket.root[2] - (k_socket_depth_share[0] * j);
        EXPECT_LT(spineRidgeOutsideMm(suit, socket.root[0], f, u, inset), 0.0)
            << "cup bottom at " << socket.root[0];
        if (std::fabs(socket.root[0]) < topHalfWidth(suit)) continue;
        double const radius = (k_socket_radius_share[0] * j) + k_socket_radius_extra_mm[0];
        for (int k = 0; k < 36; ++k) {
            double const a = (2.0 * std::numbers::pi * k) / 36.0;
            EXPECT_LT(spineRidgeOutsideMm(suit, socket.root[0] + (radius * std::cos(a)),
                                          f + (radius * std::sin(a)), u, inset),
                      0.0)
                << "circle point " << k << " at " << socket.root[0];
        }
    }
}

TEST_P(SpineRidgeTest, TheCupBottomOfEverySocketIsInsideAndWithAnAnvilItsBottomCircle) {
    suit::SuitType const suit = GetParam();
    expectCupsInside(suit, 0.0);
}

TEST_P(SpineRidgeTest, TheCrownNarrowsToNothingAtTheTopWhereASocketedRidgeEndsInAPlane) {
    suit::SuitType const suit = GetParam();
    double const top = topOf(suit);
    double const wide = topHalfWidth(suit);
    if (hasSocketOnRidge(suit)) {
        EXPECT_GT(widestInside(suit, top - (3.0 * k_pack_shell_mm)), wide / 2.0);
        return;
    }
    // The section still widens upward at the crown's foot, so only the upper half must narrow; on
    // a suit with an anvil the crown's clauses hold only below two walls under the top.
    double const end = hasAnvil(suit) ? top - (2.0 * k_pack_shell_mm) : top;
    double const middle = (crownBottom(suit) + top) / 2.0;
    double previous = widestInside(suit, middle);
    int steps = 0;
    for (double u = middle + 10.0; u < end; u += 10.0) {
        double const here = widestInside(suit, u);
        EXPECT_LT(here, previous) << u;
        previous = here;
        ++steps;
    }
    EXPECT_GT(steps, 0);
    if (hasAnvil(suit)) {
        EXPECT_LT(widestInside(suit, end), previous) << "still narrowing two walls under the top";
        return;
    }
    EXPECT_LT(widestInside(suit, top - 1.0), wide / 2.0) << "no plane at the top";
    EXPECT_EQ(widestInside(suit, top + 0.5), 0.0);
}

TEST_P(SpineRidgeTest, JustBelowTheCrownTheSolidHasTheSectionsWidthAndRear) {
    suit::SuitType const suit = GetParam();
    if (hasSocketOnRidge(suit)) GTEST_SKIP() << "no crown";
    double const u = std::floor(crownBottom(suit)) - 1.0;
    double const width = spineRidgeHalfWidthMm(suit, u);
    double const rear = spineRidgeRearMm(suit, u);
    PackBounds const box = spineRidgeBounds(suit);
    for (double f = box.low[1]; f <= box.high[1]; f += 2.0) {
        ASSERT_GE(spineRidgeOutsideMm(suit, width + 1.0, f, u), 0.0) << f;
    }
    EXPECT_GT(widestInside(suit, u), width - (2.0 * k_pack_shell_mm));
    std::optional<SpineRidgeSeat> const seat = spineRidgeRearSeat(suit, 0.0, u, 0.0);
    ASSERT_TRUE(seat.has_value());
    EXPECT_GE(seat->point[1], rear - 0.01);
    EXPECT_LE(seat->point[1], rear + k_pack_shell_mm);
    EXPECT_GE(spineRidgeOutsideMm(suit, 0.0, rear - 1.0, u), 0.0);
}

TEST_P(SpineRidgeTest, TheBoundsAreMirrorSymmetricAndNoPointOutsideThemIsInside) {
    suit::SuitType const suit = GetParam();
    PackBounds const box = spineRidgeBounds(suit);
    EXPECT_EQ(box.low[0], -box.high[0]);
    std::size_t inside = 0;
    forSpineGrid(suit, [&](double r, double f, double u) {
        bool const in_box = r >= box.low[0] && r <= box.high[0] && f >= box.low[1] &&
                            f <= box.high[1] && u >= box.low[2] && u <= box.high[2];
        double const value = spineRidgeOutsideMm(suit, r, f, u);
        if (!in_box) ASSERT_GE(value, 0.0) << r << " " << f << " " << u;
        if (value < 0.0) ++inside;
    });
    EXPECT_GT(inside, 0U);
}

TEST_P(SpineRidgeTest, TheMeshIsClosedOutwardUnitNormalPrimaryAndWithinTheMaximum) {
    EntityMeshData const& mesh = cachedSpineRidge(GetParam(), k_joint);
    ASSERT_FALSE(mesh.vertices.empty());
    ASSERT_EQ(mesh.indices.size() % 3, 0U);
    for (std::uint32_t const i : mesh.indices) ASSERT_LT(i, mesh.vertices.size());
    expectClosed(mesh);
    EXPECT_GT(signedVolume(mesh), 0.0);
    EXPECT_LE(mesh.vertices.size(), k_suit_mesh_vertex_max);
    for (EntityVertex const& v : mesh.vertices) {
        EXPECT_NEAR(std::hypot(v.normal[0], v.normal[1], v.normal[2]), 1.0, 1e-4);
        EXPECT_EQ(v.tone, static_cast<std::uint32_t>(MeshTone::k_primary));
    }
}

TEST_P(SpineRidgeTest, EveryMeshVertexLiesWithinOneCellOfTheZeroSetAndNotACellBelowTheBottom) {
    suit::SuitType const suit = GetParam();
    double const floor = spineRidgeBottomMm(suit);
    for (EntityVertex const& v : cachedSpineRidge(suit, k_joint).vertices) {
        V3 const p = bodyPoint(v, k_joint);
        EXPECT_LE(std::fabs(spineRidgeOutsideMm(suit, p[0], p[1], p[2])), k_pack_cell_mm + k_tol);
        EXPECT_GE(p[2], floor - k_pack_cell_mm - k_tol);
    }
}

TEST_P(SpineRidgeTest, TheMeshStaysWithinItsWidthBoundsAndOffTheRearPlaneBelowTheTop) {
    suit::SuitType const suit = GetParam();
    double const rear = rearPlane(suit);
    double const low = topOf(suit) - (3.0 * k_pack_shell_mm);
    for (EntityVertex const& v : cachedSpineRidge(suit, k_joint).vertices) {
        V3 const p = bodyPoint(v, k_joint);
        if (!nearArm(suit, p[0], p[1], p[2],
                     (2.0 * k_pack_shell_mm) + k_suit_mesh_envelope_tolerance_mm)) {
            EXPECT_LE(std::fabs(p[0]),
                      meshWidthLimit(suit, p[2]) + k_suit_mesh_envelope_tolerance_mm)
                << p[2];
        }
        if (p[2] < low) EXPECT_GE(p[1], rear - k_suit_mesh_envelope_tolerance_mm);
    }
}

TEST_P(SpineRidgeTest, EveryMeshVertexKeepsTheStowGapLessOneMillimetreFromEveryStowSolid) {
    suit::SuitType const suit = GetParam();
    double const keep = whole(k_stow_gap) - 1.0;
    std::vector<WeaponBoxPose> const solids = stowSolids(suit);
    ASSERT_FALSE(solids.empty());
    FrameOffsetMm const chest = chestJoint(suit);
    for (EntityVertex const& v : cachedSpineRidge(suit, chest).vertices) {
        V3 const p = bodyPoint(v, chest);
        for (WeaponBoxPose const& box : solids) {
            EXPECT_GE(weaponBoxOutsideMm(box, Vec3<double>{p[0], p[1], p[2]}), keep);
        }
    }
}

TEST_P(SpineRidgeTest, EveryMeshVertexLiesOutsideEveryFirableColumn) {
    suit::SuitType const suit = GetParam();
    std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
    FrameOffsetMm const chest = chestJoint(suit);
    for (EntityVertex const& v : cachedSpineRidge(suit, chest).vertices) {
        V3 const p = bodyPoint(v, chest);
        EXPECT_LE(exhaustCarveMm(rays, Vec3<double>{p[0], p[1], p[2]}), 0.0);
    }
}

// --- the rear inset ---

// Legal insets of `suit`: the armour's own reach, and half the room the precondition leaves.
std::vector<double> legalInsets(suit::SuitType suit) {
    double const room = std::min(coreBack(suit, topOf(suit)), coreBack(suit, floorOf(suit))) +
                        k_spine_ridge_sink_mm - rearPlane(suit);
    ArmorLayout const layout = armorLayout(suit);
    double const reach = whole(k_plate_seat_gap) + (3.0 * whole(layout.plate_thickness));
    std::vector<double> insets{room / 2.0};
    if (reach < room) insets.push_back(reach);
    return insets;
}

// The height `u_c` the inset holds down to and the length `D` of its return, as
// `spineRidgeRearMm` defines them.
double insetHoldsFrom(suit::SuitType suit) {
    return topOf(suit) - (k_spine_ridge_inset_share * (topOf(suit) - floorOf(suit)));
}
double insetReturn(double inset) { return k_spine_ridge_fall_share * inset; }

TEST_P(SpineRidgeTest, AnInsetRearRetreatsOnlyInItsReturnAndNeverLiesBehindThePlane) {
    suit::SuitType const suit = GetParam();
    for (double const inset : legalInsets(suit)) {
        SCOPED_TRACE(inset);
        double const below_return = insetHoldsFrom(suit) - insetReturn(inset);
        double previous = spineRidgeRearMm(suit, topOf(suit) + 20.0, inset);
        for (double u = topOf(suit) + 19.0; u >= floorOf(suit) - 20.0; u -= 1.0) {
            double const here = spineRidgeRearMm(suit, u, inset);
            if (u + 1.0 <= below_return) {
                ASSERT_GE(here, previous) << u;
            } else {
                ASSERT_LE(here, previous) << u;
            }
            ASSERT_GE(here, rearPlane(suit) - k_tol) << u;
            previous = here;
        }
    }
}

TEST_P(SpineRidgeTest, TheReturnOfAnInsetEndsAboveTheFloor) {
    suit::SuitType const suit = GetParam();
    for (double const inset : legalInsets(suit)) {
        EXPECT_GT(insetHoldsFrom(suit) - insetReturn(inset), floorOf(suit)) << inset;
    }
}

// Inset 0 and every legal inset of `suit`.
std::vector<double> zeroAndLegalInsets(suit::SuitType suit) {
    std::vector<double> insets{0.0};
    for (double const inset : legalInsets(suit)) insets.push_back(inset);
    return insets;
}

// The fall's height `H` as `spineRidgeRearMm` defines it.
double fallHeight(suit::SuitType suit) {
    return k_spine_ridge_fall_share * (coreBack(suit, floorOf(suit)) - rearPlane(suit));
}

TEST_P(SpineRidgeTest, TheRearLiesOnTheInsetPlaneDownToItsReturnAndOnThePlaneBelowItToTheFloor) {
    suit::SuitType const suit = GetParam();
    double const top = topOf(suit);
    double const floor = floorOf(suit);
    double const holds = insetHoldsFrom(suit);
    for (double const inset : zeroAndLegalInsets(suit)) {
        SCOPED_TRACE(inset);
        double const inset_plane = rearPlane(suit) + inset;
        double const below_return = holds - insetReturn(inset);
        EXPECT_EQ(spineRidgeRearMm(suit, top + 50.0, inset), inset_plane);
        EXPECT_EQ(spineRidgeRearMm(suit, top, inset), inset_plane);
        EXPECT_EQ(spineRidgeRearMm(suit, holds + 1.0, inset), inset_plane);
        EXPECT_EQ(spineRidgeRearMm(suit, holds, inset), inset_plane);
        EXPECT_EQ(spineRidgeRearMm(suit, below_return, inset), rearPlane(suit));
        EXPECT_EQ(spineRidgeRearMm(suit, below_return - 1.0, inset), rearPlane(suit));
        EXPECT_EQ(spineRidgeRearMm(suit, (below_return + floor) / 2.0, inset), rearPlane(suit));
        EXPECT_EQ(spineRidgeRearMm(suit, floor, inset), rearPlane(suit));
        if (inset == 0.0) continue;
        double const between = spineRidgeRearMm(suit, holds - (insetReturn(inset) / 2.0), inset);
        EXPECT_GT(between, rearPlane(suit));
        EXPECT_LT(between, inset_plane);
    }
}

TEST_P(SpineRidgeTest, AtAndBelowTheFloorTheRearIsTheSameAtEveryInset) {
    suit::SuitType const suit = GetParam();
    for (double const inset : legalInsets(suit)) {
        for (double u = floorOf(suit); u >= spineRidgeBottomMm(suit) - 10.0; u -= 0.5) {
            ASSERT_EQ(spineRidgeRearMm(suit, u, inset), spineRidgeRearMm(suit, u, 0.0))
                << inset << " " << u;
        }
    }
}

TEST_P(SpineRidgeTest, JustBelowTheFloorTheRearLeavesThePlaneTowardsTheCoreBack) {
    suit::SuitType const suit = GetParam();
    double const floor = floorOf(suit);
    double const back = coreBack(suit, floor);
    for (double const inset : zeroAndLegalInsets(suit)) {
        SCOPED_TRACE(inset);
        double const here = spineRidgeRearMm(suit, floor - 1.0, inset);
        EXPECT_GT(here, rearPlane(suit));
        EXPECT_LT(here, back);
    }
}

TEST_P(SpineRidgeTest, HalfTheFallBelowTheFloorTheRearIsMidwayBetweenThePlaneAndTheCoreBack) {
    suit::SuitType const suit = GetParam();
    double const floor = floorOf(suit);
    double const back = coreBack(suit, floor);
    for (double const inset : zeroAndLegalInsets(suit)) {
        SCOPED_TRACE(inset);
        EXPECT_NEAR(spineRidgeRearMm(suit, floor - (fallHeight(suit) / 2.0), inset),
                    (rearPlane(suit) + back) / 2.0, 1e-9);
    }
}

TEST_P(SpineRidgeTest, AtAndBelowTheFallsEndTheRearIsTheCoreBackAtTheFloorForEveryInset) {
    suit::SuitType const suit = GetParam();
    double const end = floorOf(suit) - fallHeight(suit);
    double const back = coreBack(suit, floorOf(suit));
    for (double const inset : zeroAndLegalInsets(suit)) {
        SCOPED_TRACE(inset);
        EXPECT_NEAR(spineRidgeRearMm(suit, end, inset), back, 1e-9);
        EXPECT_NEAR(spineRidgeRearMm(suit, end - 50.0, inset), back, 1e-9);
    }
}

TEST_P(SpineRidgeTest, TheRearIsMonotoneThroughTheWholeFallAtEveryInset) {
    suit::SuitType const suit = GetParam();
    double const low = floorOf(suit) - fallHeight(suit) - 20.0;
    for (double const inset : zeroAndLegalInsets(suit)) {
        SCOPED_TRACE(inset);
        double const high =
            inset == 0.0 ? topOf(suit) + 20.0 : insetHoldsFrom(suit) - insetReturn(inset);
        double previous = spineRidgeRearMm(suit, high, inset);
        for (double u = high; u >= low; u -= 1.0) {
            double const here = spineRidgeRearMm(suit, u, inset);
            ASSERT_GE(here, previous) << u;
            ASSERT_GE(here, rearPlane(suit)) << u;
            previous = here;
        }
    }
}

TEST_P(SpineRidgeTest, TheBottomIsTheFallsEndStrictlyBelowTheFloor) {
    suit::SuitType const suit = GetParam();
    EXPECT_NEAR(spineRidgeBottomMm(suit), floorOf(suit) - fallHeight(suit), 1e-9);
    EXPECT_LT(spineRidgeBottomMm(suit), floorOf(suit));
}

TEST_P(SpineRidgeTest, TheBoundsReachTwoWallsBelowTheBottom) {
    suit::SuitType const suit = GetParam();
    EXPECT_LE(spineRidgeBounds(suit).low[2], spineRidgeBottomMm(suit) - (2.0 * k_pack_shell_mm));
}

TEST_P(SpineRidgeTest, JustBelowTheBottomEveryBoundsPointIsOutsideAtEveryInset) {
    suit::SuitType const suit = GetParam();
    double const u = spineRidgeBottomMm(suit) - 0.01;
    PackBounds const box = spineRidgeBounds(suit);
    for (double const inset : legalInsets(suit)) {
        SCOPED_TRACE(inset);
        for (double r = box.low[0]; r <= box.high[0]; r += 3.0) {
            for (double f = box.low[1]; f <= box.high[1]; f += 3.0) {
                ASSERT_GE(spineRidgeOutsideMm(suit, r, f, u, inset), 0.0) << r << " " << f;
            }
        }
    }
}

TEST_P(SpineRidgeTest, InTheFallNothingBehindThePlaneIsInside) {
    suit::SuitType const suit = GetParam();
    PackBounds const box = spineRidgeBounds(suit);
    for (double const inset : zeroAndLegalInsets(suit)) {
        SCOPED_TRACE(inset);
        double const plane = rearPlane(suit);
        for (double u = spineRidgeBottomMm(suit); u <= floorOf(suit); u += 1.0) {
            for (double r = box.low[0]; r <= box.high[0]; r += 3.0) {
                for (double f = box.low[1]; f < plane; f += 1.0) {
                    ASSERT_GE(spineRidgeOutsideMm(suit, r, f, u, inset), 0.0)
                        << r << " " << f << " " << u;
                }
            }
        }
    }
}

TEST_P(SpineRidgeTest, InsetZeroIsThePlainRidgeExactly) {
    suit::SuitType const suit = GetParam();
    for (double u = floorOf(suit) - 20.0; u <= topOf(suit) + 20.0; u += 1.0) {
        ASSERT_EQ(spineRidgeRearMm(suit, u, 0.0), spineRidgeRearMm(suit, u)) << u;
    }
    forSpineGrid(suit, [&](double r, double f, double u) {
        ASSERT_EQ(spineRidgeOutsideMm(suit, r, f, u, 0.0), spineRidgeOutsideMm(suit, r, f, u));
    });
    expectSameGeometry(buildSpineRidgeMesh(suit, k_joint, 0.0), cachedSpineRidge(suit, k_joint));
}

TEST_P(SpineRidgeTest, TheInsetRidgeKeepsThePlainConsequencesOnEveryGridPoint) {
    suit::SuitType const suit = GetParam();
    std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
    double const low = topOf(suit) - (3.0 * k_pack_shell_mm);
    PackBounds const box = spineRidgeBounds(suit);
    for (double const inset : legalInsets(suit)) {
        SCOPED_TRACE(inset);
        forSpineGrid(suit, [&](double r, double f, double u) {
            double const value = spineRidgeOutsideMm(suit, r, f, u, inset);
            ASSERT_EQ(value, spineRidgeOutsideMm(suit, -r, f, u, inset));
            double const plane =
                u >= floorOf(suit) ? spineRidgeRearMm(suit, u, inset) : rearPlane(suit);
            bool const arm = nearArm(suit, r, f, u, 2.0 * k_pack_shell_mm);
            if (f < plane && u < low && !arm) ASSERT_GE(value, 0.0) << "behind the moved plane";
            if (u < spineRidgeBottomMm(suit) || (outsideByWidth(suit, r, u) && !arm)) {
                ASSERT_GE(value, 0.0);
            }
            if (exhaustCarveMm(rays, Vec3<double>{r, f, u}) > -k_pack_cell_mm) {
                ASSERT_GE(value, 0.0);
            }
            if (value < 0.0) {
                ASSERT_TRUE(r >= box.low[0] && r <= box.high[0] && f >= box.low[1] &&
                            f <= box.high[1] && u >= box.low[2] && u <= box.high[2]);
            }
        });
    }
}

TEST_P(SpineRidgeTest, TheInsetRidgeIsInsideOneMillimetreInsideItsRear) {
    suit::SuitType const suit = GetParam();
    std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
    double const walls = 3.0 * k_pack_shell_mm;
    double const high = hasSocketOnRidge(suit) ? topOf(suit) - walls
                                               : std::min(topOf(suit) - walls, crownBottom(suit));
    for (double const inset : legalInsets(suit)) {
        SCOPED_TRACE(inset);
        int rear_checked = 0;
        for (double u = floorOf(suit) + walls; u <= high; u += 1.0) {
            double const f = spineRidgeRearMm(suit, u, inset) + 1.0;
            if (inColumnRim(rays, 0.0, f, u)) continue;
            ++rear_checked;
            EXPECT_LT(spineRidgeOutsideMm(suit, 0.0, f, u, inset), 0.0) << u;
        }
        EXPECT_GT(rear_checked, 0);
    }
}

TEST_P(SpineRidgeTest, TheInsetRidgeLeavesNoGapOneMillimetreInsideTheCoreBack) {
    suit::SuitType const suit = GetParam();
    std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
    double const walls = 3.0 * k_pack_shell_mm;
    double const high = hasSocketOnRidge(suit) ? topOf(suit) - walls
                                               : std::min(topOf(suit) - walls, crownBottom(suit));
    for (double const inset : legalInsets(suit)) {
        SCOPED_TRACE(inset);
        int back_checked = 0;
        for (double u = std::ceil(floorOf(suit) + (4.0 * k_pack_shell_mm)); u <= std::floor(high);
             u += 1.0) {
            double const back = coreBack(suit, u);
            if (spineRidgeRearMm(suit, u, inset) > back) continue;  // Inside the body: no gap.
            if (inColumnRim(rays, 0.0, back + 1.0, u)) continue;
            ++back_checked;
            EXPECT_LT(spineRidgeOutsideMm(suit, 0.0, back + 1.0, u, inset), 0.0) << u;
        }
        EXPECT_GT(back_checked, 0);
    }
}

TEST_P(SpineRidgeTest, TheInsetLeavesTheSocketCupsAsTheyAre) {
    suit::SuitType const suit = GetParam();
    for (double const inset : legalInsets(suit)) {
        SCOPED_TRACE(inset);
        expectCupsInside(suit, inset);
    }
}

TEST_P(SpineRidgeTest, TheWholeSectionEndsUnderTheBossOrAtTheCrownWhichStillClosesWhenInset) {
    suit::SuitType const suit = GetParam();
    double const top = spineRidgeWholeSectionTopMm(suit);
    // On a suit with a shoulder arm, no higher than under the arm's blend.
    double const under_arm = armBandLow(suit);
    if (hasSocketOnRidge(suit)) {
        EXPECT_NEAR(top, std::min(topOf(suit) - (3.0 * k_pack_shell_mm), under_arm), k_tol);
        return;
    }
    EXPECT_NEAR(top, std::min(crownBottom(suit), under_arm), k_tol);
    // With an anvil the solid goes on above `T`; the crown's clauses hold below `T - 2 t`, so
    // there the inset solid still narrows upward through the crown's upper half.
    if (hasAnvil(suit)) {
        double const end = topOf(suit) - (2.0 * k_pack_shell_mm);
        double const middle = (crownBottom(suit) + topOf(suit)) / 2.0;
        for (double const inset : legalInsets(suit)) {
            SCOPED_TRACE(inset);
            double previous = widestInside(suit, middle, inset);
            int steps = 0;
            for (double u = middle + 10.0; u <= end; u += 10.0) {
                double const here = widestInside(suit, u, inset);
                EXPECT_LT(here, previous) << u;
                previous = here;
                ++steps;
            }
            EXPECT_GT(steps, 0);
            EXPECT_LT(widestInside(suit, end, inset), topHalfWidth(suit)) << "the crown narrows";
        }
        return;
    }
    PackBounds const box = spineRidgeBounds(suit);
    for (double const inset : legalInsets(suit)) {
        for (double r = 0.0; r <= box.high[0]; r += 3.0) {
            for (double f = box.low[1]; f <= box.high[1]; f += 3.0) {
                ASSERT_GE(spineRidgeOutsideMm(suit, r, f, topOf(suit), inset), 0.0);
            }
        }
    }
}

TEST_P(SpineRidgeTest, TheInsetMeshKeepsTheMeshClauses) {
    suit::SuitType const suit = GetParam();
    double const keep = whole(k_stow_gap) - 1.0;
    std::vector<WeaponBoxPose> const solids = stowSolids(suit);
    std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
    FrameOffsetMm const chest = chestJoint(suit);
    double const low = topOf(suit) - (3.0 * k_pack_shell_mm);
    for (double const inset : legalInsets(suit)) {
        SCOPED_TRACE(inset);
        EntityMeshData const& mesh = cachedSpineRidge(suit, chest, inset);
        ASSERT_FALSE(mesh.vertices.empty());
        expectClosed(mesh);
        EXPECT_GT(signedVolume(mesh), 0.0);
        EXPECT_LE(mesh.vertices.size(), k_suit_mesh_vertex_max);
        double const inset_plane = rearPlane(suit) + inset;
        double const held = insetHoldsFrom(suit) + k_pack_cell_mm;
        for (EntityVertex const& v : mesh.vertices) {
            V3 const p = bodyPoint(v, chest);
            Vec3<double> const at{p[0], p[1], p[2]};
            EXPECT_EQ(v.tone, static_cast<std::uint32_t>(MeshTone::k_primary));
            EXPECT_LE(std::fabs(spineRidgeOutsideMm(suit, p[0], p[1], p[2], inset)),
                      k_pack_cell_mm + k_tol);
            EXPECT_GE(p[2], spineRidgeBottomMm(suit) - k_pack_cell_mm - k_tol);
            bool const arm = nearArm(suit, p[0], p[1], p[2],
                                     (2.0 * k_pack_shell_mm) + k_suit_mesh_envelope_tolerance_mm);
            if (!arm) {
                EXPECT_LE(std::fabs(p[0]),
                          meshWidthLimit(suit, p[2]) + k_suit_mesh_envelope_tolerance_mm);
            }
            if (p[2] < low) EXPECT_GE(p[1], rearPlane(suit) - k_suit_mesh_envelope_tolerance_mm);
            if (p[2] >= held && p[2] < low && !arm) {
                EXPECT_GE(p[1], inset_plane - k_suit_mesh_envelope_tolerance_mm);
            }
            EXPECT_LE(exhaustCarveMm(rays, at), 0.0);
            for (WeaponBoxPose const& box : solids) {
                EXPECT_GE(weaponBoxOutsideMm(box, at), keep);
            }
        }
    }
}

// --- spineRidgeRearSeat ---

TEST_P(SpineRidgeTest, OnTheMirrorPlaneTheSeatLiesWithinAWallOfTheRuleFromTwoWallsAboveTheFloor) {
    suit::SuitType const suit = GetParam();
    double const walls = 3.0 * k_pack_shell_mm;
    double const high = hasSocketOnRidge(suit) ? topOf(suit) - walls
                                               : std::min(topOf(suit) - walls, crownBottom(suit));
    std::vector<double> insets = legalInsets(suit);
    insets.push_back(0.0);
    for (double const inset : insets) {
        SCOPED_TRACE(inset);
        int checked = 0;
        for (double u = std::ceil(floorOf(suit) + (2.0 * k_pack_shell_mm)); u <= high; u += 1.0) {
            double const rear = spineRidgeRearMm(suit, u, inset);
            ++checked;
            std::optional<SpineRidgeSeat> const seat = spineRidgeRearSeat(suit, 0.0, u, inset);
            ASSERT_TRUE(seat.has_value()) << u;
            EXPECT_GE(seat->point[1], rear - 0.01) << u;
            EXPECT_LE(seat->point[1], rear + k_pack_shell_mm) << u;
            EXPECT_EQ(seat->point[0], 0.0);
            EXPECT_EQ(seat->point[2], u);
        }
        EXPECT_GT(checked, 0);
    }
}

TEST_P(SpineRidgeTest, EverySeatIsOnTheZeroSetWithTheUnitOutwardGradientAndMirrors) {
    suit::SuitType const suit = GetParam();
    PackBounds const box = spineRidgeBounds(suit);
    std::vector<double> insets = legalInsets(suit);
    insets.push_back(0.0);
    for (double const inset : insets) {
        SCOPED_TRACE(inset);
        int seats = 0;
        for (double u = floorOf(suit) + 1.0; u <= box.high[2]; u += 9.0) {
            for (double r = 1.0; r <= box.high[0]; r += 7.0) {
                std::optional<SpineRidgeSeat> const seat = spineRidgeRearSeat(suit, r, u, inset);
                std::optional<SpineRidgeSeat> const twin = spineRidgeRearSeat(suit, -r, u, inset);
                ASSERT_EQ(seat.has_value(), twin.has_value()) << r << " " << u;
                if (!seat.has_value()) continue;
                ++seats;
                V3 const& p = seat->point;
                V3 const& n = seat->normal;
                EXPECT_LE(std::fabs(spineRidgeOutsideMm(suit, p[0], p[1], p[2], inset)), 0.01);
                EXPECT_NEAR(std::hypot(n[0], n[1], n[2]), 1.0, 1e-9);
                EXPECT_LT(n[1], 0.0);
                auto const value = [&](double dr, double df, double du) {
                    return spineRidgeOutsideMm(suit, p[0] + dr, p[1] + df, p[2] + du, inset);
                };
                V3 const gradient{value(1, 0, 0) - value(-1, 0, 0),
                                  value(0, 1, 0) - value(0, -1, 0),
                                  value(0, 0, 1) - value(0, 0, -1)};
                double const length = std::hypot(gradient[0], gradient[1], gradient[2]);
                for (std::size_t k = 0; k < 3; ++k) {
                    EXPECT_NEAR(n[k], gradient[k] / length, 1e-9);
                }
                EXPECT_NEAR(twin->point[0], -p[0], 1e-9);
                EXPECT_NEAR(twin->point[1], p[1], 1e-9);
                EXPECT_NEAR(twin->point[2], p[2], 1e-9);
                EXPECT_NEAR(twin->normal[0], -n[0], 1e-9);
                EXPECT_NEAR(twin->normal[1], n[1], 1e-9);
                EXPECT_NEAR(twin->normal[2], n[2], 1e-9);
            }
        }
        EXPECT_GT(seats, 0);
    }
}

TEST_P(SpineRidgeTest, TheSeatIsNulloptPastTheFlankBelowTheBottomAndAboveTheTop) {
    suit::SuitType const suit = GetParam();
    double const floor = floorOf(suit);
    double const low = topOf(suit) - (3.0 * k_pack_shell_mm);
    PackBounds const box = spineRidgeBounds(suit);
    std::vector<double> insets = legalInsets(suit);
    insets.push_back(0.0);
    for (double const inset : insets) {
        SCOPED_TRACE(inset);
        for (double u = floor + 1.0; u < std::min(low, armBandLow(suit)); u += 5.0) {
            double const foot = u <= floor + (2.0 * k_pack_shell_mm)
                                    ? k_spine_foot_half_width_mm[static_cast<std::size_t>(suit)]
                                    : 0.0;
            double const flank =
                std::max(spineRidgeHalfWidthMm(suit, u), foot) + k_pack_shell_mm + 0.01;
            EXPECT_FALSE(spineRidgeRearSeat(suit, flank, u, inset).has_value()) << u;
            EXPECT_FALSE(spineRidgeRearSeat(suit, -flank, u, inset).has_value()) << u;
        }
        EXPECT_FALSE(
            spineRidgeRearSeat(suit, 0.0, spineRidgeBottomMm(suit) - 1.0, inset).has_value());
        EXPECT_TRUE(spineRidgeRearSeat(suit, 0.0, floor - 1.0, inset).has_value());
        EXPECT_FALSE(spineRidgeRearSeat(suit, 0.0, box.high[2] + 1.0, inset).has_value());
        if (hasAnvil(suit)) {
            double const above = anvilTop(suit);
            for (double r = 0.0; r <= anvilHalfWidth(suit); r += 10.0) {
                EXPECT_FALSE(spineRidgeRearSeat(suit, r, above, inset).has_value()) << r;
            }
        } else if (!hasSocketOnRidge(suit)) {
            EXPECT_FALSE(spineRidgeRearSeat(suit, 0.0, topOf(suit), inset).has_value());
        }
    }
}

// --- the inset's return, every inset the precondition allows ---

// The precondition's bound on `rear_inset_mm`.
double insetBound(suit::SuitType suit) {
    return std::min(coreBack(suit, topOf(suit)), coreBack(suit, floorOf(suit))) +
           k_spine_ridge_sink_mm - rearPlane(suit);
}

// DEEP's armour insets, one small value and the legal insets, kept below the bound.
std::vector<double> returnInsets(suit::SuitType suit) {
    std::vector<double> insets;
    for (double const inset : {10.0, 28.0, 31.0}) {
        if (inset < insetBound(suit)) insets.push_back(inset);
    }
    for (double const inset : legalInsets(suit)) insets.push_back(inset);
    return insets;
}

TEST_P(SpineRidgeTest, InTheReturnTheRearFallsStrictlyFromTheInsetPlaneToThePlane) {
    suit::SuitType const suit = GetParam();
    double const holds = insetHoldsFrom(suit);
    double const plane = rearPlane(suit);
    for (double const inset : returnInsets(suit)) {
        SCOPED_TRACE(inset);
        double const below_return = holds - insetReturn(inset);
        EXPECT_EQ(spineRidgeRearMm(suit, holds, inset), plane + inset);
        EXPECT_EQ(spineRidgeRearMm(suit, holds + 1.0, inset), plane + inset);
        EXPECT_EQ(spineRidgeRearMm(suit, below_return, inset), plane);
        EXPECT_EQ(spineRidgeRearMm(suit, below_return - 1.0, inset), plane);
        double previous = plane + inset;
        int between = 0;
        for (double u = holds - 0.25; u > below_return; u -= 0.25) {
            double const here = spineRidgeRearMm(suit, u, inset);
            ++between;
            ASSERT_GT(here, plane) << u;
            ASSERT_LT(here, plane + inset) << u;
            ASSERT_LT(here, previous) << u;
            previous = here;
        }
        EXPECT_GT(between, 0);
        for (double u = floorOf(suit); u >= spineRidgeBottomMm(suit) - 10.0; u -= 0.5) {
            ASSERT_EQ(spineRidgeRearMm(suit, u, inset), spineRidgeRearMm(suit, u, 0.0)) << u;
        }
    }
}

TEST_P(SpineRidgeTest, TheReturnEndsAboveTheFloorUpToTheInsetsBound) {
    suit::SuitType const suit = GetParam();
    double const largest = std::nextafter(insetBound(suit), 0.0);
    EXPECT_GT(insetHoldsFrom(suit) - insetReturn(largest), floorOf(suit));
}

// --- the foot ---

double footHalfWidth(suit::SuitType suit) {
    return k_spine_foot_half_width_mm[static_cast<std::size_t>(suit)];
}

TEST_P(SpineRidgeTest, TheFootIsWiderThanTheStemAtTheFloorAndNarrowerThanTheTop) {
    suit::SuitType const suit = GetParam();
    EXPECT_GT(footHalfWidth(suit), spineRidgeHalfWidthMm(suit, floorOf(suit)));
    EXPECT_LT(footHalfWidth(suit), spineRidgeHalfWidthMm(suit, topOf(suit)));
}

TEST_P(SpineRidgeTest, AtAndBelowTheFloorEveryPointAWallPastTheFootIsOutside) {
    suit::SuitType const suit = GetParam();
    double const limit = footHalfWidth(suit) +
                         k_spine_foot_flare_mm[static_cast<std::size_t>(suit)] + k_pack_shell_mm;
    PackBounds const box = spineRidgeBounds(suit);
    for (double const inset : zeroAndLegalInsets(suit)) {
        SCOPED_TRACE(inset);
        forSpineGrid(suit, [&](double r, double f, double u) {
            if (u > floorOf(suit)) return;
            if (std::fabs(r) >= limit) ASSERT_GE(spineRidgeOutsideMm(suit, r, f, u, inset), 0.0);
        });
        for (double u = floorOf(suit); u >= box.low[2]; u -= 1.0) {
            for (double f = box.low[1]; f <= box.high[1]; f += 1.0) {
                ASSERT_GE(spineRidgeOutsideMm(suit, limit, f, u, inset), 0.0) << f << " " << u;
            }
        }
    }
}

TEST_P(SpineRidgeTest, TheFootsUndersideIsSolidAcrossItsWidthUnlessCarved) {
    suit::SuitType const suit = GetParam();
    std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
    double const t = k_pack_shell_mm;
    double const across = footHalfWidth(suit) - (2.0 * t);
    for (double const inset : zeroAndLegalInsets(suit)) {
        SCOPED_TRACE(inset);
        int checked = 0;
        for (double u = spineRidgeBottomMm(suit) + t; u <= floorOf(suit) - t; u += 1.0) {
            double const f = spineRidgeRearMm(suit, u, 0.0) + 1.0;
            for (double r = -across; r <= across; r += 1.0) {
                if (inColumnRim(rays, r, f, u)) continue;
                ++checked;
                ASSERT_LT(spineRidgeOutsideMm(suit, r, f, u, inset), 0.0) << r << " " << u;
            }
        }
        EXPECT_GT(checked, 0);
    }
}

TEST_P(SpineRidgeTest, JustAboveTheFootsTopTheRidgeIsNoWiderThanTheStem) {
    suit::SuitType const suit = GetParam();
    double const u = floorOf(suit) + (2.0 * k_pack_shell_mm) + 1.0;
    double const stem = spineRidgeHalfWidthMm(suit, u) + k_pack_shell_mm;
    PackBounds const box = spineRidgeBounds(suit);
    for (double const inset : zeroAndLegalInsets(suit)) {
        for (double r = stem + 0.01; r <= footHalfWidth(suit) + (2.0 * k_pack_shell_mm); r += 0.5) {
            for (double f = box.low[1]; f <= box.high[1]; f += 1.0) {
                ASSERT_GE(spineRidgeOutsideMm(suit, r, f, u, inset), 0.0)
                    << inset << " " << r << " " << f;
                ASSERT_GE(spineRidgeOutsideMm(suit, -r, f, u, inset), 0.0)
                    << inset << " " << r << " " << f;
            }
        }
    }
}

TEST_P(SpineRidgeTest, TheMeshDrawsTheFootWiderThanTheStemBelowTheFloor) {
    suit::SuitType const suit = GetParam();
    FrameOffsetMm const chest = chestJoint(suit);
    double const low = floorOf(suit) - k_pack_shell_mm;
    double const stem = spineRidgeHalfWidthMm(suit, floorOf(suit)) + k_pack_shell_mm;
    for (double const inset : zeroAndLegalInsets(suit)) {
        SCOPED_TRACE(inset);
        EntityMeshData const& mesh = cachedSpineRidge(suit, chest, inset);
        EXPECT_TRUE(std::ranges::any_of(mesh.vertices, [&](EntityVertex const& v) {
            V3 const p = bodyPoint(v, chest);
            return p[2] < low && std::fabs(p[0]) > stem;
        }));
    }
}

TEST_P(SpineRidgeTest, BelowTheFloorTheSeatMissesPastTheFootAndMeetsTheUndersideAcrossIt) {
    suit::SuitType const suit = GetParam();
    std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
    double const t = k_pack_shell_mm;
    double const bottom = spineRidgeBottomMm(suit);
    double const floor = floorOf(suit);
    double const past =
        footHalfWidth(suit) + k_spine_foot_flare_mm[static_cast<std::size_t>(suit)] + t + 1.0;
    double const across = footHalfWidth(suit) - (2.0 * t);
    for (double const inset : zeroAndLegalInsets(suit)) {
        SCOPED_TRACE(inset);
        for (double u = bottom + 0.5; u < floor; u += 2.0) {
            EXPECT_FALSE(spineRidgeRearSeat(suit, past, u, inset).has_value()) << u;
            EXPECT_FALSE(spineRidgeRearSeat(suit, -past, u, inset).has_value()) << u;
        }
        int hits = 0;
        for (double u = bottom + t; u <= floor - t; u += 2.0) {
            double const rear = spineRidgeRearMm(suit, u, 0.0);
            for (double r = -across; r <= across; r += 4.0) {
                if (inColumnRim(rays, r, rear, u)) continue;
                std::optional<SpineRidgeSeat> const seat = spineRidgeRearSeat(suit, r, u, inset);
                ASSERT_TRUE(seat.has_value()) << r << " " << u;
                ++hits;
                double const slope =
                    spineRidgeRearMm(suit, u + 0.5, 0.0) - spineRidgeRearMm(suit, u - 0.5, 0.0);
                EXPECT_LE(rear - seat->point[1], k_pack_shell_mm * std::sqrt(1.0 + (slope * slope)))
                    << r << " " << u;
                EXPECT_LE(seat->point[1] - rear, k_pack_shell_mm) << r << " " << u;
            }
        }
        EXPECT_GT(hits, 0);
    }
}

// --- the flare ---

double footFlare(suit::SuitType suit) {
    return k_spine_foot_flare_mm[static_cast<std::size_t>(suit)];
}

// The largest `|r|` inside the ridge at height `u`, over the foot's depth from the fall's rear
// curve to its flat front: the drawn half width of the foot there.
double footReach(suit::SuitType suit, double u) {
    double const rear = spineRidgeRearMm(suit, u, 0.0);
    double const front = coreBack(suit, floorOf(suit)) + k_spine_ridge_sink_mm;
    double reach = 0.0;
    for (double r = 0.0; r <= footHalfWidth(suit) + footFlare(suit) + (2.0 * k_pack_shell_mm);
         r += 0.25) {
        for (double f = rear; f <= std::max(rear, front); f += 1.0) {
            if (spineRidgeOutsideMm(suit, r, f, u) < 0.0) {
                reach = r;
                break;
            }
        }
    }
    return reach;
}

TEST(SpineFootFlareTest, EveryFlareIsAtLeastATrunkRadiusAndAtMost45) {
    for (double const flare : k_spine_foot_flare_mm) {
        EXPECT_GE(flare, render::k_thruster_stalk_radius_mm);
        EXPECT_LE(flare, 45.0);
    }
}

TEST_P(SpineRidgeTest, TheFootIsWiderNearItsBottomThanNearTheFloor) {
    suit::SuitType const suit = GetParam();
    double const t = k_pack_shell_mm;
    double const low = footReach(suit, spineRidgeBottomMm(suit) + t);
    double const high = footReach(suit, floorOf(suit) - t);
    EXPECT_GT(low, high);
    EXPECT_GE(low, footHalfWidth(suit) + render::k_thruster_stalk_radius_mm - (2.0 * t));
    EXPECT_LT(low, footHalfWidth(suit) + footFlare(suit) + t);
}

// Along the diagonal from the square corner `(W + D, B)` inward, the first millimetre is outside:
// the corner is rounded, not a tip.
TEST_P(SpineRidgeTest, TheFootsLowerOuterCornerIsRounded) {
    suit::SuitType const suit = GetParam();
    double const corner_r = footHalfWidth(suit) + footFlare(suit);
    double const bottom = spineRidgeBottomMm(suit);
    double const rear = spineRidgeRearMm(suit, bottom, 0.0);
    int checked = 0;
    for (double const inset : zeroAndLegalInsets(suit)) {
        SCOPED_TRACE(inset);
        for (double f = rear; f <= rear + k_spine_ridge_sink_mm; f += 2.0) {
            for (double s = 0.25; s <= 1.0; s += 0.25) {
                for (double const r : {corner_r - s, -(corner_r - s)}) {
                    ++checked;
                    EXPECT_GT(spineRidgeOutsideMm(suit, r, f, bottom + s, inset), 0.0)
                        << r << " " << f << " " << s;
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

TEST_P(SpineRidgeTest, TheBoundsHoldTheFlaredFoot) {
    suit::SuitType const suit = GetParam();
    PackBounds const box = spineRidgeBounds(suit);
    EXPECT_GE(box.high[0], footHalfWidth(suit) + footFlare(suit) + (2.0 * k_pack_shell_mm));
    EXPECT_EQ(box.low[0], -box.high[0]);
}

// --- the tube roots inside the ridge ---

TEST_P(SpineRidgeTest, EveryTubeRootLiesInsideTheRidgeOneRadiusInFromItsFlank) {
    suit::SuitType const suit = GetParam();
    BodyProportions const& p = proportions(suit);
    int roots = 0;
    for (StowSlot const slot : {StowSlot::k_small, StowSlot::k_medium}) {
        auto const right = tubeArm(suit, slot, TubeSide::k_right);
        auto const left = tubeArm(suit, slot, TubeSide::k_left);
        ASSERT_EQ(right.has_value(), left.has_value());
        if (!right.has_value()) continue;
        ++roots;
        EXPECT_EQ(left->base, mirroredAcrossRight(right->base));
        EXPECT_EQ(left->base_tangent, mirroredDirection(right->base_tangent));
        double const up = whole(right->base.up);
        double const across = whole(right->base.right);
        double const forward = whole(right->base.forward);
        double const radius = whole(right->radius);
        EXPECT_EQ(std::fmod(across, 5.0), 0.0);
        double const drawn_back = -whole(torsoHalfForwardAt(p, right->base.up) + (p.inflation / 2));
        EXPECT_EQ(forward,
                  std::max(drawn_back - radius - whole(k_stow_gap), rearPlane(suit) + radius));
        double outer = 0.0;
        for (double x = 0.0; x < 1000.0; x += 0.25) {
            if (spineRidgeOutsideMm(suit, x, forward, up) < 0.0) outer = x;
        }
        EXPECT_LE(across, outer - radius);
        EXPECT_LT(outer - radius - 5.0, across);
        EXPECT_LT(spineRidgeOutsideMm(suit, across, forward, up), 0.0);
    }
    EXPECT_GT(roots, 0);
}

// --- the k_backpack and k_shin clauses, every faction ---

class DrawnPackTest : public ::testing::TestWithParam<std::tuple<render::Faction, suit::SuitType>> {
   protected:
    static suit::SuitType suitType() { return std::get<1>(GetParam()); }
    static render::SuitMeshStyle style() {
        return render::factionStyle(std::get<0>(GetParam())).mesh;
    }
};

INSTANTIATE_TEST_SUITE_P(EveryFactionAndSuit, DrawnPackTest,
                         ::testing::Combine(::testing::ValuesIn(k_factions),
                                            ::testing::ValuesIn(k_suits)));

TEST_P(DrawnPackTest, ThePackSlotHoldsItsStylesRidgeThenTheSocketsAndNothingBelowTheFloor) {
    suit::SuitType const suit = suitType();
    FrameOffsetMm const chest = chestJoint(suit);
    ArmorLayout const layout = armorLayout(suit);
    EntityMeshData expected;
    if (style().armour == render::ArmourStyle::k_faceted_plates) {
        expected = cachedPackRidge(suit, chest);
    } else if (style().armour == render::ArmourStyle::k_scale_plates) {
        double const inset =
            layout.abdomen_chevrons > 0
                ? static_cast<double>(
                      (k_plate_seat_gap + (3 * layout.plate_thickness)).numerical_value_in(mm))
                : 0.0;
        expected = buildDrawnSpineRidgeMesh(suit, chest, inset);
    }
    bool const cup = style().armour == render::ArmourStyle::k_faceted_plates;
    for (ArmSocket const& s : armSockets(suit)) {
        appendMesh(expected,
                   cup ? buildArmSocketMesh(s, chest)
                       : buildArmPadMesh(s, chest, render::MeshQuality::k_high,
                                         style().armour == render::ArmourStyle::k_scale_plates
                                             ? ArmPadShading::k_faceted
                                             : ArmPadShading::k_smooth));
    }
    auto const layers = buildSuitMeshes(suit, style());
    std::span<BodyPart const> const body = suitCoreBody(suit);
    int packs = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body[i].kind != BodyPartKind::k_backpack) continue;
        ++packs;
        if (style().armour == render::ArmourStyle::k_scale_plates) {
            // The ridge's flat skin copies sit between its vertices and the pads'.
            expectSameCorners(layers[i].base, expected);
        } else {
            expectSameGeometry(layers[i].base, expected);
        }
        EXPECT_EQ(
            layers[i].armor.vertices.empty(),
            style().armour != render::ArmourStyle::k_scale_plates || layout.abdomen_chevrons == 0);
        for (EntityVertex const& v : layers[i].base.vertices) {
            EXPECT_NE(v.tone, static_cast<std::uint32_t>(MeshTone::k_emissive));
            double const lowest = style().armour == render::ArmourStyle::k_scale_plates ||
                                          style().armour == render::ArmourStyle::k_faceted_plates
                                      ? spineRidgeBottomMm(suit)
                                      : floorOf(suit);
            EXPECT_GE(bodyPoint(v, chest)[2], lowest - k_pack_cell_mm - k_tol);
        }
    }
    EXPECT_EQ(packs, 1);
}

TEST_P(DrawnPackTest, TheShinBaseIsTheAnatomySkinWithNoHousing) {
    suit::SuitType const suit = suitType();
    auto const layers = buildSuitMeshes(suit, style());
    std::span<BodyPart const> const body = suitCoreBody(suit);
    int shins = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body[i].kind != BodyPartKind::k_shin || body[i].side == BodySide::k_left) continue;
        ++shins;
        EntityMeshData const want = style().armour == render::ArmourStyle::k_grown_muscle
                                        ? buildCoreSkinPartMesh(suit, i)
                                        : buildUndersuitPartMesh(suit, i);
        ASSERT_EQ(layers[i].base.vertices.size(), want.vertices.size());
        EXPECT_EQ(layers[i].base.indices, want.indices);
        for (std::size_t v = 0; v < want.vertices.size(); ++v) {
            ASSERT_EQ(layers[i].base.vertices[v].position, want.vertices[v].position) << v;
        }
    }
    EXPECT_EQ(shins, 1);
}

// --- smoke: MERC's suit meshes end the pack in the fall and root the mains in it ---

TEST_P(PackRidgeTest, MercSuitMeshesDrawTheFallAndRootEveryMainStiltInIt) {
    suit::SuitType const suit = GetParam();
    FrameOffsetMm const chest = chestJoint(suit);
    auto const layers = buildSuitMeshes(suit, render::factionStyle(render::Faction::k_merc).mesh);
    std::span<BodyPart const> const body = suitCoreBody(suit);
    int packs = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body[i].kind != BodyPartKind::k_backpack) continue;
        ++packs;
        double lowest = std::numeric_limits<double>::infinity();
        for (EntityVertex const& v : layers[i].base.vertices) {
            lowest = std::min(lowest, bodyPoint(v, chest)[2]);
        }
        EXPECT_LT(lowest, floorOf(suit) - k_pack_shell_mm) << "the slot draws the fall";
    }
    EXPECT_EQ(packs, 1);
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    std::span<render::ThrusterRoot const> const roots = render::thrusterRoots(suit);
    ASSERT_EQ(roots.size(), pods.size());
    int mains = 0;
    for (std::size_t i = 0; i < pods.size(); ++i) {
        if (!render::isMainThruster(pods[i].role)) continue;
        ++mains;
        V3 const root{whole(roots[i].point.right), whole(roots[i].point.forward),
                      whole(roots[i].point.up)};
        V3 const orb{whole(pods[i].center.right), whole(pods[i].center.forward),
                     whole(pods[i].center.up)};
        EXPECT_LT(packRidgeOutsideMm(suit, root[0], root[1], root[2]), 0.0) << "pod " << i;
        EXPECT_GE(packRidgeOutsideMm(suit, (root[0] + orb[0]) / 2.0, (root[1] + orb[1]) / 2.0,
                                     (root[2] + orb[2]) / 2.0),
                  0.0)
            << "pod " << i << ": the stilt's midpoint is past its exit";
    }
    EXPECT_GT(mains, 0);
}

// --- the anvil ---

// Only the heavy's ridge carries an anvil (its arm sockets sit off the ridge's top).
TEST(SpineAnvilTest, OnlyTheHeavyHasAnAnvil) {
    EXPECT_FALSE(spineAnvil(suit::SuitType::k_light).has_value());
    EXPECT_FALSE(spineAnvil(suit::SuitType::k_medium).has_value());
    EXPECT_TRUE(spineAnvil(suit::SuitType::k_heavy).has_value());
}

// The anvil overhangs the ridge's top, stands above the pack's top and reaches forward past the
// pack's rear.
TEST(SpineAnvilTest, TheAnvilIsWiderThanTheRidgeTopAboveThePackTopAndForeOfTheRear) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    std::optional<SpineAnvil> const anvil = spineAnvil(suit);
    ASSERT_TRUE(anvil.has_value());
    double const top = topOf(suit);
    EXPECT_GT(anvil->half_width, spineRidgeHalfWidthMm(suit, top));
    EXPECT_GT(anvil->top, top);
    EXPECT_GT(anvil->front, rearPlane(suit));
}

// The anvil's middle and its outer top corner region are ridge (neither is carved on the heavy at
// rest: no firable column or helmet sweep reaches them).
TEST(SpineAnvilTest, TheAnvilsMiddleAndUpperFlankAreInsideTheRidge) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    std::optional<SpineAnvil> const anvil = spineAnvil(suit);
    ASSERT_TRUE(anvil.has_value());
    double const t = k_pack_shell_mm;
    double const f = (rearPlane(suit) + anvil->front) / 2.0;
    EXPECT_LE(spineRidgeOutsideMm(suit, 0.0, f, (topOf(suit) + anvil->top) / 2.0), 0.0);
    EXPECT_LE(spineRidgeOutsideMm(suit, anvil->half_width - (2.0 * t), f, anvil->top - (2.0 * t)),
              0.0);
}

// The ridge's bounds cover the anvil grown by the shell.
TEST(SpineAnvilTest, TheRidgeBoundsCoverTheAnvil) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    std::optional<SpineAnvil> const anvil = spineAnvil(suit);
    ASSERT_TRUE(anvil.has_value());
    double const t = k_pack_shell_mm;
    PackBounds const box = spineRidgeBounds(suit);
    EXPECT_GE(box.high[0], anvil->half_width + (2.0 * t));
    EXPECT_LE(box.low[0], -(anvil->half_width + (2.0 * t)));
    EXPECT_GE(box.high[1], anvil->front + t);
    EXPECT_GE(box.high[2], anvil->top + (2.0 * t));
}

}  // namespace
}  // namespace unbound::render3d
