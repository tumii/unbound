/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/merc_armour_mesh.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <numbers>
#include <tuple>
#include <utility>

#include "src/unbound/render/entity_shader_uniforms.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/glow_tuning.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// merc_armour_mesh.hpp against its Doxygen: the plate table, the ridge rule, the edged tube's
// relations and the reach. Vertex counts and sampling stay unpinned.
namespace unbound::render3d {
namespace {

using V3 = std::array<double, 3>;

constexpr std::array<suit::SuitType, 3> k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                                                suit::SuitType::k_heavy};
constexpr double k_pi = std::numbers::pi;
constexpr double k_tol = 1e-3;  // mm, the header's bound

V3 v3(std::array<float, 3> const& a) { return {a[0], a[1], a[2]}; }
V3 sub(V3 const& a, V3 const& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
V3 scale(V3 const& a, double k) { return {a[0] * k, a[1] * k, a[2] * k}; }
double dot(V3 const& a, V3 const& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
V3 cross(V3 const& a, V3 const& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
double len(V3 const& a) { return std::sqrt(dot(a, a)); }
V3 unit(V3 const& a) { return scale(a, 1.0 / len(a)); }

// A vertex in the tube's own coordinates.
struct TubePoint {
    double along;
    V3 radial;     // from the axis, across `u`
    double angle;  // about the segment from `edge` toward cross(u, edge)
};

struct Frame {
    V3 start;
    V3 u;
    V3 edge;
    V3 w;
    double length;
    double r0;
    double r1;
};

Frame frameOf(EdgedTubeShape const& s) {
    V3 const d = sub(v3(s.end), v3(s.start));
    V3 const u = unit(d);
    V3 const edge = v3(s.edge);
    return {v3(s.start),
            u,
            edge,
            cross(u, edge),
            len(d),
            s.radius,
            s.end_radius == 0.0f ? s.radius : s.end_radius};
}

TubePoint tubePoint(Frame const& f, V3 const& p) {
    V3 const off = sub(p, f.start);
    double const along = dot(off, f.u);
    V3 const radial = sub(off, scale(f.u, along));
    return {along, radial, std::atan2(dot(radial, f.w), dot(radial, f.edge))};
}

double outerRadius(Frame const& f, double along) {
    return f.r0 + ((f.r1 - f.r0) * along / f.length);
}

EdgedTubeShape cylinder() {
    return {.start = {10.0f, 20.0f, 30.0f},
            .end = {10.0f, 220.0f, 30.0f},
            .edge = {1.0f, 0.0f, 0.0f},
            .radius = 40.0f,
            .thickness = 8.0f};
}

EdgedTubeShape cone() {
    EdgedTubeShape s = cylinder();
    s.end_radius = 28.0f;
    return s;
}

// The classes the contract names: cylinder and cone, whole and open, small and shipped edge.
std::array<EdgedTubeShape, 8> shapes() {
    std::array<EdgedTubeShape, 8> out{};
    std::size_t at = 0;
    for (bool const conic : {false, true}) {
        for (float const arc : {1.0f, 0.75f}) {
            for (float const share : {0.1f, k_merc_edge_share}) {
                EdgedTubeShape s = conic ? cone() : cylinder();
                s.arc = arc;
                s.edge_share = share;
                out[at++] = s;
            }
        }
    }
    return out;
}

using Key = std::tuple<long long, long long, long long>;
Key keyOf(V3 const& p) {
    return {std::llround(p[0] * 1000.0), std::llround(p[1] * 1000.0), std::llround(p[2] * 1000.0)};
}

void expectClosed(EntityMeshData const& m) {
    std::map<std::pair<Key, Key>, int> edges;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        for (std::size_t k = 0; k < 3; ++k) {
            Key const a = keyOf(v3(m.vertices[m.indices[t + k]].position));
            Key const b = keyOf(v3(m.vertices[m.indices[t + ((k + 1) % 3)]].position));
            if (a != b) ++edges[{a, b}];
        }
    }
    ASSERT_FALSE(edges.empty());
    for (auto const& [edge, count] : edges) {
        auto const reverse = edges.find({edge.second, edge.first});
        ASSERT_TRUE(reverse != edges.end()) << "an open edge";
        EXPECT_EQ(reverse->second, count);
    }
}

double signedVolume(EntityMeshData const& m) {
    double v = 0.0;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        v += dot(v3(m.vertices[m.indices[t]].position),
                 cross(v3(m.vertices[m.indices[t + 1]].position),
                       v3(m.vertices[m.indices[t + 2]].position)));
    }
    return v / 6.0;
}

TEST(BuildEdgedTubeTest, EveryVertexLiesWithinTheApexRadiusAndTheSpan) {
    for (EdgedTubeShape const& s : shapes()) {
        Frame const f = frameOf(s);
        EntityMeshData const m = buildEdgedTube(s);
        ASSERT_FALSE(m.vertices.empty());
        for (EntityVertex const& v : m.vertices) {
            TubePoint const p = tubePoint(f, v3(v.position));
            EXPECT_GE(p.along, -k_tol);
            EXPECT_LE(p.along, f.length + k_tol);
            EXPECT_LE(len(p.radial), (1.0 + s.edge_share) * outerRadius(f, p.along) + k_tol);
        }
    }
}

TEST(BuildEdgedTubeTest, TheOutermostVertexAtEachEndIsTheApexAlongTheEdge) {
    for (EdgedTubeShape const& s : shapes()) {
        Frame const f = frameOf(s);
        EntityMeshData const m = buildEdgedTube(s);
        for (bool const far_end : {false, true}) {
            double const x = far_end ? f.length : 0.0;
            double best = -1.0;
            double side = 1.0;
            for (EntityVertex const& v : m.vertices) {
                TubePoint const p = tubePoint(f, v3(v.position));
                if (std::fabs(p.along - x) > k_tol) continue;
                if (double const out = dot(p.radial, f.edge); out > best) {
                    best = out;
                    side = dot(p.radial, f.w);
                }
            }
            EXPECT_NEAR(best, (1.0 + s.edge_share) * outerRadius(f, x), k_tol);
            EXPECT_NEAR(side, 0.0, k_tol);
        }
    }
}

// A smooth vertex's normal is radial, outward on the outer surface and inward on the inner one.
TEST(BuildEdgedTubeTest, RoundVerticesLieOnTheirSurfacesCircle) {
    for (EdgedTubeShape const& s : shapes()) {
        Frame const f = frameOf(s);
        int outer = 0;
        int inner = 0;
        for (EntityVertex const& v : buildEdgedTube(s).vertices) {
            TubePoint const p = tubePoint(f, v3(v.position));
            double const lean = dot(v3(v.normal), unit(p.radial));
            if (std::fabs(lean) < 0.9999) continue;
            double const r = outerRadius(f, p.along);
            if (lean > 0.0) {
                ++outer;
                EXPECT_NEAR(len(p.radial), r, k_tol);
            } else {
                ++inner;
                EXPECT_NEAR(len(p.radial), r - s.thickness, k_tol);
            }
        }
        EXPECT_GT(outer, 0);
        EXPECT_GT(inner, 0);
    }
}

TEST(BuildEdgedTubeTest, IsClosedWithPositiveVolumeAndUnitNormals) {
    for (EdgedTubeShape const& s : shapes()) {
        EntityMeshData const m = buildEdgedTube(s);
        expectClosed(m);
        EXPECT_GT(signedVolume(m), 0.0);
        for (EntityVertex const& v : m.vertices) EXPECT_NEAR(len(v3(v.normal)), 1.0, 1e-5);
    }
}

TEST(BuildEdgedTubeTest, EveryTriangleFacesTheSideItsVertexNormalsDo) {
    for (EdgedTubeShape const& s : shapes()) {
        EntityMeshData const m = buildEdgedTube(s);
        for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
            V3 const p0 = v3(m.vertices[m.indices[t]].position);
            V3 const facing = cross(sub(v3(m.vertices[m.indices[t + 1]].position), p0),
                                    sub(v3(m.vertices[m.indices[t + 2]].position), p0));
            if (len(facing) < 1e-6) continue;
            // An end face keeps its wall's radial normal, so it lights as the wall.
            if (std::fabs(dot(facing, frameOf(s).u)) > 0.99 * len(facing)) continue;
            EXPECT_GT(dot(facing, v3(m.vertices[m.indices[t]].normal)), 0.0) << t;
        }
    }
}

TEST(BuildEdgedTubeTest, EndFacesCarryTheirWallsRadialNormal) {
    for (EdgedTubeShape const& s : shapes()) {
        EntityMeshData const m = buildEdgedTube(s);
        V3 const u = frameOf(s).u;
        for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
            V3 const p0 = v3(m.vertices[m.indices[t]].position);
            V3 const facing = cross(sub(v3(m.vertices[m.indices[t + 1]].position), p0),
                                    sub(v3(m.vertices[m.indices[t + 2]].position), p0));
            if (len(facing) < 1e-6 || std::fabs(dot(facing, u)) < 0.99 * len(facing)) continue;
            EXPECT_NEAR(dot(v3(m.vertices[m.indices[t]].normal), u), 0.0, 1e-3);
        }
    }
}

