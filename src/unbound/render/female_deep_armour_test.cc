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
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/female_form.hpp"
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

// buildSuitMeshes' gender overload against suit_mesh.hpp, female with `k_scale_plates` (DEEP): the
// breastplate's count, mirror symmetry and closure, its cover of the bust, the envelope on the
// female solids, the seat, the clearances and the pack switch.
namespace unbound::render3d {
namespace {

using V3 = std::array<double, 3>;
using Layers = std::array<SuitPartMeshes, k_body_part_max>;

constexpr std::array<suit::SuitType, 3> k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                                                suit::SuitType::k_heavy};

render::SuitMeshStyle deepStyle() { return render::factionStyle(render::Faction::k_deep).mesh; }

double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

V3 rfu(FrameOffsetMm const& o) {
    return {static_cast<double>(o.right.numerical_value_in(mm)),
            static_cast<double>(o.forward.numerical_value_in(mm)),
            static_cast<double>(o.up.numerical_value_in(mm))};
}

V3 sub(V3 const& a, V3 const& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
double dot(V3 const& a, V3 const& b) { return (a[0] * b[0]) + (a[1] * b[1]) + (a[2] * b[2]); }
double dist(V3 const& a, V3 const& b) { return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]); }
V3 v3(std::array<float, 3> const& p) { return {p[0], p[1], p[2]}; }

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

bool empty(EntityMeshData const& m) { return m.vertices.empty() && m.indices.empty(); }

// One DEEP build per (suit, gender, pack) at k_high, kept for the whole run.
Layers const& cached(suit::SuitType suit, Gender gender,
                     SuitPackBuild pack = SuitPackBuild::k_built) {
    static std::map<std::tuple<int, int, int>, Layers> cache;
    auto const key =
        std::tuple{static_cast<int>(suit), static_cast<int>(gender), static_cast<int>(pack)};
    auto it = cache.find(key);
    if (it == cache.end()) {
        it = cache
                 .emplace(key, buildSuitMeshes(suit, gender, deepStyle(),
                                               render::MeshQuality::k_high, pack))
                 .first;
    }
    return it->second;
}

std::string suitName(::testing::TestParamInfo<suit::SuitType> const& info) {
    return std::string(suit::name(info.param));
}

// A seated torso chevron's vertices (suit_mesh.hpp: 3 rows x 2K + 1 columns, 36 per cell pair):
// the pelvis cascade's chevrons come first in the pelvis armour, the hip tassets after them.
// mm: a cast stops within 0.01 mm of its level (suit_mesh.hpp).
constexpr double k_level_tol = 0.01;

constexpr std::size_t k_torso_chevron_vertices =
    36 * 2 * 2 * static_cast<std::size_t>(k_chevron_facets);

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

// The triangles of `m` whose indices all lie in [begin, end).
std::vector<std::array<V3, 3>> trianglesIn(EntityMeshData const& m, std::size_t begin,
                                           std::size_t end) {
    std::vector<std::array<V3, 3>> tris;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        std::uint32_t const lo = std::min({m.indices[t], m.indices[t + 1], m.indices[t + 2]});
        std::uint32_t const hi = std::max({m.indices[t], m.indices[t + 1], m.indices[t + 2]});
        if (lo < begin || hi >= end || hi >= m.vertices.size()) continue;
        tris.push_back({v3(m.vertices[m.indices[t]].position),
                        v3(m.vertices[m.indices[t + 1]].position),
                        v3(m.vertices[m.indices[t + 2]].position)});
    }
    return tris;
}

// Every point of the surface made of `m`'s triangles in [begin, end), sampled at barycentric
// steps of 1/4, mirrored across x = mid, lies on that surface (0.01 mm).
void expectSurfaceMirrored(EntityMeshData const& m, std::size_t begin, std::size_t end,
                           double mid) {
    std::vector<std::array<V3, 3>> const tris = trianglesIn(m, begin, end);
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
                ASSERT_LE(nearest, 0.01) << "triangle " << t << " sample " << u << " " << w;
            }
        }
    }
}

