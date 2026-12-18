/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <tuple>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/thruster_exhaust.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_housing.hpp"
#include "src/unbound/animation/thruster_layout_check.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/female_form.hpp"
#include "src/unbound/render/merc_armour_mesh.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "src/unbound/render/plate_mesh.hpp"
#include "src/unbound/render/suit_mesh.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/anatomy.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/female_body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

// buildSuitMeshes' gender overload against suit_mesh.hpp: the male result equals the 3-argument
// one, the female non-faceted result swaps only the anatomy bases, the female faceted (MERC)
// armour covers the bust and keeps the male clause's envelope and clearances on the female
// solids, and the pack switch empties only the backpack.
namespace unbound::render3d {
namespace {

using V3 = std::array<double, 3>;
using Layers = std::array<SuitPartMeshes, k_body_part_max>;

constexpr std::array<suit::SuitType, 3> k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                                                suit::SuitType::k_heavy};

render::SuitMeshStyle styleOf(render::Faction faction) {
    return render::factionStyle(faction).mesh;
}

double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

V3 rfu(FrameOffsetMm const& o) {
    return {static_cast<double>(o.right.numerical_value_in(mm)),
            static_cast<double>(o.forward.numerical_value_in(mm)),
            static_cast<double>(o.up.numerical_value_in(mm))};
}

double dist(V3 const& a, V3 const& b) { return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]); }

// Body-frame (right, forward, up) mm of a mesh vertex moved back by the bone's rest joint.
V3 bodyFramePoint(std::array<float, 3> const& position, FrameOffsetMm const& joint) {
    V3 const j = rfu(joint);
    return {position[0] + j[0], position[2] + j[1], position[1] + j[2]};
}

FrameOffsetMm jointOf(suit::SuitType suit, BodyPart const& part) {
    return suitSkeleton(suit)
        .joint[static_cast<std::size_t>(bodyPartBones(part.kind, part.side).bone)];
}

void expectSameMesh(EntityMeshData const& a, EntityMeshData const& b) {
    ASSERT_EQ(a.vertices.size(), b.vertices.size());
    ASSERT_EQ(a.indices, b.indices);
    for (std::size_t v = 0; v < a.vertices.size(); ++v) {
        EntityVertex const& x = a.vertices[v];
        EntityVertex const& y = b.vertices[v];
        ASSERT_EQ(x.position, y.position) << v;
        ASSERT_EQ(x.normal, y.normal) << v;
        ASSERT_EQ(x.tone, y.tone) << v;
        ASSERT_EQ(x.skin_ring, y.skin_ring) << v;
        ASSERT_EQ(x.skin_girth_mm, y.skin_girth_mm) << v;
        ASSERT_EQ(x.skin_t_mm, y.skin_t_mm) << v;
    }
}

void expectSameParts(Layers const& a, Layers const& b) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        expectSameMesh(a[i].base, b[i].base);
        expectSameMesh(a[i].armor, b[i].armor);
        expectSameMesh(a[i].shell, b[i].shell);
    }
}

bool empty(EntityMeshData const& m) { return m.vertices.empty() && m.indices.empty(); }

// One build per (suit, gender, faction, pack) at k_high, kept for the whole run.
Layers const& cached(suit::SuitType suit, Gender gender, render::Faction faction,
                     SuitPackBuild pack = SuitPackBuild::k_built) {
    static std::map<std::tuple<int, int, int, int>, Layers> cache;
    auto const key = std::tuple{static_cast<int>(suit), static_cast<int>(gender),
                                static_cast<int>(faction), static_cast<int>(pack)};
    auto it = cache.find(key);
    if (it == cache.end()) {
        it = cache
                 .emplace(key, buildSuitMeshes(suit, gender, styleOf(faction),
                                               render::MeshQuality::k_high, pack))
                 .first;
    }
    return it->second;
}

std::string suitName(::testing::TestParamInfo<suit::SuitType> const& info) {
    return std::string(suit::name(info.param));
}