TEST(BuildEdgedTubeTest, IsMirrorSymmetricInThePlaneThroughTheSegmentAndTheEdge) {
    for (EdgedTubeShape const& s : shapes()) {
        Frame const f = frameOf(s);
        EntityMeshData const m = buildEdgedTube(s);
        for (EntityVertex const& v : m.vertices) {
            V3 const p = v3(v.position);
            V3 const mirrored = sub(p, scale(f.w, 2.0 * dot(sub(p, f.start), f.w)));
            double nearest = 1e18;
            for (EntityVertex const& o : m.vertices) {
                nearest = std::min(nearest, len(sub(v3(o.position), mirrored)));
            }
            EXPECT_LE(nearest, k_tol);
        }
    }
}

TEST(BuildEdgedTubeTest, AnOpenTubeKeepsNoVertexInTheOpenAngle) {
    EdgedTubeShape s = cone();
    s.arc = 0.75f;
    Frame const f = frameOf(s);
    for (EntityVertex const& v : buildEdgedTube(s).vertices) {
        TubePoint const p = tubePoint(f, v3(v.position));
        EXPECT_GE(k_pi - std::fabs(p.angle), (0.25 * k_pi) - k_tol);
    }
}

TEST(BuildEdgedTubeTest, AWholeTubeReachesTheBackOfTheCircle) {
    EdgedTubeShape const s = cylinder();
    Frame const f = frameOf(s);
    double back = 0.0;
    for (EntityVertex const& v : buildEdgedTube(s).vertices) {
        back = std::max(back, -dot(tubePoint(f, v3(v.position)).radial, f.edge));
    }
    EXPECT_GT(back, 0.99 * f.r0);
}