// The z of every triangle in `tris` whose (x, y) footprint holds (x, y).
std::vector<double> depthsAt(std::vector<std::array<V3, 3>> const& tris, double x, double y) {
    std::vector<double> depths;
    for (auto const& [a, b, c] : tris) {
        double const det = ((b[0] - a[0]) * (c[1] - a[1])) - ((c[0] - a[0]) * (b[1] - a[1]));
        if (std::abs(det) < 1e-9) continue;
        double const u = (((x - a[0]) * (c[1] - a[1])) - ((c[0] - a[0]) * (y - a[1]))) / det;
        double const w = (((b[0] - a[0]) * (y - a[1])) - ((x - a[0]) * (b[1] - a[1]))) / det;
        if (u < -1e-9 || w < -1e-9 || u + w > 1.0 + 1e-9) continue;
        depths.push_back(a[2] + (u * (b[2] - a[2])) + (w * (c[2] - a[2])));
    }
    return depths;
}

std::vector<ExhaustRay> checkedRays(suit::SuitType suit, std::span<ExhaustRay const> rays,
                                    BodyPartKind kind, bool tasset) {
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    std::vector<ExhaustRay> checked;
    for (ExhaustRay const& ray : rays) {
        ThrusterRole const role = pods[ray.pod].role;
        if (!isThrusterObstacle(kind, role, ray.direction)) continue;
        if (tasset && isMainThruster(role)) continue;
        checked.push_back(ray);
    }
    return checked;
}

// Every directed edge of `tris` is used once and its reverse once (closed, consistently wound),
// and the enclosed volume is positive.
void expectClosed(std::vector<std::array<V3, 3>> const& tris) {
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

// --- the breastplate's vertex count ---

TEST(FemaleDeepBreastplateTest, TheVertexConstantIsTwoHalvesOfTheDocumentedGrid) {
    // Per half: 12 * 10 * 8 face vertices and 6 * (2 * 8 + 10) side vertices.
    EXPECT_EQ(k_deep_female_breastplate_vertices,
              2u * ((12u * 10u * 8u) + (6u * ((2u * 8u) + 10u))));
}

// --- female, scale plates ---

class FemaleDeepTest : public ::testing::TestWithParam<suit::SuitType> {
   protected:
    suit::SuitType suit() const { return GetParam(); }
    Layers const& female() const { return cached(suit(), Gender::k_female); }
    Layers const& male() const { return cached(suit(), Gender::k_male); }
    std::span<BodyPart const> core() const { return genderCoreBody(suit(), Gender::k_female); }
    std::size_t indexOf(BodyPartKind kind) const {
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (core()[i].kind == kind && core()[i].side != BodySide::k_left) return i;
        }
        ADD_FAILURE() << "no such part";
        return 0;
    }
    ArmorLayout layout() const { return armorLayout(suit()); }

    // The chest frame of the header's chest clause, mesh axes (x, y, z) = (right, up, forward).
    struct ChestFrame {
        V3 c;
        double x_b, y_r, apex_z, rx, rd;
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
        f.rd = b.radius_down;
        return f;
    }

    EntityMeshData const& chestArmour() const {
        return female()[indexOf(BodyPartKind::k_chest)].armor;
    }
    std::span<EntityVertex const> plate() const {
        EntityMeshData const& m = chestArmour();
        return std::span<EntityVertex const>(m.vertices)
            .first(std::min(m.vertices.size(), k_deep_female_breastplate_vertices));
    }
    double t() const { return mmOf(layout().plate_thickness); }

    // The first chest shell vertex: the armour's size without a shell.
    std::size_t shellBegin() const {
        std::size_t const n = chestArmour().vertices.size();
        return layout().chest_shell ? n - std::min(n, k_deep_female_chest_shell_vertices) : n;
    }

    // F of the chest clause at a chest-armour vertex (mesh frame of the chest bone).
    double chestLevel(std::array<float, 3> const& position) const {
        BodyPart const& chest = core()[indexOf(BodyPartKind::k_chest)];
        return envelopeOutside(chest, bodyFramePoint(position, jointOf(suit(), chest)));
    }

    // The frontmost breastplate vertex z within 2 mm of (c.x + x, c.y + y), or nothing.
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

    // The first hip tasset vertex of the pelvis armour: after the pelvis cascade.
    std::size_t tassetBegin() const {
        return static_cast<std::size_t>(layout().pelvis_chevrons) * k_torso_chevron_vertices;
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

    // The most any vertex of part i's armour in [begin, end) lies past its envelope solid.
    double worstExcess(std::size_t i, std::size_t begin, std::size_t end) const {
        BodyPart const& part = core()[i];
        FrameOffsetMm const joint = jointOf(suit(), part);
        EntityMeshData const& armour = female()[i].armor;
        double worst = -std::numeric_limits<double>::infinity();
        for (std::size_t v = begin; v < std::min(end, armour.vertices.size()); ++v) {
            worst = std::max(
                worst, envelopeOutside(part, bodyFramePoint(armour.vertices[v].position, joint)));
        }
        return worst;
    }
};

INSTANTIATE_TEST_SUITE_P(EverySuit, FemaleDeepTest, ::testing::ValuesIn(k_suits), suitName);

TEST_P(FemaleDeepTest, ArmourAndShellAreNonEmptyExactlyWhereTheMalesAre) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(female()[i].armor.vertices.empty(), male()[i].armor.vertices.empty());
        EXPECT_EQ(female()[i].shell.vertices.empty(), male()[i].shell.vertices.empty());
    }
}

