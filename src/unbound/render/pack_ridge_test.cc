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
#include <span>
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
#include "src/unbound/render/suit_mesh.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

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

FrameOffsetMm chestJoint(suit::SuitType suit) {
    return suitSkeleton(suit).joint[static_cast<std::size_t>(Bone::k_chest)];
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

TEST_P(PackRidgeTest, ThreeWallsAboveTheFloorTheRidgeIsExactlyTheBodyAndHasAnInside) {
    suit::SuitType const suit = GetParam();
    double const clear = floorOf(suit) + (3.0 * k_pack_shell_mm);
    std::size_t inside = 0;
    forPackGrid(suit, [&](double r, double f, double u) {
        if (u < clear) return;
        double const value = packRidgeOutsideMm(suit, r, f, u);
        ASSERT_EQ(value, packBodyOutsideMm(suit, r, f, u));
        if (value < 0.0) ++inside;
    });
    EXPECT_GT(inside, 0U) << "the spine stands above the floor";
}

TEST_P(PackRidgeTest, EveryPointBelowTheFloorIsOutside) {
    suit::SuitType const suit = GetParam();
    double const below = floorOf(suit) - 0.5;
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

TEST_P(PackRidgeTest, NeverBelowTheBodysValueSoNoOutsidePointComesIn) {
    suit::SuitType const suit = GetParam();
    forPackGrid(suit, [&](double r, double f, double u) {
        double const body = packBodyOutsideMm(suit, r, f, u);
        double const ridge = packRidgeOutsideMm(suit, r, f, u);
        ASSERT_GE(ridge, body);
        if (body > 0.0) ASSERT_GT(ridge, 0.0);
    });
}

TEST_P(PackRidgeTest, MirrorsExactlyInRight) {
    suit::SuitType const suit = GetParam();
    forPackGrid(suit, [&](double r, double f, double u) {
        ASSERT_EQ(packRidgeOutsideMm(suit, r, f, u), packRidgeOutsideMm(suit, -r, f, u));
    });
}

TEST_P(PackRidgeTest, AlongEveryExhaustColumnTheRidgeNeverDropsBelowTheBody) {
    suit::SuitType const suit = GetParam();
    std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
    ASSERT_FALSE(rays.empty());
    for (ExhaustRay const& ray : rays) {
        for (double along = 0.0; along <= ray.length; along += 5.0) {
            Vec3<double> const p = ray.origin + (ray.direction * along);
            ASSERT_GE(packRidgeOutsideMm(suit, p.x, p.y, p.z),
                      packBodyOutsideMm(suit, p.x, p.y, p.z))
                << "pod " << ray.pod;
        }
    }
}

TEST_P(PackRidgeTest, TheValueIsDeterministic) {
    suit::SuitType const suit = GetParam();
    forPackGrid(suit, [&](double r, double f, double u) {
        ASSERT_EQ(packRidgeOutsideMm(suit, r, f, u), packRidgeOutsideMm(suit, r, f, u));
    });
}

// --- buildPackRidgeMesh ---

TEST_P(PackRidgeTest, TheMeshIsClosedOutwardUnitNormalPrimaryAndWithinTheMaximum) {
    EntityMeshData const mesh = buildPackRidgeMesh(GetParam(), k_joint);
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

TEST_P(PackRidgeTest, NoVertexLiesACellBelowTheFloorAndTheRidgeStandsAboveIt) {
    suit::SuitType const suit = GetParam();
    double const floor = floorOf(suit);
    double lowest = std::numeric_limits<double>::infinity();
    double highest = -lowest;
    for (EntityVertex const& v : buildPackRidgeMesh(suit, k_joint).vertices) {
        double const up = bodyPoint(v, k_joint)[2];
        lowest = std::min(lowest, up);
        highest = std::max(highest, up);
    }
    EXPECT_GE(lowest, floor - k_pack_cell_mm - k_tol);
    EXPECT_GT(highest, floor + (3.0 * k_pack_shell_mm));
}

TEST_P(PackRidgeTest, EveryVertexLiesWithinOneCellOfTheZeroSet) {
    suit::SuitType const suit = GetParam();
    for (EntityVertex const& v : buildPackRidgeMesh(suit, k_joint).vertices) {
        V3 const p = bodyPoint(v, k_joint);
        EXPECT_LE(std::fabs(packRidgeOutsideMm(suit, p[0], p[1], p[2])), k_pack_cell_mm + k_tol);
    }
}

TEST_P(PackRidgeTest, TwoBuildsAreIdentical) {
    EntityMeshData const a = buildPackRidgeMesh(GetParam(), k_joint);
    EntityMeshData const b = buildPackRidgeMesh(GetParam(), k_joint);
    expectSameGeometry(a, b);
    for (std::size_t v = 0; v < a.vertices.size(); ++v) {
        ASSERT_EQ(a.vertices[v].tone, b.vertices[v].tone);
    }
}

// --- the clearances of the k_backpack clause ---

TEST_P(PackRidgeTest, EveryRidgeVertexKeepsTheStowGapLessOneMillimetreFromEveryStowSolid) {
    suit::SuitType const suit = GetParam();
    double const keep = whole(k_stow_gap) - 1.0;
    std::vector<WeaponBoxPose> const solids = stowSolids(suit);
    ASSERT_FALSE(solids.empty());
    FrameOffsetMm const chest = chestJoint(suit);
    for (EntityVertex const& v : buildPackRidgeMesh(suit, chest).vertices) {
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
    for (EntityVertex const& v : buildPackRidgeMesh(suit, chest).vertices) {
        V3 const p = bodyPoint(v, chest);
        EXPECT_LE(exhaustCarveMm(rays, Vec3<double>{p[0], p[1], p[2]}), 0.0);
    }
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

TEST_P(DrawnPackTest, ThePackSlotIsTheRidgeThenTheSocketsWithNoArmourAndNothingBelowTheFloor) {
    suit::SuitType const suit = suitType();
    FrameOffsetMm const chest = chestJoint(suit);
    EntityMeshData expected = style().armour == render::ArmourStyle::k_faceted_plates
                                  ? buildPackRidgeMesh(suit, chest)
                                  : buildSpineRidgeMesh(suit, chest);
    for (ArmSocket const& s : armSockets(suit)) appendMesh(expected, buildArmSocketMesh(s, chest));
    auto const layers = buildSuitMeshes(suit, style());
    std::span<BodyPart const> const body = suitCoreBody(suit);
    int packs = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body[i].kind != BodyPartKind::k_backpack) continue;
        ++packs;
        expectSameGeometry(layers[i].base, expected);
        EXPECT_TRUE(layers[i].armor.vertices.empty());
        for (EntityVertex const& v : layers[i].base.vertices) {
            EXPECT_NE(v.tone, static_cast<std::uint32_t>(MeshTone::k_emissive));
            EXPECT_GE(bodyPoint(v, chest)[2], floorOf(suit) - k_pack_cell_mm - k_tol);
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

}  // namespace
}  // namespace unbound::render3d