TEST(BuildEdgedTubeTest, EveryVertexHasTheShapesToneAndNoGlowBit) {
    for (MeshTone const tone : {MeshTone::k_primary, MeshTone::k_secondary}) {
        EdgedTubeShape s = cone();
        s.tone = tone;
        for (EntityVertex const& v : buildEdgedTube(s).vertices) {
            EXPECT_EQ(v.tone, static_cast<std::uint32_t>(tone));
        }
    }
}

TEST(BuildEdgedTubeTest, SelfGlowAddsTheBitToEveryVertexAndChangesNothingElse) {
    EdgedTubeShape s = cone();
    EntityMeshData const plain = buildEdgedTube(s);
    s.self_glow = true;
    EntityMeshData const glowing = buildEdgedTube(s);
    ASSERT_EQ(glowing.vertices.size(), plain.vertices.size());
    EXPECT_EQ(glowing.indices, plain.indices);
    for (std::size_t i = 0; i < plain.vertices.size(); ++i) {
        EXPECT_EQ(glowing.vertices[i].tone, plain.vertices[i].tone | k_tone_self_glow_bit);
        EXPECT_EQ(glowing.vertices[i].position, plain.vertices[i].position);
    }
}

TEST(BuildEdgedTubeTest, TwoCallsGiveIdenticalMeshes) {
    EntityMeshData const a = buildEdgedTube(cone());
    EntityMeshData const b = buildEdgedTube(cone());
    ASSERT_EQ(a.vertices.size(), b.vertices.size());
    EXPECT_EQ(a.indices, b.indices);
    EXPECT_EQ(
        std::memcmp(a.vertices.data(), b.vertices.data(), a.vertices.size() * sizeof(EntityVertex)),
        0);
}