TEST_P(FemaleDeepTest, TheAnatomyBasesAreTheFemaleAnatomy) {
    std::array<EntityMeshData, k_body_part_max> const anatomy =
        anatomyBaseMeshes(suit(), Gender::k_female, deepStyle());
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (!hasAnatomy(core()[i].kind)) continue;
        SCOPED_TRACE(i);
        expectSameMesh(female()[i].base, anatomy[i]);
    }
}

TEST_P(FemaleDeepTest, TheBuiltBackpackIsTheMales) {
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

TEST_P(FemaleDeepTest, SkippingThePackEmptiesEveryBackpackAndLeavesEveryOtherPartEqual) {
    Layers const& skipped = cached(suit(), Gender::k_female, SuitPackBuild::k_skipped);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        if (core()[i].kind == BodyPartKind::k_backpack) {
            EXPECT_TRUE(empty(skipped[i].base));
            EXPECT_TRUE(empty(skipped[i].armor));
            EXPECT_TRUE(empty(skipped[i].shell));
            EXPECT_FALSE(female()[i].base.vertices.empty());
        } else {
            expectSameMesh(skipped[i].base, female()[i].base);
            expectSameMesh(skipped[i].armor, female()[i].armor);
            expectSameMesh(skipped[i].shell, female()[i].shell);
        }
    }
}

// Breastplate alone without chevrons and shell; something follows it otherwise.
TEST_P(FemaleDeepTest, TheChestArmourIsTheBreastplateAloneExactlyWithoutChevronsOrShell) {
    std::size_t const n = chestArmour().vertices.size();
    if (layout().chest_chevrons == 0 && !layout().chest_shell) {
        EXPECT_EQ(n, k_deep_female_breastplate_vertices);
    } else {
        EXPECT_GT(n, k_deep_female_breastplate_vertices);
    }
}

TEST_P(FemaleDeepTest, EveryBreastplateVertexHasItsMirrorTwinWithTheNormalMirrored) {
    double const mid = chestFrame().c[0];
    std::span<EntityVertex const> const p = plate();
    ASSERT_EQ(p.size(), k_deep_female_breastplate_vertices);
    for (std::size_t v = 0; v < p.size(); ++v) {
        V3 const mirrored{(2.0 * mid) - p[v].position[0], p[v].position[1], p[v].position[2]};
        V3 const normal{-p[v].normal[0], p[v].normal[1], p[v].normal[2]};
        bool found = false;
        for (EntityVertex const& w : p) {
            if (dist(mirrored, v3(w.position)) <= 0.01 && dist(normal, v3(w.normal)) <= 1e-3) {
                found = true;
                break;
            }
        }
        ASSERT_TRUE(found) << v;
    }
}

TEST_P(FemaleDeepTest, TheBreastplateSurfaceIsMirrorSymmetricTriangleByTriangle) {
    expectSurfaceMirrored(chestArmour(), 0, k_deep_female_breastplate_vertices, chestFrame().c[0]);
}

TEST_P(FemaleDeepTest, TheChestChevronsAreMirrorSymmetricTriangleByTriangle) {
    if (layout().chest_chevrons == 0) GTEST_SKIP() << "no chest chevrons on this suit";
    expectSurfaceMirrored(chestArmour(), k_deep_female_breastplate_vertices, shellBegin(),
                          chestFrame().c[0]);
}