// --- male equality ---

class GenderOverloadMaleTest : public ::testing::TestWithParam<suit::SuitType> {};

INSTANTIATE_TEST_SUITE_P(EverySuit, GenderOverloadMaleTest, ::testing::ValuesIn(k_suits), suitName);

TEST_P(GenderOverloadMaleTest, MercAtHighEqualsTheThreeArgumentBuild) {
    expectSameParts(cached(GetParam(), Gender::k_male, render::Faction::k_merc),
                    buildSuitMeshes(GetParam(), styleOf(render::Faction::k_merc)));
}

TEST_P(GenderOverloadMaleTest, MercAtUltraEqualsTheThreeArgumentBuild) {
    render::SuitMeshStyle const style = styleOf(render::Faction::k_merc);
    expectSameParts(
        buildSuitMeshes(GetParam(), Gender::k_male, style, render::MeshQuality::k_ultra),
        buildSuitMeshes(GetParam(), style, render::MeshQuality::k_ultra));
}

TEST_P(GenderOverloadMaleTest, DeepEqualsTheThreeArgumentBuild) {
    expectSameParts(cached(GetParam(), Gender::k_male, render::Faction::k_deep),
                    buildSuitMeshes(GetParam(), styleOf(render::Faction::k_deep)));
}

TEST_P(GenderOverloadMaleTest, CoreEqualsTheThreeArgumentBuild) {
    expectSameParts(cached(GetParam(), Gender::k_male, render::Faction::k_core),
                    buildSuitMeshes(GetParam(), styleOf(render::Faction::k_core)));
}

// --- female, non-faceted ---

class FemaleNonFacetedTest
    : public ::testing::TestWithParam<std::tuple<suit::SuitType, render::Faction>> {};

INSTANTIATE_TEST_SUITE_P(DeepAndCore, FemaleNonFacetedTest,
                         ::testing::Combine(::testing::ValuesIn(k_suits),
                                            ::testing::Values(render::Faction::k_deep,
                                                              render::Faction::k_core)));

TEST_P(FemaleNonFacetedTest, OnlyTheAnatomyBasesDifferFromTheMaleAndTheyAreTheFemaleAnatomy) {
    auto const [suit, faction] = GetParam();
    Layers const& female = cached(suit, Gender::k_female, faction);
    Layers const& male = cached(suit, Gender::k_male, faction);
    std::array<EntityMeshData, k_body_part_max> const anatomy =
        anatomyBaseMeshes(suit, Gender::k_female, styleOf(faction));
    std::span<BodyPart const> const body = genderCoreBody(suit, Gender::k_female);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        expectSameMesh(female[i].armor, male[i].armor);
        expectSameMesh(female[i].shell, male[i].shell);
        expectSameMesh(female[i].base, hasAnatomy(body[i].kind) ? anatomy[i] : male[i].base);
    }
}

// --- pack switch ---

class PackBuildTest : public ::testing::TestWithParam<std::tuple<suit::SuitType, Gender>> {};

INSTANTIATE_TEST_SUITE_P(EverySuitBothGenders, PackBuildTest,
                         ::testing::Combine(::testing::ValuesIn(k_suits),
                                            ::testing::Values(Gender::k_male, Gender::k_female)));

TEST_P(PackBuildTest, SkippingEmptiesEveryBackpackAndLeavesEveryOtherPartEqual) {
    auto const [suit, gender] = GetParam();
    Layers const& built = cached(suit, gender, render::Faction::k_merc);
    Layers const& skipped = cached(suit, gender, render::Faction::k_merc, SuitPackBuild::k_skipped);
    std::span<BodyPart const> const body = genderCoreBody(suit, gender);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        if (body[i].kind == BodyPartKind::k_backpack) {
            EXPECT_TRUE(empty(skipped[i].base));
            EXPECT_TRUE(empty(skipped[i].armor));
            EXPECT_TRUE(empty(skipped[i].shell));
            EXPECT_FALSE(built[i].base.vertices.empty());
        } else {
            expectSameMesh(skipped[i].base, built[i].base);
            expectSameMesh(skipped[i].armor, built[i].armor);
            expectSameMesh(skipped[i].shell, built[i].shell);
        }
    }
}

