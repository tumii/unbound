/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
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
#include "src/unbound/render/core_muscle.hpp"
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
// one, the female grown (CORE) result is the female skin with the heavy's two breast domes, the
// female faceted (MERC)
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

// --- female, grown ---

class FemaleGrownTest
    : public ::testing::TestWithParam<std::tuple<suit::SuitType, render::Faction>> {};

INSTANTIATE_TEST_SUITE_P(Core, FemaleGrownTest,
                         ::testing::Combine(::testing::ValuesIn(k_suits),
                                            ::testing::Values(render::Faction::k_core)));

TEST_P(FemaleGrownTest, TheAnatomyBasesAreTheFemaleSkinWithNoArmourAndShellsWhereTheMaleHasThem) {
    auto const [suit, faction] = GetParam();
    Layers const& female = cached(suit, Gender::k_female, faction);
    Layers const& male = cached(suit, Gender::k_male, faction);
    std::array<EntityMeshData, k_body_part_max> const anatomy =
        anatomyBaseMeshes(suit, Gender::k_female, styleOf(faction));
    std::span<BodyPart const> const body = genderCoreBody(suit, Gender::k_female);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        EXPECT_TRUE(empty(female[i].armor));
        EXPECT_EQ(empty(female[i].shell), empty(male[i].shell));
        if (hasAnatomy(body[i].kind)) expectSameMesh(female[i].base, anatomy[i]);
    }
}

std::size_t chestOf(suit::SuitType suit) {
    std::span<BodyPart const> const body = genderCoreBody(suit, Gender::k_female);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body[i].kind == BodyPartKind::k_chest) return i;
    }
    ADD_FAILURE() << "no chest";
    return 0;
}

EntityMeshData const& coreShell(suit::SuitType suit, Gender gender) {
    return cached(suit, gender, render::Faction::k_core)[chestOf(suit)].shell;
}

TEST(FemaleGrownHeavyChestTest, TheShellIsTwiceTheMalesChestDome) {
    EntityMeshData const& male = coreShell(suit::SuitType::k_heavy, Gender::k_male);
    ASSERT_FALSE(male.vertices.empty());
    EXPECT_EQ(coreShell(suit::SuitType::k_heavy, Gender::k_female).vertices.size(),
              2 * male.vertices.size());
}

TEST(FemaleGrownHeavyChestTest, TheSecondDomeMirrorsTheFirstVertexByVertex) {
    EntityMeshData const& shell = coreShell(suit::SuitType::k_heavy, Gender::k_female);
    ASSERT_EQ(shell.vertices.size() % 2, 0U);
    std::size_t const n = shell.vertices.size() / 2;
    for (std::size_t v = 0; v < n; ++v) {
        EntityVertex const& r = shell.vertices[v];
        EntityVertex const& l = shell.vertices[n + v];
        ASSERT_EQ(l.position[0], -r.position[0]) << v;
        ASSERT_EQ(l.position[1], r.position[1]) << v;
        ASSERT_EQ(l.position[2], r.position[2]) << v;
        ASSERT_EQ(l.normal[0], -r.normal[0]) << v;
        ASSERT_EQ(l.tone, r.tone) << v;
    }
}

// Each triangle lies wholly in one dome: the two domes are apart.
TEST(FemaleGrownHeavyChestTest, NoTriangleJoinsTheTwoDomes) {
    EntityMeshData const& shell = coreShell(suit::SuitType::k_heavy, Gender::k_female);
    std::size_t const n = shell.vertices.size() / 2;
    for (std::size_t t = 0; t + 2 < shell.indices.size(); t += 3) {
        bool const right = shell.indices[t] < n;
        ASSERT_EQ(shell.indices[t + 1] < n, right) << t;
        ASSERT_EQ(shell.indices[t + 2] < n, right) << t;
    }
}

TEST(FemaleGrownHeavyChestTest, EveryRightDomeVertexLiesRightOfTheMidline) {
    EntityMeshData const& shell = coreShell(suit::SuitType::k_heavy, Gender::k_female);
    std::size_t const n = shell.vertices.size() / 2;
    ASSERT_GT(n, 0U);
    for (std::size_t v = 0; v < n; ++v) ASSERT_GT(shell.vertices[v].position[0], 0.0F) << v;
}