TEST_P(FemaleDeepTest, TheChestChevronsTogetherAreClosedSolidsOfPositiveVolume) {
    if (layout().chest_chevrons == 0) GTEST_SKIP() << "no chest chevrons on this suit";
    expectClosed(trianglesIn(chestArmour(), k_deep_female_breastplate_vertices, shellBegin()));
}

TEST_P(FemaleDeepTest, OnlyASuitWithAChestShellCarriesTheShellsVerticesLast) {
    std::size_t const n = chestArmour().vertices.size();
    if (layout().chest_shell) {
        EXPECT_GE(n, k_deep_female_breastplate_vertices + k_deep_female_chest_shell_vertices);
        // Every shell triangle uses shell vertices only.
        EXPECT_FALSE(trianglesIn(chestArmour(), shellBegin(), n).empty());
    } else {
        EXPECT_EQ(shellBegin(), n);
    }
}

TEST_P(FemaleDeepTest, TheShellsVerticesAreMirroredAcrossTheMidline) {
    if (!layout().chest_shell) GTEST_SKIP() << "no chest shell on this suit";
    double const mid = chestFrame().c[0];
    std::span<EntityVertex const> const shell =
        std::span<EntityVertex const>(chestArmour().vertices).subspan(shellBegin());
    for (std::size_t v = 0; v < shell.size(); ++v) {
        V3 const mirrored{(2.0 * mid) - shell[v].position[0], shell[v].position[1],
                          shell[v].position[2]};
        double nearest = std::numeric_limits<double>::infinity();
        for (EntityVertex const& w : shell)
            nearest = std::min(nearest, dist(mirrored, v3(w.position)));
        ASSERT_LE(nearest, 0.01) << v;
    }
}

// The standoffs (the last 144) stand between the plates and the shell's layers: none in front of
// the shell's frontmost layer vertex.
TEST_P(FemaleDeepTest, TheStandoffsAreTheShellsLastVerticesBehindItsLayers) {
    if (!layout().chest_shell) GTEST_SKIP() << "no chest shell on this suit";
    std::vector<EntityVertex> const& m = chestArmour().vertices;
    std::size_t const standoffs = m.size() - 144;
    double layers_front = -std::numeric_limits<double>::infinity();
    for (std::size_t v = shellBegin(); v < standoffs; ++v) {
        layers_front = std::max<double>(layers_front, m[v].position[2]);
    }
    for (std::size_t v = standoffs; v < m.size(); ++v)
        EXPECT_LT(m[v].position[2], layers_front) << v;
    double const mid = chestFrame().c[0];
    for (std::size_t v = standoffs; v < m.size(); ++v) {
        V3 const mirrored{(2.0 * mid) - m[v].position[0], m[v].position[1], m[v].position[2]};
        double nearest = std::numeric_limits<double>::infinity();
        for (std::size_t w = standoffs; w < m.size(); ++w) {
            nearest = std::min(nearest, dist(mirrored, v3(m[w].position)));
        }
        ASSERT_LE(nearest, 0.01) << v;
    }
}

TEST_P(FemaleDeepTest, TheShellReachesBelowTheBustsLowestPoint) {
    if (!layout().chest_shell) GTEST_SKIP() << "no chest shell on this suit";
    ChestFrame const f = chestFrame();
    std::vector<EntityVertex> const& m = chestArmour().vertices;
    double lowest = std::numeric_limits<double>::infinity();
    for (std::size_t v = shellBegin(); v < m.size() - 144; ++v) {
        lowest = std::min<double>(lowest, m[v].position[1]);
    }
    EXPECT_LT(lowest, f.c[1] + f.y_r - f.rd);
}

// Level surfaces: breastplate corners on F = g (inner) and F = g + t (outer); chevron corners from
// F = g + t up to F = g + 4 t.
TEST_P(FemaleDeepTest, EveryBreastplateVertexLiesBetweenItsTwoLevelSurfaces) {
    double const g = mmOf(k_plate_seat_gap);
    for (std::size_t v = 0; v < plate().size(); ++v) {
        double const value = chestLevel(plate()[v].position);
        EXPECT_GE(value, g - k_level_tol) << v;
        EXPECT_LE(value, g + t() + k_level_tol) << v;
    }
}