// --- female, faceted ---

class FemaleMercTest : public ::testing::TestWithParam<suit::SuitType> {
   protected:
    suit::SuitType suit() const { return GetParam(); }
    Layers const& female() const {
        return cached(suit(), Gender::k_female, render::Faction::k_merc);
    }
    Layers const& male() const { return cached(suit(), Gender::k_male, render::Faction::k_merc); }
    std::span<BodyPart const> core() const { return genderCoreBody(suit(), Gender::k_female); }
    std::span<BodyPart const> drawn() const { return genderBody(suit(), Gender::k_female); }
    std::size_t indexOf(BodyPartKind kind) const {
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (core()[i].kind == kind && core()[i].side != BodySide::k_left) return i;
        }
        ADD_FAILURE() << "no such part";
        return 0;
    }

    // The chest frame of the header's chest clause, mesh axes (x, y, z) = (right, up, forward).
    struct ChestFrame {
        V3 c;           // the chest part's `a` minus the joint, mesh axes
        double x_b;     // the breast's centre across, relative to c
        double y_r;     // the breast's centre height, relative to c
        double apex_z;  // the breast's frontmost depth, mesh z
    };
    ChestFrame chestFrame() const {
        BodyPart const& chest = core()[indexOf(BodyPartKind::k_chest)];
        V3 const j = rfu(jointOf(suit(), chest));
        V3 const a = rfu(chest.a);
        EggForm const b = bustForm(suit());
        ChestFrame f{};
        f.c = {a[0] - j[0], a[2] - j[2], a[1] - j[1]};
        f.x_b = b.center[0] - j[0] - f.c[0];
        f.y_r = b.center[2] - j[2] - f.c[1];
        f.apex_z = b.center[1] - j[1] + b.radii[1];
        return f;
    }

    // The frontmost chest armour vertex z within 2 mm of (c.x + x, c.y + y), or nothing.
    std::optional<double> frontmostNear(double x, double y) const {
        ChestFrame const f = chestFrame();
        std::optional<double> best;
        for (EntityVertex const& v : female()[indexOf(BodyPartKind::k_chest)].armor.vertices) {
            if (std::abs(v.position[0] - (f.c[0] + x)) > 2.0) continue;
            if (std::abs(v.position[1] - (f.c[1] + y)) > 2.0) continue;
            if (!best || v.position[2] > *best) best = v.position[2];
        }
        return best;
    }

    // How far `p` (body frame) lies outside the female solid the envelope clause holds `part` to.
    double envelopeOutside(BodyPart const& part, V3 const& p) const {
        double const solid = bodyPartOutsideMm(part, p[0], p[1], p[2]);
        switch (part.kind) {
            case BodyPartKind::k_chest: {
                double const g = eggFormOutsideMm(bustForm(suit()), p[0], p[1], p[2]);
                double const k = bustBlendMm(suit());
                double const h = std::max(k - std::abs(solid - g), 0.0);
                return std::min(solid, g) - (h * h / (4.0 * k));
            }
            case BodyPartKind::k_shoulder_joint: {
                BodyPart ball = part;
                ball.radius =
                    static_cast<int>(std::floor(mmOf(part.radius) * k_joint_draw_share)) * mm;
                double value = bodyPartOutsideMm(ball, p[0], p[1], p[2]);
                for (BodyPart const& other : drawn()) {
                    if (other.kind == BodyPartKind::k_upper_arm && other.side == part.side) {
                        value = std::min(value, bodyPartOutsideMm(other, p[0], p[1], p[2]));
                    }
                }
                return value;
            }
            case BodyPartKind::k_pelvis: {
                double value = std::min(solid, femaleSeatJoinOutsideMm(suit(), p[0], p[1], p[2]));
                double const thigh = mmOf(core()[indexOf(BodyPartKind::k_thigh)].radius);
                for (BodyPart const& other : core()) {
                    if (other.kind == BodyPartKind::k_hip_joint) {
                        BodyPart ball = other;
                        ball.radius =
                            static_cast<int>(std::floor(std::min(mmOf(other.radius), thigh))) * mm;
                        value = std::min(value, bodyPartOutsideMm(ball, p[0], p[1], p[2]));
                    }
                    if (other.kind == BodyPartKind::k_thigh) {
                        value = std::min(value, bodyPartOutsideMm(other, p[0], p[1], p[2]));
                    }
                }
                return value;
            }
            default:
                return solid;
        }
    }
};