TEST(BuildEdgedTubeTest, EachViolatedPreconditionGivesAnEmptyMesh) {
    auto const expect_empty = [](auto change) {
        EdgedTubeShape s = cone();
        change(s);
        EntityMeshData const m = buildEdgedTube(s);
        EXPECT_TRUE(m.vertices.empty());
        EXPECT_TRUE(m.indices.empty());
    };
    expect_empty([](EdgedTubeShape& s) { s.end = s.start; });
    expect_empty([](EdgedTubeShape& s) { s.thickness = 0.0f; });
    expect_empty([](EdgedTubeShape& s) { s.thickness = -1.0f; });
    expect_empty([](EdgedTubeShape& s) { s.radius = s.thickness; });
    expect_empty([](EdgedTubeShape& s) { s.end_radius = s.thickness; });
    expect_empty([](EdgedTubeShape& s) { s.edge_share = 0.0f; });
    expect_empty([](EdgedTubeShape& s) { s.edge_share = -0.1f; });
    expect_empty([](EdgedTubeShape& s) { s.arc = 0.0f; });
    expect_empty([](EdgedTubeShape& s) { s.arc = 1.1f; });
    expect_empty([](EdgedTubeShape& s) { s.segments = 7; });
    // The kept arc would end on the tangent faces.
    expect_empty([](EdgedTubeShape& s) {
        s.arc = 0.9f * static_cast<float>(std::acos(1.0 / (1.0 + s.edge_share)) / k_pi);
    });
}

TEST(BuildEdgedTubeTest, TheLeastValidSegmentsAndAThinWallBuild) {
    EdgedTubeShape s = cone();
    s.segments = 8;
    s.thickness = 0.5f;
    EntityMeshData const m = buildEdgedTube(s);
    ASSERT_FALSE(m.vertices.empty());
    expectClosed(m);
}

// --- the plate table ---

TEST(MercArmourTest, TheLightWearsForearmsShinsAndTheChestPlate) {
    EXPECT_EQ(mercArmour(suit::SuitType::k_light),
              (MercArmour{.forearms = true, .shins = true, .chest_plate = true}));
}

TEST(MercArmourTest, TheMediumAddsUpperArmsThighsTorsoPlatesAndShoulderPlates) {
    EXPECT_EQ(mercArmour(suit::SuitType::k_medium), (MercArmour{.forearms = true,
                                                                .shins = true,
                                                                .chest_plate = true,
                                                                .upper_arms = true,
                                                                .thighs = true,
                                                                .abdomen_plate = true,
                                                                .pelvis_plate = true,
                                                                .shoulder_plates = true}));
}

TEST(MercArmourTest, TheHeavyAddsTheFourShells) {
    MercArmour expected = mercArmour(suit::SuitType::k_medium);
    expected.chest_shell = true;
    expected.shoulder_shell = true;
    expected.shin_shell = true;
    expected.boot_shell = true;
    EXPECT_EQ(mercArmour(suit::SuitType::k_heavy), expected);
}

TEST(MercArmourTest, EveryHeavierSuitExtendsTheLighter) {
    MercArmour const light = mercArmour(suit::SuitType::k_light);
    MercArmour const medium = mercArmour(suit::SuitType::k_medium);
    MercArmour const heavy = mercArmour(suit::SuitType::k_heavy);
    EXPECT_TRUE(mercArmourExtends(medium, light));
    EXPECT_TRUE(mercArmourExtends(heavy, medium));
    EXPECT_FALSE(mercArmourExtends(light, heavy));
}