TEST_P(FemaleDeepTest, EveryChevronVertexLiesBetweenItsLevelSurfaces) {
    if (layout().chest_chevrons == 0) GTEST_SKIP() << "no chest chevrons on this suit";
    double const g = mmOf(k_plate_seat_gap);
    std::vector<EntityVertex> const& m = chestArmour().vertices;
    for (std::size_t v = k_deep_female_breastplate_vertices; v < shellBegin(); ++v) {
        double const value = chestLevel(m[v].position);
        EXPECT_GE(value, g + t() - k_level_tol) << v;
        EXPECT_LE(value, g + (4.0 * t()) + k_level_tol) << v;
    }
}

TEST_P(FemaleDeepTest, EveryShellVertexButTheStandoffsLiesAtOrAboveTheChevronsTopLevel) {
    if (!layout().chest_shell) GTEST_SKIP() << "no chest shell on this suit";
    double const level = mmOf(k_plate_seat_gap) + (4.0 * t());
    std::vector<EntityVertex> const& m = chestArmour().vertices;
    for (std::size_t v = shellBegin(); v < m.size() - 144; ++v) {
        EXPECT_GE(chestLevel(m[v].position), level - k_level_tol) << v;
    }
}

TEST_P(FemaleDeepTest, EveryChestArmourNormalIsUnitLength) {
    for (EntityVertex const& v : chestArmour().vertices) {
        EXPECT_NEAR(std::hypot(v.normal[0], v.normal[1], v.normal[2]), 1.0, 1e-3);
    }
}

// Tones: k_primary everywhere but the lit chevrons' row-0 outer faces, which are k_emissive.
TEST_P(FemaleDeepTest, TheChevronsAreFlatPrimaryButForTheLitLips) {
    if (layout().chest_chevrons == 0) GTEST_SKIP() << "no chest chevrons on this suit";
    std::vector<EntityVertex> const& m = chestArmour().vertices;
    std::size_t emissive = 0;
    for (std::size_t v = k_deep_female_breastplate_vertices; v < shellBegin(); ++v) {
        MeshTone const tone = paletteToneOf(m[v].tone);
        EXPECT_TRUE(tone == MeshTone::k_primary || tone == MeshTone::k_emissive) << v;
        if (tone == MeshTone::k_emissive) ++emissive;
    }
    EXPECT_EQ(emissive > 0, layout().chest_chevrons > 1);
}

TEST_P(FemaleDeepTest, TheBreastplateIsAClosedSolidOfPositiveVolume) {
    expectClosed(trianglesIn(chestArmour(), 0, k_deep_female_breastplate_vertices));
}

TEST_P(FemaleDeepTest, TheBreastplateReachesBelowTheBustsLowestPoint) {
    ChestFrame const f = chestFrame();
    double lowest = std::numeric_limits<double>::infinity();
    for (EntityVertex const& v : plate()) lowest = std::min<double>(lowest, v.position[1]);
    EXPECT_LT(lowest, f.c[1] + f.y_r - f.rd);
}

TEST_P(FemaleDeepTest, TheBreastplateReachesPastEachBreastsFlank) {
    ChestFrame const f = chestFrame();
    double right = -std::numeric_limits<double>::infinity();
    double left = std::numeric_limits<double>::infinity();
    for (EntityVertex const& v : plate()) {
        right = std::max<double>(right, v.position[0] - f.c[0]);
        left = std::min<double>(left, v.position[0] - f.c[0]);
    }
    EXPECT_GE(right, f.x_b + f.rx - 0.01);
    EXPECT_LE(left, -(f.x_b + f.rx) + 0.01);
}