INSTANTIATE_TEST_SUITE_P(EverySuit, FemaleMercTest, ::testing::ValuesIn(k_suits), suitName);

TEST_P(FemaleMercTest, ArmourAndShellAreNonEmptyExactlyWhereTheMalesAre) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(female()[i].armor.vertices.empty(), male()[i].armor.vertices.empty());
        EXPECT_EQ(female()[i].shell.vertices.empty(), male()[i].shell.vertices.empty());
    }
}

TEST_P(FemaleMercTest, TheAnatomyBasesAreTheFemaleAnatomy) {
    std::array<EntityMeshData, k_body_part_max> const anatomy =
        anatomyBaseMeshes(suit(), Gender::k_female, styleOf(render::Faction::k_merc));
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (!hasAnatomy(core()[i].kind)) continue;
        SCOPED_TRACE(i);
        expectSameMesh(female()[i].base, anatomy[i]);
    }
}

TEST_P(FemaleMercTest, TheForearmTubeIsTheMaleOne) {
    std::size_t const i = indexOf(BodyPartKind::k_forearm);
    ASSERT_FALSE(female()[i].armor.vertices.empty());
    expectSameMesh(female()[i].armor, male()[i].armor);
}

TEST_P(FemaleMercTest, TheChestArmourIsMirrorSymmetricAcrossTheMidline) {
    ChestFrame const f = chestFrame();
    EntityMeshData const& chest = female()[indexOf(BodyPartKind::k_chest)].armor;
    ASSERT_FALSE(chest.vertices.empty());
    for (std::size_t v = 0; v < chest.vertices.size(); ++v) {
        V3 const p{chest.vertices[v].position[0], chest.vertices[v].position[1],
                   chest.vertices[v].position[2]};
        V3 const mirrored{(2.0 * f.c[0]) - p[0], p[1], p[2]};
        double nearest = std::numeric_limits<double>::infinity();
        for (EntityVertex const& w : chest.vertices) {
            nearest =
                std::min(nearest, dist(mirrored, {w.position[0], w.position[1], w.position[2]}));
        }
        ASSERT_LE(nearest, 0.01) << v;
    }
}

TEST_P(FemaleMercTest, ThePlateStandsASeatGapInFrontOfEachBreastsApex) {
    ChestFrame const f = chestFrame();
    for (double const side : {1.0, -1.0}) {
        SCOPED_TRACE(side);
        std::optional<double> const front = frontmostNear(side * f.x_b, f.y_r);
        ASSERT_TRUE(front.has_value());
        EXPECT_GE(*front, f.apex_z + mmOf(k_plate_seat_gap));
    }
}

TEST_P(FemaleMercTest, ThePlateIsShallowerAtTheMidlineThanOverTheBreasts) {
    ChestFrame const f = chestFrame();
    std::optional<double> const breast = frontmostNear(f.x_b, f.y_r);
    std::optional<double> const valley = frontmostNear(0.0, f.y_r);
    ASSERT_TRUE(breast.has_value());
    ASSERT_TRUE(valley.has_value());
    EXPECT_LE(*valley, *breast - 10.0);
}