// --- the ridge rule ---

constexpr float k_base = 3.0f;
constexpr float k_rise = 7.0f;
constexpr float k_sigma_max = 0.9f;
constexpr float k_span = 40.0f;
constexpr float k_ridge_y = 12.0f;

float ridged(float sigma, float height) {
    return mercRidgeOffset(k_base, k_rise, sigma, k_sigma_max, k_ridge_y + height, k_ridge_y,
                           k_span, true);
}
float keel(float sigma) {
    return mercRidgeOffset(k_base, k_rise, sigma, k_sigma_max, 0.0f, 0.0f, 0.0f, false);
}

TEST(MercRidgeOffsetTest, TheRidgeCrossingStandsTwoRisesUpAndAKeelOne) {
    EXPECT_FLOAT_EQ(ridged(0.0f, 0.0f), k_base + (2.0f * k_rise));
    EXPECT_FLOAT_EQ(keel(0.0f), k_base + k_rise);
}

TEST(MercRidgeOffsetTest, ACornerIsAtTheBase) {
    for (float const sigma : {-k_sigma_max, k_sigma_max}) {
        for (float const height : {-k_span, k_span}) {
            EXPECT_NEAR(ridged(sigma, height), k_base, 1e-5f);
        }
        EXPECT_NEAR(keel(sigma), k_base, 1e-5f);
    }
}

TEST(MercRidgeOffsetTest, IsSymmetricAcrossBothRidges) {
    for (float const sigma : {0.1f, 0.45f, 0.8f}) {
        for (float const height : {5.0f, 20.0f}) {
            EXPECT_FLOAT_EQ(ridged(sigma, height), ridged(-sigma, height));
            EXPECT_FLOAT_EQ(ridged(sigma, height), ridged(sigma, -height));
        }
    }
}

TEST(MercRidgeOffsetTest, FallsStrictlyAwayFromEachRidge) {
    EXPECT_GT(ridged(0.2f, 10.0f), ridged(0.5f, 10.0f));
    EXPECT_GT(ridged(0.5f, 10.0f), ridged(k_sigma_max, 10.0f));
    EXPECT_GT(ridged(0.2f, 10.0f), ridged(0.2f, 25.0f));
    EXPECT_GT(ridged(0.2f, 25.0f), ridged(0.2f, k_span));
    EXPECT_GT(keel(0.2f), keel(0.5f));
}

TEST(MercRidgeOffsetTest, IsAffineOnAQuadrant) {
    float const mid = ridged((0.1f + 0.7f) / 2.0f, (4.0f + 30.0f) / 2.0f);
    EXPECT_NEAR(mid, (ridged(0.1f, 4.0f) + ridged(0.7f, 30.0f)) / 2.0f, 1e-4f);
}

TEST(MercRidgeOffsetTest, NoRiseGivesTheBaseEverywhere) {
    for (float const sigma : {-0.9f, 0.0f, 0.3f}) {
        for (bool const row : {false, true}) {
            EXPECT_FLOAT_EQ(
                mercRidgeOffset(k_base, 0.0f, sigma, k_sigma_max, 5.0f, 12.0f, k_span, row),
                k_base);
        }
    }
}

TEST(MercRidgeOffsetTest, AKeelReadsNoRowArguments) {
    EXPECT_FLOAT_EQ(mercRidgeOffset(k_base, k_rise, 0.3f, k_sigma_max, 99.0f, -4.0f, 0.0f, false),
                    keel(0.3f));
}

// --- the reach ---

bool reachIsZero(suit::SuitType suit, BodyPartKind kind) {
    MercArmour const a = mercArmour(suit);
    switch (kind) {
        case BodyPartKind::k_forearm:
            return !a.forearms;
        case BodyPartKind::k_shin:
            return !a.shins;
        case BodyPartKind::k_chest:
            return !a.chest_plate;
        case BodyPartKind::k_upper_arm:
            return !a.upper_arms;
        case BodyPartKind::k_thigh:
            return !a.thighs;
        case BodyPartKind::k_abdomen:
            return !a.abdomen_plate;
        case BodyPartKind::k_pelvis:
            return !a.pelvis_plate;
        case BodyPartKind::k_shoulder_joint:
            return !a.shoulder_plates;
        default:
            return true;
    }
}