// Seen from the front, every base vertex on a breast lies inside the plate's outline and behind
// its outer face.
TEST_P(FemaleDeepTest, NoBreastVertexOfTheBaseShowsOutsideOrInFrontOfThePlate) {
    std::size_t const i = indexOf(BodyPartKind::k_chest);
    FrameOffsetMm const joint = jointOf(suit(), core()[i]);
    std::vector<std::array<V3, 3>> const tris =
        trianglesIn(chestArmour(), 0, k_deep_female_breastplate_vertices);
    std::size_t on_breast = 0;
    for (EntityVertex const& v : female()[i].base.vertices) {
        V3 const p = bodyFramePoint(v.position, joint);
        if (eggFormOutsideMm(bustForm(suit()), p[0], p[1], p[2]) >= 3.0) continue;
        if (v.normal[2] <= 0.2f) continue;
        ++on_breast;
        std::vector<double> const depths = depthsAt(tris, v.position[0], v.position[1]);
        ASSERT_FALSE(depths.empty())
            << "outside the outline: " << v.position[0] << " " << v.position[1];
        EXPECT_GT(std::ranges::max(depths), v.position[2])
            << v.position[0] << " " << v.position[1] << " " << v.position[2];
    }
    EXPECT_GT(on_breast, 0u);
}

TEST_P(FemaleDeepTest, EachBreastsCentreIsCoveredASeatGapAndAPlateInFront) {
    ChestFrame const f = chestFrame();
    for (double const side : {1.0, -1.0}) {
        SCOPED_TRACE(side);
        std::optional<double> const front = frontmostNear(side * f.x_b, f.y_r);
        ASSERT_TRUE(front.has_value());
        EXPECT_GE(*front, f.apex_z + mmOf(k_plate_seat_gap) + t() - 0.01);
    }
}

TEST_P(FemaleDeepTest, TheBreastplateDipsIntoAValleyBetweenTheBreasts) {
    ChestFrame const f = chestFrame();
    std::optional<double> const valley = frontmostNear(0.0, f.y_r);
    ASSERT_TRUE(valley.has_value());
    for (double const side : {1.0, -1.0}) {
        std::optional<double> const apex = frontmostNear(side * f.x_b, f.y_r);
        ASSERT_TRUE(apex.has_value());
        EXPECT_LT(*valley, *apex) << side;
    }
}

// --- envelope and seat ---

TEST_P(FemaleDeepTest, TheChestArmourShellIncludedLiesWithinTheReachOfTheChestAndBreasts) {
    std::size_t const i = indexOf(BodyPartKind::k_chest);
    EXPECT_LE(
        worstExcess(i, 0, chestArmour().vertices.size()),
        mmOf(armorReach(layout(), BodyPartKind::k_chest)) + k_suit_mesh_envelope_tolerance_mm);
}

TEST_P(FemaleDeepTest, AbdomenUpperArmAndThighArmourLieWithinTheReachOfTheirFemaleCoreParts) {
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPartKind const kind = core()[i].kind;
        if (kind != BodyPartKind::k_abdomen && kind != BodyPartKind::k_upper_arm &&
            kind != BodyPartKind::k_thigh) {
            continue;
        }
        SCOPED_TRACE(i);
        EXPECT_LE(worstExcess(i, 0, female()[i].armor.vertices.size()),
                  mmOf(armorReach(layout(), kind)) + k_suit_mesh_envelope_tolerance_mm);
    }
}

TEST_P(FemaleDeepTest, ThePelvisCascadeLiesWithinTheReachOfTheFemalePelvisSolid) {
    std::size_t const i = indexOf(BodyPartKind::k_pelvis);
    std::size_t const end = std::min(tassetBegin(), female()[i].armor.vertices.size());
    if (end == 0) GTEST_SKIP() << "no pelvis cascade on this suit";
    EXPECT_LE(worstExcess(i, 0, end), mmOf(armorReach(layout(), BodyPartKind::k_pelvis)) +
                                          k_suit_mesh_envelope_tolerance_mm);
}

TEST_P(FemaleDeepTest, TheHipTassetsLieWithinTheirOverhangOfTheFemalePelvisSolid) {
    std::size_t const i = indexOf(BodyPartKind::k_pelvis);
    std::size_t const n = female()[i].armor.vertices.size();
    if (layout().hip_tasset_chevrons == 0) GTEST_SKIP() << "no hip tassets on this suit";
    ASSERT_LT(tassetBegin(), n);
    EXPECT_LE(worstExcess(i, tassetBegin(), n),
              mmOf(armorReach(layout(), BodyPartKind::k_pelvis)) + k_tasset_overhang_mm + 55.0);
}