TEST(FemaleGrownHeavyChestTest, TheForwardRayFromEachBreastsApexCrossesTheShell) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    EntityMeshData const& shell = coreShell(suit, Gender::k_female);
    V3 const joint = rfu(jointOf(suit, genderCoreBody(suit, Gender::k_female)[chestOf(suit)]));
    EggForm const b = bustForm(suit);
    for (double const sign : {1.0, -1.0}) {
        SCOPED_TRACE(sign);
        // Bone frame (x, y, z) = (right, up, forward) less the joint.
        double const ax = (sign * b.center[0]) - joint[0];
        double const ay = b.center[2] - joint[2];
        double const az = b.center[1] + b.radii[1] - joint[1];
        bool crossed = false;
        for (std::size_t t = 0; t + 2 < shell.indices.size() && !crossed; t += 3) {
            std::array<V3, 3> p{};
            for (std::size_t k = 0; k < 3; ++k) {
                auto const& q = shell.vertices[shell.indices[t + k]].position;
                p[k] = {q[0], q[1], q[2]};
            }
            double const d = ((p[1][1] - p[2][1]) * (p[0][0] - p[2][0])) +
                             ((p[2][0] - p[1][0]) * (p[0][1] - p[2][1]));
            if (d == 0.0) continue;
            double const l0 =
                (((p[1][1] - p[2][1]) * (ax - p[2][0])) + ((p[2][0] - p[1][0]) * (ay - p[2][1]))) /
                d;
            double const l1 =
                (((p[2][1] - p[0][1]) * (ax - p[2][0])) + ((p[0][0] - p[2][0]) * (ay - p[2][1]))) /
                d;
            double const l2 = 1.0 - l0 - l1;
            if (l0 < 0.0 || l1 < 0.0 || l2 < 0.0) continue;
            crossed = (l0 * p[0][2]) + (l1 * p[1][2]) + (l2 * p[2][2]) >= az;
        }
        EXPECT_TRUE(crossed);
    }
}

TEST(FemaleGrownBudgetTest, TheBasesKeepTheFemaleSkinsTriangleBudget) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        Layers const& layers = cached(suit, Gender::k_female, render::Faction::k_core);
        std::span<BodyPart const> const body = genderCoreBody(suit, Gender::k_female);
        std::size_t triangles = 0;
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (hasAnatomy(body[i].kind)) triangles += layers[i].base.indices.size() / 3;
        }
        EXPECT_LE(triangles, k_female_core_skin_suit_triangle_max);
    }
}

// --- pack switch ---

class PackBuildTest : public ::testing::TestWithParam<std::tuple<suit::SuitType, Gender>> {};

INSTANTIATE_TEST_SUITE_P(EverySuitBothGenders, PackBuildTest,
                         ::testing::Combine(::testing::ValuesIn(k_suits),
                                            ::testing::Values(Gender::k_male, Gender::k_female)));