TEST(MercArmourReachTest, IsZeroExactlyForTheKindsThatCarryNoBoundedPlate) {
    for (suit::SuitType const suit : k_suits) {
        for (BodyPart const& part : suitCoreBody(suit)) {
            SCOPED_TRACE(static_cast<int>(part.kind));
            float const reach = mercArmourReachMm(suit, part.kind);
            if (reachIsZero(suit, part.kind)) {
                EXPECT_EQ(reach, 0.0f);
            } else {
                EXPECT_GT(reach, 0.0f);
            }
        }
    }
}

TEST(MercArmourReachTest, GrowsFromTheLightToTheHeavyPerKind) {
    for (BodyPart const& part : suitCoreBody(suit::SuitType::k_light)) {
        SCOPED_TRACE(static_cast<int>(part.kind));
        EXPECT_LE(mercArmourReachMm(suit::SuitType::k_light, part.kind),
                  mercArmourReachMm(suit::SuitType::k_medium, part.kind));
        EXPECT_LE(mercArmourReachMm(suit::SuitType::k_medium, part.kind),
                  mercArmourReachMm(suit::SuitType::k_heavy, part.kind));
    }
}

double thicknessMm(suit::SuitType suit) {
    return static_cast<double>(armorLayout(suit).plate_thickness.numerical_value_in(mm));
}

TEST(MercArmourReachTest, TheChestAndShoulderAddTheirShellsStackOnlyWithTheShell) {
    double const gs = k_plate_seat_gap.numerical_value_in(mm);
    double const layer = k_chest_shell_layer.numerical_value_in(mm);
    suit::SuitType const medium = suit::SuitType::k_medium;
    suit::SuitType const heavy = suit::SuitType::k_heavy;
    EXPECT_NEAR(mercArmourReachMm(medium, BodyPartKind::k_chest),
                gs + (3.0 * thicknessMm(medium)) + k_merc_chest_stand_off_mm, 1e-4);
    EXPECT_NEAR(mercArmourReachMm(heavy, BodyPartKind::k_chest),
                gs + (4.0 * thicknessMm(heavy)) + k_merc_chest_stand_off_mm +
                    k_shell_gap.numerical_value_in(mm) + (2.0 * layer),
                1e-4);
    EXPECT_NEAR(mercArmourReachMm(medium, BodyPartKind::k_shoulder_joint),
                gs + (2.0 * thicknessMm(medium)) + k_merc_shoulder_stand_off_mm, 1e-4);
    EXPECT_NEAR(mercArmourReachMm(heavy, BodyPartKind::k_shoulder_joint),
                gs + (4.0 * thicknessMm(heavy)) + k_merc_shoulder_stand_off_mm +
                    k_shell_gap.numerical_value_in(mm),
                1e-4);
}

// --- the glow's bound ---

TEST(SelfGlowTest, TheWeightedSeamPeakStaysBelowTheBloomThreshold) {
    EXPECT_LT(k_tone_self_glow_weight * render::k_glow_peak_suit_seam, render::k_bloom_threshold);
}

// An ember fragment is the k_emissive tone lit and glowing, both times the ember weight
// (entity_shader_uniforms.hpp). Under k_suit_lighting a lit colour within [0, 1] stays at most 1
// on every face without a highlight, and the emissive tone has none, so the ember's peak is at most
// the weight times one plus the seam glow peak.
TEST(SelfGlowTest, AShellsEmberPeakStaysBelowTheBloomThreshold) {
    auto const emissive = static_cast<std::size_t>(MeshTone::k_emissive);
    ASSERT_EQ(k_suit_lighting.tone_specular[emissive], 0.0f);
    EXPECT_LT(k_tone_ember_weight * (1.0f + render::k_glow_peak_suit_seam),
              render::k_bloom_threshold)
        << "a shell's ember stays dull";
}

}  // namespace
}  // namespace unbound::render3d