// The z of every chest armour triangle whose (x, y) footprint holds (x, y).
std::vector<double> triangleDepthsAt(EntityMeshData const& m, double x, double y) {
    std::vector<double> depths;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        auto const& a = m.vertices[m.indices[t]].position;
        auto const& b = m.vertices[m.indices[t + 1]].position;
        auto const& c = m.vertices[m.indices[t + 2]].position;
        double const det = ((b[0] - a[0]) * (c[1] - a[1])) - ((c[0] - a[0]) * (b[1] - a[1]));
        if (std::abs(det) < 1e-9) continue;
        double const u = (((x - a[0]) * (c[1] - a[1])) - ((c[0] - a[0]) * (y - a[1]))) / det;
        double const w = (((b[0] - a[0]) * (y - a[1])) - ((x - a[0]) * (b[1] - a[1]))) / det;
        if (u < 0.0 || w < 0.0 || u + w > 1.0) continue;
        depths.push_back(a[2] + (u * (b[2] - a[2])) + (w * (c[2] - a[2])));
    }
    return depths;
}

TEST_P(FemaleMercTest, NoFrontUndersuitVertexOfTheChestStandsProudOfThePlate) {
    ChestFrame const f = chestFrame();
    std::size_t const i = indexOf(BodyPartKind::k_chest);
    EntityMeshData const& armour = female()[i].armor;
    std::size_t front = 0;
    for (EntityVertex const& v : female()[i].base.vertices) {
        if (v.position[2] <= f.c[2]) continue;
        ++front;
        std::vector<double> const depths = triangleDepthsAt(armour, v.position[0], v.position[1]);
        bool const behind =
            std::ranges::any_of(depths, [&](double z) { return z < v.position[2]; });
        bool const ahead = std::ranges::any_of(depths, [&](double z) { return z > v.position[2]; });
        if (behind)
            ASSERT_TRUE(ahead) << v.position[0] << " " << v.position[1] << " " << v.position[2];
    }
    EXPECT_GT(front, 0u);
}

TEST_P(FemaleMercTest, EveryArmourVertexLiesWithinTheReachOfItsFemaleSolid) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = core()[i];
        BodyPartKind const kind = part.kind;
        // Head: no envelope; foot: its own clause; forearm and shin: measured, not promised.
        if (kind == BodyPartKind::k_head || kind == BodyPartKind::k_foot ||
            kind == BodyPartKind::k_forearm || kind == BodyPartKind::k_shin) {
            continue;
        }
        SCOPED_TRACE(i);
        FrameOffsetMm const joint = jointOf(suit(), part);
        double reach = mercArmourReachMm(suit(), kind);
        if (kind == BodyPartKind::k_pelvis) reach += 3.0;
        double worst = -std::numeric_limits<double>::infinity();
        for (EntityVertex const& v : female()[i].armor.vertices) {
            worst =
                std::max(worst, envelopeOutside(part, bodyFramePoint(v.position, joint)) - reach);
        }
        if (kind == BodyPartKind::k_pelvis && !female()[i].armor.vertices.empty()) {
            std::printf("[measured] %s female pelvis: %.2f mm past the plain reach\n",
                        std::string(suit::name(suit())).c_str(), worst + 3.0);
        }
        EXPECT_LE(worst, k_suit_mesh_envelope_tolerance_mm);
    }
}

TEST_P(FemaleMercTest, TheFootArmourLiesInsideTheDrawnFemaleFoot) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (core()[i].kind != BodyPartKind::k_foot) continue;
        FrameOffsetMm const joint = jointOf(suit(), core()[i]);
        for (EntityVertex const& v : female()[i].armor.vertices) {
            V3 const p = bodyFramePoint(v.position, joint);
            EXPECT_LE(bodyPartOutsideMm(drawn()[i], p[0], p[1], p[2]),
                      k_suit_mesh_envelope_tolerance_mm);
        }
    }
}

std::vector<ExhaustRay> checkedRays(suit::SuitType suit, std::span<ExhaustRay const> rays,
                                    BodyPartKind kind) {
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    std::vector<ExhaustRay> checked;
    for (ExhaustRay const& ray : rays) {
        if (isThrusterObstacle(kind, pods[ray.pod].role, ray.direction)) checked.push_back(ray);
    }
    return checked;
}