// The boundary of the tassets' 55 mm: the medium's skirt stands past 54 mm.
TEST(FemaleDeepMediumTest, TheMediumsTassetsStandMoreThanFiftyFourMillimetresPastTheOverhang) {
    suit::SuitType const suit = suit::SuitType::k_medium;
    ArmorLayout const a = armorLayout(suit);
    std::span<BodyPart const> const core = genderCoreBody(suit, Gender::k_female);
    std::size_t pelvis = 0;
    while (core[pelvis].kind != BodyPartKind::k_pelvis) ++pelvis;
    double const thigh = [&] {
        for (BodyPart const& p : core) {
            if (p.kind == BodyPartKind::k_thigh) return mmOf(p.radius);
        }
        return 0.0;
    }();
    FrameOffsetMm const joint = jointOf(suit, core[pelvis]);
    EntityMeshData const& armour = cached(suit, Gender::k_female)[pelvis].armor;
    double worst = -std::numeric_limits<double>::infinity();
    for (std::size_t v = static_cast<std::size_t>(a.pelvis_chevrons) * k_torso_chevron_vertices;
         v < armour.vertices.size(); ++v) {
        V3 const p = bodyFramePoint(armour.vertices[v].position, joint);
        double value = std::min(bodyPartOutsideMm(core[pelvis], p[0], p[1], p[2]),
                                femaleSeatJoinOutsideMm(suit, p[0], p[1], p[2]));
        for (BodyPart const& other : core) {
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
        worst = std::max(worst, value);
    }
    EXPECT_GT(worst, mmOf(armorReach(a, BodyPartKind::k_pelvis)) + k_tasset_overhang_mm + 54.0);
}

TEST_P(FemaleDeepTest, NoPelvisArmourVertexLiesDeepInsideTheFemaleSeat) {
    std::size_t const i = indexOf(BodyPartKind::k_pelvis);
    FrameOffsetMm const joint = jointOf(suit(), core()[i]);
    for (EntityVertex const& v : female()[i].armor.vertices) {
        V3 const p = bodyFramePoint(v.position, joint);
        ASSERT_GE(femaleSeatOutsideMm(suit(), p[0], p[1], p[2]),
                  -k_suit_mesh_envelope_tolerance_mm);
    }
}

// --- clearance ---

TEST_P(FemaleDeepTest, TheTorsoArmourKeepsTheMaleClearancesAtRest) {
    std::vector<ExhaustRay> const rays = suitExhaustRays(suit());
    std::vector<ArmLayoutStow> const stows = armLayoutStows(suit());
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit());
    double const stow_gap = mmOf(k_stow_gap - 1 * mm);
    constexpr double k_tol = 1e-3;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        BodyPartKind const kind = core()[i].kind;
        if (kind != BodyPartKind::k_chest && kind != BodyPartKind::k_abdomen &&
            kind != BodyPartKind::k_pelvis && kind != BodyPartKind::k_thigh) {
            continue;
        }
        SCOPED_TRACE(i);
        FrameOffsetMm const joint = jointOf(suit(), core()[i]);
        EntityMeshData const& armour = female()[i].armor;
        std::vector<ExhaustRay> const checked = checkedRays(suit(), rays, kind, false);
        std::vector<ExhaustRay> const tasset_checked = checkedRays(suit(), rays, kind, true);
        std::size_t const tassets =
            kind == BodyPartKind::k_pelvis ? tassetBegin() : armour.vertices.size();
        for (std::size_t v = 0; v < armour.vertices.size(); ++v) {
            V3 const p = bodyFramePoint(armour.vertices[v].position, joint);
            Vec3<double> const q{p[0], p[1], p[2]};
            if (v < tassets) {
                ASSERT_LE(exhaustCarveMm(checked, q), 0.0) << v;
            } else {
                ASSERT_LE(exhaustCarveMm(tasset_checked, q), k_female_seat_column_overlap_mm) << v;
            }
            for (ArmLayoutStow const& s : stows) {
                for (std::size_t k = 0; k < s.solid_count; ++k) {
                    ASSERT_GE(weaponBoxOutsideMm(s.solids[k], q), stow_gap - k_tol) << v;
                }
            }
            for (ThrusterGeometry const& pod : pods) {
                ASSERT_GE(dist(p, rfu(pod.center)), mmOf(pod.radius) + k_pack_orb_gap_mm - k_tol)
                    << v;
            }
        }
    }
}

}  // namespace
}  // namespace unbound::render3d