void expectPackSkipped(suit::SuitType suit, Gender gender, render::Faction faction) {
    Layers const& built = cached(suit, gender, faction);
    Layers const& skipped = cached(suit, gender, faction, SuitPackBuild::k_skipped);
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

TEST_P(PackBuildTest, SkippingEmptiesEveryBackpackAndLeavesEveryOtherPartEqual) {
    auto const [suit, gender] = GetParam();
    expectPackSkipped(suit, gender, render::Faction::k_merc);
}

TEST_P(PackBuildTest, WithTheGrownStyleSkippingEmptiesEveryBackpackAndLeavesEveryOtherPartEqual) {
    auto const [suit, gender] = GetParam();
    expectPackSkipped(suit, gender, render::Faction::k_core);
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
        // The chest part's `a` minus the joint, mesh axes.
        V3 c;
        // The breast's centre across, relative to c.
        double x_b;
        // The breast's centre height, relative to c.
        double y_r;
        // The breast's frontmost depth, mesh z.
        double apex_z;
        // The breast's semi-axes across, forward, up and down.
        double rx, ry, ru, rd;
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
        f.rx = b.radii[0];
        f.ry = b.radii[1];
        f.ru = b.radii[2];
        f.rd = b.radius_down;
        return f;
    }

    EntityMeshData const& chestArmour() const {
        return female()[indexOf(BodyPartKind::k_chest)].armor;
    }

    // The gem's vertices: the first `k_merc_female_chest_plate_vertices` of the chest armour.
    std::span<EntityVertex const> plate() const {
        EntityMeshData const& m = chestArmour();
        return std::span<EntityVertex const>(m.vertices)
            .first(std::min(m.vertices.size(), k_merc_female_chest_plate_vertices));
    }

    // The shell's vertices: the chest armour after the gem (only the heavy has any).
    std::span<EntityVertex const> shell() const {
        EntityMeshData const& m = chestArmour();
        return std::span<EntityVertex const>(m.vertices)
            .subspan(std::min(m.vertices.size(), k_merc_female_chest_plate_vertices));
    }

    double t() const { return mmOf(armorLayout(suit()).plate_thickness); }

    // The frontmost gem vertex z within 2 mm of (c.x + x, c.y + y), or nothing.
    std::optional<double> frontmostNear(double x, double y) const {
        ChestFrame const f = chestFrame();
        std::optional<double> best;
        for (EntityVertex const& v : plate()) {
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

V3 sub(V3 const& a, V3 const& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
double dot(V3 const& a, V3 const& b) { return (a[0] * b[0]) + (a[1] * b[1]) + (a[2] * b[2]); }

// The distance from `p` to the closed triangle (a, b, c) (Ericson's closest-point regions).
double pointTriangleDistance(V3 const& p, V3 const& a, V3 const& b, V3 const& c) {
    V3 const ab = sub(b, a);
    V3 const ac = sub(c, a);
    V3 const ap = sub(p, a);
    double const d1 = dot(ab, ap);
    double const d2 = dot(ac, ap);
    if (d1 <= 0.0 && d2 <= 0.0) return dist(p, a);
    V3 const bp = sub(p, b);
    double const d3 = dot(ab, bp);
    double const d4 = dot(ac, bp);
    if (d3 >= 0.0 && d4 <= d3) return dist(p, b);
    auto const at = [&](double v, double w) {
        return V3{a[0] + (v * ab[0]) + (w * ac[0]), a[1] + (v * ab[1]) + (w * ac[1]),
                  a[2] + (v * ab[2]) + (w * ac[2])};
    };
    double const vc = (d1 * d4) - (d3 * d2);
    if (vc <= 0.0 && d1 >= 0.0 && d3 <= 0.0) return dist(p, at(d1 / (d1 - d3), 0.0));
    V3 const cp = sub(p, c);
    double const d5 = dot(ab, cp);
    double const d6 = dot(ac, cp);
    if (d6 >= 0.0 && d5 <= d6) return dist(p, c);
    double const vb = (d5 * d2) - (d1 * d6);
    if (vb <= 0.0 && d2 >= 0.0 && d6 <= 0.0) return dist(p, at(0.0, d2 / (d2 - d6)));
    double const va = (d3 * d6) - (d5 * d4);
    if (va <= 0.0 && (d4 - d3) >= 0.0 && (d5 - d6) >= 0.0) {
        double const w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        return dist(p, at(1.0 - w, w));
    }
    double const denom = 1.0 / (va + vb + vc);
    return dist(p, at(vb * denom, vc * denom));
}

// Every point of the surface made of `m`'s triangles whose indices all lie in [begin, end),
// and every corner of which lies in front of `front_of` (z), sampled at barycentric steps of 1/4,
// mirrored across x = mid, lies on that surface (0.01 mm).
void expectSurfaceMirrored(EntityMeshData const& m, std::size_t begin, std::size_t end, double mid,
                           double front_of = -std::numeric_limits<double>::infinity()) {
    std::vector<std::array<V3, 3>> tris;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        std::array<V3, 3> tri{};
        bool inside = true;
        for (std::size_t k = 0; k < 3; ++k) {
            std::uint32_t const i = m.indices[t + k];
            inside = inside && i >= begin && i < end && i < m.vertices.size() &&
                     m.vertices[i].position[2] > front_of;
            if (inside) {
                auto const& p = m.vertices[i].position;
                tri[k] = {p[0], p[1], p[2]};
            }
        }
        if (inside) tris.push_back(tri);
    }
    ASSERT_FALSE(tris.empty());
    for (std::size_t t = 0; t < tris.size(); ++t) {
        auto const& [a, b, c] = tris[t];
        for (int u = 0; u <= 4; ++u) {
            for (int w = 0; u + w <= 4; ++w) {
                double const s_b = u / 4.0;
                double const s_c = w / 4.0;
                double const s_a = 1.0 - s_b - s_c;
                V3 const p{(2.0 * mid) - ((s_a * a[0]) + (s_b * b[0]) + (s_c * c[0])),
                           (s_a * a[1]) + (s_b * b[1]) + (s_c * c[1]),
                           (s_a * a[2]) + (s_b * b[2]) + (s_c * c[2])};
                double nearest = std::numeric_limits<double>::infinity();
                for (auto const& o : tris) {
                    nearest = std::min(nearest, pointTriangleDistance(p, o[0], o[1], o[2]));
                }
                ASSERT_LE(nearest, 0.01)
                    << "triangle " << t << " sample " << u << " " << w << " corners (" << a[0]
                    << ", " << a[1] << ", " << a[2] << ") (" << b[0] << ", " << b[1] << ", " << b[2]
                    << ") (" << c[0] << ", " << c[1] << ", " << c[2] << ")";
            }
        }
    }
}

TEST_P(FemaleMercTest, EveryGemVertexHasItsMirrorImage) {
    double const mid = chestFrame().c[0];
    std::span<EntityVertex const> const gem = plate();
    ASSERT_EQ(gem.size(), k_merc_female_chest_plate_vertices);
    if (suit() == suit::SuitType::k_heavy) {
        EXPECT_GT(chestArmour().vertices.size(), k_merc_female_chest_plate_vertices);
    } else {
        EXPECT_EQ(chestArmour().vertices.size(), k_merc_female_chest_plate_vertices);
    }
    for (std::size_t v = 0; v < gem.size(); ++v) {
        V3 const mirrored{(2.0 * mid) - gem[v].position[0], gem[v].position[1], gem[v].position[2]};
        double nearest = std::numeric_limits<double>::infinity();
        for (EntityVertex const& w : gem) {
            nearest =
                std::min(nearest, dist(mirrored, {w.position[0], w.position[1], w.position[2]}));
        }
        ASSERT_LE(nearest, 0.01) << v;
    }
}

// Facets, walls and back face: the left half the right one mirrored, triangle by triangle.
TEST_P(FemaleMercTest, TheWholeGemIsMirrorSymmetricAcrossTheMidline) {
    expectSurfaceMirrored(chestArmour(), 0, k_merc_female_chest_plate_vertices, chestFrame().c[0]);
}

// The gem's triangles: those whose indices all lie below `k_merc_female_chest_plate_vertices`.
std::vector<std::array<V3, 3>> gemTriangles(EntityMeshData const& m) {
    std::vector<std::array<V3, 3>> tris;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        if (std::max({m.indices[t], m.indices[t + 1], m.indices[t + 2]}) >=
            k_merc_female_chest_plate_vertices) {
            continue;
        }
        std::array<V3, 3> tri{};
        for (std::size_t k = 0; k < 3; ++k) {
            auto const& p = m.vertices[m.indices[t + k]].position;
            tri[k] = {p[0], p[1], p[2]};
        }
        tris.push_back(tri);
    }
    return tris;
}

TEST_P(FemaleMercTest, TheGemIsAClosedSolidOfPositiveVolume) {
    std::vector<std::array<V3, 3>> const tris = gemTriangles(chestArmour());
    ASSERT_FALSE(tris.empty());
    using Key = std::tuple<long long, long long, long long>;
    auto const key = [](V3 const& p) {
        return Key{std::llround(p[0] * 1000.0), std::llround(p[1] * 1000.0),
                   std::llround(p[2] * 1000.0)};
    };
    std::map<std::pair<Key, Key>, int> edges;
    double volume6 = 0.0;
    for (auto const& [a, b, c] : tris) {
        ++edges[{key(a), key(b)}];
        ++edges[{key(b), key(c)}];
        ++edges[{key(c), key(a)}];
        volume6 += (a[0] * ((b[1] * c[2]) - (b[2] * c[1]))) +
                   (a[1] * ((b[2] * c[0]) - (b[0] * c[2]))) +
                   (a[2] * ((b[0] * c[1]) - (b[1] * c[0])));
    }
    for (auto const& [edge, count] : edges) {
        EXPECT_EQ(count, 1) << "a directed edge used twice";
        auto const reverse = edges.find({edge.second, edge.first});
        ASSERT_TRUE(reverse != edges.end()) << "an open edge";
        EXPECT_EQ(reverse->second, 1);
    }
    EXPECT_GT(volume6, 0.0);
}

TEST_P(FemaleMercTest, EightFacetsMeetAtEachApex) {
    ChestFrame const f = chestFrame();
    std::vector<std::array<V3, 3>> const tris = gemTriangles(chestArmour());
    for (double const side : {1.0, -1.0}) {
        std::optional<double> const z = frontmostNear(side * f.x_b, f.y_r);
        ASSERT_TRUE(z.has_value());
        V3 const apex{f.c[0] + (side * f.x_b), f.c[1] + f.y_r, *z};
        std::size_t meeting = 0;
        for (auto const& tri : tris) {
            if (std::ranges::any_of(tri, [&](V3 const& p) { return dist(p, apex) <= 0.01; })) {
                ++meeting;
            }
        }
        EXPECT_EQ(meeting, 8u) << side;
    }
}

TEST_P(FemaleMercTest, TheWallsEndWithinNineTenthsOfTheChestsHalfWidth) {
    ChestFrame const f = chestFrame();
    BodyPart const& chest = core()[indexOf(BodyPartKind::k_chest)];
    double const hy = static_cast<double>(chest.half_extents.up.numerical_value_in(mm));
    double const hx = static_cast<double>(chest.half_extents.right.numerical_value_in(mm));
    double const hx_b =
        chest.taper_bottom_half_right == 0 * mm ? hx : mmOf(chest.taper_bottom_half_right);
    std::size_t back = 0;
    for (EntityVertex const& v : plate()) {
        if (std::abs(v.position[2] - f.c[2]) > 0.01) continue;
        ++back;
        double const y = v.position[1] - f.c[1];
        double const half = hx_b + ((hx - hx_b) * (y + hy) / (2.0 * hy));
        EXPECT_LE(std::abs(v.position[0] - f.c[0]), (0.9 * half) + 0.01) << y;
    }
    EXPECT_GT(back, 0u);
}

TEST_P(FemaleMercTest, OnlyTheHeavyCarriesAChestShellAfterTheGem) {
    EXPECT_EQ(chestArmour().vertices.size() > k_merc_female_chest_plate_vertices,
              suit() == suit::SuitType::k_heavy);
}

TEST_P(FemaleMercTest, TheShellsSurfaceIsMirrorSymmetricAcrossTheMidline) {
    if (shell().empty()) GTEST_SKIP() << "no chest shell on this suit";
    expectSurfaceMirrored(chestArmour(), k_merc_female_chest_plate_vertices,
                          chestArmour().vertices.size(), chestFrame().c[0]);
}

TEST_P(FemaleMercTest, TheGemsLowestRowReachesBelowTheBust) {
    ChestFrame const f = chestFrame();
    double lowest = std::numeric_limits<double>::infinity();
    for (EntityVertex const& v : plate()) lowest = std::min<double>(lowest, v.position[1]);
    EXPECT_LE(lowest, f.c[1] + f.y_r - f.rd + 0.01);
}

TEST_P(FemaleMercTest, EachApexStandsASeatGapAndAPlateInFrontOfItsBreast) {
    ChestFrame const f = chestFrame();
    for (double const side : {1.0, -1.0}) {
        SCOPED_TRACE(side);
        std::optional<double> const front = frontmostNear(side * f.x_b, f.y_r);
        ASSERT_TRUE(front.has_value());
        EXPECT_GE(*front, f.apex_z + mmOf(k_plate_seat_gap) + t());
    }
}

TEST_P(FemaleMercTest, TheGemIsAtLeastTenMillimetresShallowerAtTheMidlineThanAtEachApex) {
    ChestFrame const f = chestFrame();
    std::optional<double> const valley = frontmostNear(0.0, f.y_r);
    ASSERT_TRUE(valley.has_value());
    for (double const side : {1.0, -1.0}) {
        std::optional<double> const apex = frontmostNear(side * f.x_b, f.y_r);
        ASSERT_TRUE(apex.has_value());
        EXPECT_LE(*valley, *apex - 10.0) << side;
    }
}

// The shell's depth rule without `Z`: `0.25 |dy| + 0.3 max(|dx| - x_b, 0)`.
double shellFall(double dx, double dy, double x_b) {
    return (0.25 * std::abs(dy)) + (0.3 * std::max(std::abs(dx) - x_b, 0.0));
}

TEST_P(FemaleMercTest, TheShellsOuterFaceIsInsetByItsThicknessInsideItsBase) {
    if (shell().empty()) GTEST_SKIP() << "no chest shell on this suit";
    ChestFrame const f = chestFrame();
    double const thick = 2.0 * mmOf(k_chest_shell_layer);
    double const x_s = f.x_b + (0.6 * f.rx);
    double const a = 0.5 * f.ru;
    // Z: the outer face's depth where the fall is 0, the most any shell vertex reaches.
    double z_top = -std::numeric_limits<double>::infinity();
    double max_dx = 0.0;
    for (EntityVertex const& v : shell()) {
        double const dx = v.position[0] - f.c[0];
        double const dy = v.position[1] - f.c[1] - f.y_r;
        EXPECT_LE(std::abs(dx), x_s + 0.01);
        EXPECT_LE(std::abs(dy), a + 0.01);
        max_dx = std::max(max_dx, std::abs(dx));
        z_top = std::max(z_top, v.position[2] + shellFall(dx, dy, f.x_b));
    }
    EXPECT_NEAR(max_dx, x_s, 0.01);
    std::size_t outer = 0;
    for (EntityVertex const& v : shell()) {
        double const dx = v.position[0] - f.c[0];
        double const dy = v.position[1] - f.c[1] - f.y_r;
        if (v.position[2] + shellFall(dx, dy, f.x_b) < z_top - 0.01) continue;
        ++outer;
        EXPECT_LE(std::abs(dx), x_s - thick + 0.01);
        EXPECT_LE(std::abs(dy), a - thick + 0.01);
    }
    EXPECT_GT(outer, 0u);
}

TEST_P(FemaleMercTest, TheShellsBaseClearsTheGemsApexesByAPlateAndTheShellGap) {
    if (shell().empty()) GTEST_SKIP() << "no chest shell on this suit";
    ChestFrame const f = chestFrame();
    double z_top = -std::numeric_limits<double>::infinity();
    for (EntityVertex const& v : shell()) {
        double const dx = v.position[0] - f.c[0];
        double const dy = v.position[1] - f.c[1] - f.y_r;
        z_top = std::max(z_top, v.position[2] + shellFall(dx, dy, f.x_b));
    }
    double const base_at_apex = z_top - (2.0 * mmOf(k_chest_shell_layer));
    for (double const side : {1.0, -1.0}) {
        std::optional<double> const apex = frontmostNear(side * f.x_b, f.y_r);
        ASSERT_TRUE(apex.has_value());
        EXPECT_GE(base_at_apex, *apex + t() + mmOf(k_shell_gap) - 0.01) << side;
    }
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

// Head: no envelope; foot: its own clause; forearm and shin: measured, not promised.
TEST_P(FemaleMercTest, EveryArmourVertexLiesWithinTheReachOfItsFemaleSolid) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPart const& part = core()[i];
        BodyPartKind const kind = part.kind;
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

}  // namespace
}  // namespace unbound::render3d