// The male clearance clause on the female armour's surfaces: columns for the torso, thighs, shins
// and feet; stows for the torso, thighs and arms; orbs for all of them.
TEST_P(FemaleMercTest, TheArmourKeepsTheMaleClearancesAtRest) {
    std::vector<ExhaustRay> const rays = suitExhaustRays(suit());
    std::vector<ArmLayoutStow> const stows = armLayoutStows(suit());
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit());
    double const stow_gap = mmOf(k_stow_gap - 1 * mm);
    constexpr double k_tol = 1e-3;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPartKind const kind = core()[i].kind;
        bool const torso = kind == BodyPartKind::k_chest || kind == BodyPartKind::k_abdomen ||
                           kind == BodyPartKind::k_pelvis || kind == BodyPartKind::k_thigh;
        bool const arm = kind == BodyPartKind::k_shoulder_joint ||
                         kind == BodyPartKind::k_upper_arm || kind == BodyPartKind::k_forearm;
        bool const leg = kind == BodyPartKind::k_shin || kind == BodyPartKind::k_foot;
        if (!torso && !arm && !leg) continue;
        SCOPED_TRACE(i);
        FrameOffsetMm const joint = jointOf(suit(), core()[i]);
        EntityMeshData const& armour = female()[i].armor;
        std::vector<ExhaustRay> const checked = checkedRays(suit(), rays, kind);
        for (std::size_t t = 0; t + 2 < armour.indices.size(); t += 3) {
            V3 const a = bodyFramePoint(armour.vertices[armour.indices[t]].position, joint);
            V3 const b = bodyFramePoint(armour.vertices[armour.indices[t + 1]].position, joint);
            V3 const c = bodyFramePoint(armour.vertices[armour.indices[t + 2]].position, joint);
            for (int u = 0; u <= 4; ++u) {
                for (int w = 0; u + w <= 4; ++w) {
                    double const s_b = u / 4.0;
                    double const s_c = w / 4.0;
                    double const s_a = 1.0 - s_b - s_c;
                    V3 const p{(s_a * a[0]) + (s_b * b[0]) + (s_c * c[0]),
                               (s_a * a[1]) + (s_b * b[1]) + (s_c * c[1]),
                               (s_a * a[2]) + (s_b * b[2]) + (s_c * c[2])};
                    Vec3<double> const q{p[0], p[1], p[2]};
                    if (torso || leg) ASSERT_LE(exhaustCarveMm(checked, q), 0.0);
                    if (torso || arm) {
                        for (ArmLayoutStow const& s : stows) {
                            for (std::size_t k = 0; k < s.solid_count; ++k) {
                                ASSERT_GE(weaponBoxOutsideMm(s.solids[k], q), stow_gap - k_tol);
                            }
                        }
                    }
                    for (ThrusterGeometry const& pod : pods) {
                        ASSERT_GE(dist(p, rfu(pod.center)),
                                  mmOf(pod.radius) + k_pack_orb_gap_mm - k_tol);
                    }
                }
            }
        }
    }
}

TEST_P(FemaleMercTest, TheBuiltBackpackIsTheMales) {
    std::size_t packs = 0;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (core()[i].kind != BodyPartKind::k_backpack) continue;
        SCOPED_TRACE(i);
        ++packs;
        expectSameMesh(female()[i].base, male()[i].base);
        expectSameMesh(female()[i].armor, male()[i].armor);
        expectSameMesh(female()[i].shell, male()[i].shell);
    }
    EXPECT_GT(packs, 0u);
}

TEST_P(FemaleMercTest, TwoCallsGiveEqualResults) {
    expectSameParts(buildSuitMeshes(suit(), Gender::k_female, styleOf(render::Faction::k_merc)),
                    female());
}

}  // namespace
}  // namespace unbound::render3d
