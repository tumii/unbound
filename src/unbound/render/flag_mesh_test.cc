/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/flag_mesh.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

#include "src/unbound/render/entity_lighting.hpp"
#include "src/unbound/render/entity_shader_uniforms.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/glow_tuning.hpp"
#include "src/unbound/render/mail_pattern.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/flag.hpp"

// flag_mesh.hpp against its Doxygen: the mesh's integrity and bounds for every faction, each
// faction's stated marks (MERC edge strips and ball, CORE mail tone, split gap and stripe groups,
// DEEP rings and inward-glowing plates), determinism and the skin and glow mappings. Dimensions
// are read from the header's constants; only the stated bounds and relations are asserted.
namespace unbound::render3d {
namespace {

using render::Faction;

constexpr std::array<Faction, 3> k_factions = {Faction::k_merc, Faction::k_core, Faction::k_deep};

float poleHeight() { return static_cast<float>(toMillimetersF64(k_flag_pole_height_mm)); }
float barWidth() { return static_cast<float>(toMillimetersF64(k_flag_tbar_width_mm)); }
float poleRadius() { return static_cast<float>(toMillimetersF64(k_flag_pole_radius_mm)); }

bool isEmissive(EntityVertex const& v) { return paletteToneOf(v.tone) == MeshTone::k_emissive; }

float degreesAround(float a, float b) {
    float deg = std::atan2(b, a) * 180.0f / std::numbers::pi_v<float>;
    return deg < 0.0f ? deg + 360.0f : deg;
}

float angularDistance(float a_deg, float b_deg) {
    float d = std::fmod(std::fabs(a_deg - b_deg), 360.0f);
    return d > 180.0f ? 360.0f - d : d;
}

// Each angle lies within `within_deg` of one of `centres`, and every centre has some angle.
void expectAngularGroups(std::vector<float> const& angles, std::vector<float> const& centres,
                         float within_deg) {
    ASSERT_FALSE(angles.empty());
    std::vector<int> hits(centres.size(), 0);
    for (float a : angles) {
        bool found = false;
        for (std::size_t i = 0; i < centres.size(); ++i) {
            if (angularDistance(a, centres[i]) <= within_deg) {
                ++hits[i];
                found = true;
            }
        }
        EXPECT_TRUE(found) << "angle " << a << " in no group";
    }
    for (std::size_t i = 0; i < centres.size(); ++i) {
        EXPECT_GT(hits[i], 0) << "group at " << centres[i] << " empty";
    }
}

// The vertices of every triangle (emissive or not, as `emissive`) whose span along `axis`
// straddles `at`: long straight parts carry vertices only at their ends, so the parts crossing a
// section are found by their triangles.
std::vector<EntityVertex> verticesOfTrianglesCrossing(EntityMeshData const& mesh, std::size_t axis,
                                                      float at, bool emissive) {
    std::vector<EntityVertex> out;
    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        float lo = 1e9f;
        float hi = -1e9f;
        bool all_tone = true;
        for (std::size_t k = 0; k < 3; ++k) {
            EntityVertex const& v = mesh.vertices[mesh.indices[t + k]];
            lo = std::min(lo, v.position[axis]);
            hi = std::max(hi, v.position[axis]);
            all_tone = all_tone && isEmissive(v) == emissive;
        }
        if (all_tone && lo <= at && hi >= at) {
            for (std::size_t k = 0; k < 3; ++k) {
                out.push_back(mesh.vertices[mesh.indices[t + k]]);
            }
        }
    }
    return out;
}

class FlagMeshAllFactionsTest : public ::testing::TestWithParam<Faction> {};

TEST_P(FlagMeshAllFactionsTest, IsANonEmptyTriangleListWithValidIndices) {
    EntityMeshData const mesh = buildFlagMesh(GetParam());
    ASSERT_FALSE(mesh.vertices.empty());
    ASSERT_FALSE(mesh.indices.empty());
    EXPECT_EQ(mesh.indices.size() % 3, 0u);
    for (std::uint32_t i : mesh.indices) {
        ASSERT_LT(i, mesh.vertices.size());
    }
}

TEST_P(FlagMeshAllFactionsTest, EveryVertexLiesInsideTheStatedBounds) {
    float const half_w = barWidth() / 2.0f;
    for (EntityVertex const& v : buildFlagMesh(GetParam()).vertices) {
        EXPECT_LE(std::fabs(v.position[0]), half_w + 10.0f);
        EXPECT_GE(v.position[1], -10.0f);
        EXPECT_LE(v.position[1], poleHeight() + 100.0f);
        EXPECT_LE(std::fabs(v.position[2]), 100.0f);
    }
}

TEST_P(FlagMeshAllFactionsTest, ThePoleReachesItsBaseAndTheBarBothTips) {
    float const h = poleHeight();
    float const reach = barWidth() / 2.0f - 1.0f;
    bool base = false;
    bool right_tip = false;
    bool left_tip = false;
    for (EntityVertex const& v : buildFlagMesh(GetParam()).vertices) {
        auto const& p = v.position;
        if (p[1] <= 1.0f && std::hypot(p[0], p[2]) <= poleRadius() + 10.0f) {
            base = true;
        }
        bool const on_bar = std::hypot(p[1] - h, p[2]) <= 2.0f * poleRadius();
        right_tip = right_tip || (on_bar && p[0] >= reach);
        left_tip = left_tip || (on_bar && p[0] <= -reach);
    }
    EXPECT_TRUE(base);
    EXPECT_TRUE(right_tip);
    EXPECT_TRUE(left_tip);
}

TEST_P(FlagMeshAllFactionsTest, HasEmissiveVertices) {
    bool any = false;
    for (EntityVertex const& v : buildFlagMesh(GetParam()).vertices) {
        any = any || isEmissive(v);
    }
    EXPECT_TRUE(any);
}

TEST_P(FlagMeshAllFactionsTest, TwoCallsGiveEqualMeshes) {
    EntityMeshData const a = buildFlagMesh(GetParam());
    EntityMeshData const b = buildFlagMesh(GetParam());
    ASSERT_EQ(a.vertices.size(), b.vertices.size());
    EXPECT_EQ(a.indices, b.indices);
    for (std::size_t i = 0; i < a.vertices.size(); ++i) {
        EXPECT_EQ(a.vertices[i].position, b.vertices[i].position);
        EXPECT_EQ(a.vertices[i].normal, b.vertices[i].normal);
        EXPECT_EQ(a.vertices[i].tone, b.vertices[i].tone);
        EXPECT_EQ(a.vertices[i].skin_ring, b.vertices[i].skin_ring);
        EXPECT_EQ(a.vertices[i].skin_girth_mm, b.vertices[i].skin_girth_mm);
        EXPECT_EQ(a.vertices[i].skin_t_mm, b.vertices[i].skin_t_mm);
    }
}

INSTANTIATE_TEST_SUITE_P(Factions, FlagMeshAllFactionsTest, ::testing::ValuesIn(k_factions));

TEST(MercFlagMeshTest, EveryTriangleIsFlatShaded) {
    EntityMeshData const mesh = buildFlagMesh(Faction::k_merc);
    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        auto const& a = mesh.vertices[mesh.indices[t]].position;
        auto const& b = mesh.vertices[mesh.indices[t + 1]].position;
        auto const& c = mesh.vertices[mesh.indices[t + 2]].position;
        std::array<float, 3> const u{b[0] - a[0], b[1] - a[1], b[2] - a[2]};
        std::array<float, 3> const w{c[0] - a[0], c[1] - a[1], c[2] - a[2]};
        std::array<float, 3> n{u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2],
                               u[0] * w[1] - u[1] * w[0]};
        float const len = std::hypot(n[0], n[1], n[2]);
        if (len < 1e-3f) {
            continue;  // degenerate: no flat normal to compare against
        }
        for (float& x : n) {
            x /= len;
        }
        for (std::size_t k = 0; k < 3; ++k) {
            auto const& vn = mesh.vertices[mesh.indices[t + k]].normal;
            EXPECT_GT(vn[0] * n[0] + vn[1] * n[1] + vn[2] * n[2], 0.999f) << "triangle " << t / 3;
        }
    }
}

TEST(MercFlagMeshTest, TonesArePrimaryOrEmissiveWithoutMail) {
    for (EntityVertex const& v : buildFlagMesh(Faction::k_merc).vertices) {
        EXPECT_TRUE(v.tone == static_cast<std::uint32_t>(MeshTone::k_primary) ||
                    v.tone == static_cast<std::uint32_t>(MeshTone::k_emissive))
            << v.tone;
        EXPECT_FALSE(mailAxisOf(v.tone).has_value());
    }
}

TEST(MercFlagMeshTest, MidPoleGlowLiesOnTheSixEdgeLines) {
    float const h = poleHeight();
    float const r = poleRadius();
    std::array<int, 6> hits{};
    int count = 0;
    for (EntityVertex const& v :
         verticesOfTrianglesCrossing(buildFlagMesh(Faction::k_merc), 1, h / 2.0f, true)) {
        ++count;
        float best = 1e9f;
        int best_k = 0;
        for (int k = 0; k < 6; ++k) {
            float const th =
                (30.0f + 60.0f * static_cast<float>(k)) * std::numbers::pi_v<float> / 180.0f;
            float const d =
                std::hypot(v.position[0] - r * std::cos(th), v.position[2] - r * std::sin(th));
            if (d < best) {
                best = d;
                best_k = k;
            }
        }
        EXPECT_LE(best, k_merc_flag_edge_mm);
        ++hits[static_cast<std::size_t>(best_k)];
    }
    EXPECT_GT(count, 0);
    for (int k = 0; k < 6; ++k) {
        EXPECT_GT(hits[static_cast<std::size_t>(k)], 0) << "edge " << k;
    }
}

TEST(MercFlagMeshTest, TheBallRisesAboveTheBar) {
    float top = -1e9f;
    for (EntityVertex const& v : buildFlagMesh(Faction::k_merc).vertices) {
        top = std::max(top, v.position[1]);
    }
    EXPECT_GE(top, poleHeight() + 0.9f * k_merc_flag_ball_radius_mm);
}

TEST(CoreFlagMeshTest, EveryNonEmissiveVertexIsPrimaryMailAlongYWithASkinRing) {
    std::uint32_t const mail = mailTone(MeshTone::k_primary, MeshAxis::k_pos_y);
    for (EntityVertex const& v : buildFlagMesh(Faction::k_core).vertices) {
        if (isEmissive(v)) {
            continue;
        }
        EXPECT_EQ(v.tone, mail);
        EXPECT_GT(v.skin_girth_mm, 0.0f);
        EXPECT_NEAR(std::hypot(v.skin_ring[0], v.skin_ring[1]), 1.0f, 1e-3f);
    }
}

TEST(CoreFlagMeshTest, TheArmsLeaveAGapAboveThePoleTop) {
    float const pole_top = poleHeight() - k_core_flag_bend_radius_mm;
    for (EntityVertex const& v : buildFlagMesh(Faction::k_core).vertices) {
        if (std::fabs(v.position[0]) < k_core_flag_split_gap_mm / 2.0f) {
            EXPECT_LE(v.position[1], pole_top + 1.0f)
                << "x " << v.position[0] << " z " << v.position[2];
        }
    }
}

TEST(CoreFlagMeshTest, MidPoleStripesFallIntoSixAngularGroups) {
    float const h = poleHeight();
    std::vector<float> angles;
    for (EntityVertex const& v :
         verticesOfTrianglesCrossing(buildFlagMesh(Faction::k_core), 1, h / 2.0f, true)) {
        angles.push_back(degreesAround(v.position[0], v.position[2]));
    }
    expectAngularGroups(angles, {30.0f, 90.0f, 150.0f, 210.0f, 270.0f, 330.0f}, 10.0f);
}

TEST(CoreFlagMeshTest, EachArmStraightPartCarriesThreeStripeGroups) {
    EntityMeshData const mesh = buildFlagMesh(Faction::k_core);
    float const quarter = barWidth() / 4.0f;
    for (float side : {1.0f, -1.0f}) {
        float const at = side * quarter;
        float const axis_y = poleHeight();
        float const axis_z = 0.0f;
        std::vector<float> angles;
        for (EntityVertex const& v : verticesOfTrianglesCrossing(mesh, 0, at, true)) {
            angles.push_back(degreesAround(v.position[2] - axis_z, v.position[1] - axis_y));
        }
        SCOPED_TRACE(side);
        expectAngularGroups(angles, {90.0f, 210.0f, 330.0f}, 13.0f);
    }
}

TEST(CoreFlagMeshTest, ArmsLeaveThePoleTopInsideItsRadius) {
    float const pole_top = poleHeight() - k_core_flag_bend_radius_mm;
    std::array<bool, 2> root{};
    for (EntityVertex const& v : buildFlagMesh(Faction::k_core).vertices) {
        if (isEmissive(v) || std::fabs(v.position[1] - pole_top) > 1.0f) {
            continue;
        }
        EXPECT_LE(std::fabs(v.position[0]), poleRadius() + 0.5f) << "x " << v.position[0];
        if (std::fabs(v.position[0]) >= k_core_flag_split_gap_mm / 2.0f) {
            root[v.position[0] > 0.0f ? 0 : 1] = true;
        }
    }
    EXPECT_TRUE(root[0]);
    EXPECT_TRUE(root[1]);
}

TEST(CoreFlagMeshTest, ArmRootsSinkIntoThePoleTopInsideItsRadius) {
    float const pole_top = poleHeight() - k_core_flag_bend_radius_mm;
    std::array<bool, 2> root{};
    for (EntityVertex const& v : buildFlagMesh(Faction::k_core).vertices) {
        if (isEmissive(v) || v.position[1] >= pole_top) {
            continue;
        }
        EXPECT_LE(std::fabs(v.position[0]), poleRadius() + 0.5f)
            << "x " << v.position[0] << " y " << v.position[1];
        bool const in_root_band = v.position[1] >= pole_top - k_core_flag_bend_radius_mm &&
                                  v.position[1] < pole_top - 1.0f;
        if (in_root_band && std::fabs(v.position[0]) >= k_core_flag_split_gap_mm / 2.0f) {
            root[v.position[0] > 0.0f ? 0 : 1] = true;
        }
    }
    EXPECT_TRUE(root[0]);
    EXPECT_TRUE(root[1]);
}

TEST(CoreFlagMeshTest, ArmsStandOutOfBothClothFacesAlongTheBar) {
    float const cloth = static_cast<float>(toMillimetersF64(k_flag_patch_half_thickness_mm));
    float front = 0.0f;
    float back = 0.0f;
    for (EntityVertex const& v : buildFlagMesh(Faction::k_core).vertices) {
        if (isEmissive(v) || std::fabs(v.position[0]) < barWidth() / 4.0f) {
            continue;
        }
        front = std::max(front, v.position[2]);
        back = std::min(back, v.position[2]);
    }
    EXPECT_NEAR(front, k_core_flag_arm_half_depth_mm, 0.5f);
    EXPECT_NEAR(back, -k_core_flag_arm_half_depth_mm, 0.5f);
    EXPECT_GT(front, cloth);
    EXPECT_LT(back, -cloth);
}

TEST(DeepFlagMeshTest, TonesArePrimaryOrEmissiveWithoutMail) {
    for (EntityVertex const& v : buildFlagMesh(Faction::k_deep).vertices) {
        EXPECT_TRUE(v.tone == static_cast<std::uint32_t>(MeshTone::k_primary) ||
                    v.tone == static_cast<std::uint32_t>(MeshTone::k_emissive))
            << v.tone;
        EXPECT_FALSE(mailAxisOf(v.tone).has_value());
    }
}

TEST(DeepFlagMeshTest, ChevronPlatesStandInFrontAndBehindTheJoint) {
    float const h = poleHeight();
    float const off = poleRadius() + k_deep_flag_chevron_standoff_mm;
    bool front = false;
    bool back = false;
    for (EntityVertex const& v : buildFlagMesh(Faction::k_deep).vertices) {
        auto const& p = v.position;
        if (std::fabs(p[2]) < off) {
            continue;
        }
        front = front || p[2] >= off;
        back = back || p[2] <= -off;
        EXPECT_LE(std::fabs(p[0]), k_deep_flag_chevron_half_span_mm);
        EXPECT_GE(p[1], h - 150.0f);
        EXPECT_LE(p[1], h + 70.0f);
    }
    EXPECT_TRUE(front);
    EXPECT_TRUE(back);
}

TEST(DeepFlagMeshTest, ThePlatesGlowInward) {
    float const off = poleRadius() + k_deep_flag_chevron_standoff_mm / 2.0f;
    int count = 0;
    for (EntityVertex const& v : buildFlagMesh(Faction::k_deep).vertices) {
        if (!isEmissive(v) || std::fabs(v.position[2]) <= off) {
            continue;
        }
        ++count;
        EXPECT_LT(v.normal[2] * v.position[2], 0.0f)
            << "z " << v.position[2] << " normal z " << v.normal[2];
    }
    EXPECT_GT(count, 0);
}

TEST(DeepFlagMeshTest, RingsGlowAtTheBarQuartersAndTips) {
    float const quarter = barWidth() / 4.0f;
    float const tip = barWidth() / 2.0f;
    float const len = k_deep_flag_ring_length_mm;
    std::array<bool, 2> at_quarter{};
    std::array<bool, 2> at_tip{};
    for (EntityVertex const& v : buildFlagMesh(Faction::k_deep).vertices) {
        float const ax = std::fabs(v.position[0]);
        // Beyond the chevron plates every glowing vertex belongs to a ring.
        if (!isEmissive(v) || ax <= k_deep_flag_chevron_half_span_mm) {
            continue;
        }
        std::size_t const s = v.position[0] > 0.0f ? 0 : 1;
        bool const q = ax >= quarter - len / 2.0f && ax <= quarter + len / 2.0f;
        bool const t = ax >= tip - len && ax <= tip;
        EXPECT_TRUE(q || t) << "x " << v.position[0];
        at_quarter[s] = at_quarter[s] || q;
        at_tip[s] = at_tip[s] || t;
    }
    EXPECT_TRUE(at_quarter[0]);
    EXPECT_TRUE(at_quarter[1]);
    EXPECT_TRUE(at_tip[0]);
    EXPECT_TRUE(at_tip[1]);
}

// Whether (px, py) lies strictly inside the triangle a, b, c of the x-y plane, either winding.
bool strictlyInsideXY(std::array<float, 3> const& a, std::array<float, 3> const& b,
                      std::array<float, 3> const& c, float px, float py) {
    auto edge = [px, py](std::array<float, 3> const& p, std::array<float, 3> const& q) {
        return (q[0] - p[0]) * (py - p[1]) - (q[1] - p[1]) * (px - p[0]);
    };
    float const e0 = edge(a, b);
    float const e1 = edge(b, c);
    float const e2 = edge(c, a);
    constexpr float k_eps = 1e-2f;
    return (e0 > k_eps && e1 > k_eps && e2 > k_eps) || (e0 < -k_eps && e1 < -k_eps && e2 < -k_eps);
}

TEST(DeepFlagMeshTest, EachStandoffOverlapsItsPlateSeenAlongZ) {
    EntityMeshData const mesh = buildFlagMesh(Faction::k_deep);
    float const r = poleRadius();
    float const plate = r + k_deep_flag_chevron_standoff_mm;
    auto position = [&mesh](std::size_t index) -> std::array<float, 3> const& {
        return mesh.vertices[mesh.indices[index]].position;
    };
    for (float side : {1.0f, -1.0f}) {
        SCOPED_TRACE(side);
        // The plate's outer face: the triangles wholly beyond the plate's inner face (the
        // standoff's own end face lies on the inner face and is not among them).
        std::vector<std::size_t> outer_face;
        // The standoff: the faces bridging the pole's surface and the plate's inner face.
        std::vector<std::size_t> block;
        for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
            float lo = 1e9f;
            float hi = -1e9f;
            float ax = 0.0f;
            for (std::size_t k = 0; k < 3; ++k) {
                auto const& p = position(t + k);
                lo = std::min(lo, side * p[2]);
                hi = std::max(hi, side * p[2]);
                ax = std::max(ax, std::fabs(p[0]));
            }
            if (lo >= plate + 1.0f) outer_face.push_back(t);
            if (lo <= r + 1.0f && hi >= plate - 0.5f && ax <= k_deep_flag_chevron_half_span_mm) {
                block.push_back(t);
            }
        }
        ASSERT_FALSE(outer_face.empty());
        ASSERT_FALSE(block.empty());
        bool overlaps = false;
        for (std::size_t b : block) {
            for (std::size_t k = 0; k < 3 && !overlaps; ++k) {
                auto const& p = position(b + k);
                for (std::size_t f : outer_face) {
                    if (strictlyInsideXY(position(f), position(f + 1), position(f + 2), p[0],
                                         p[1])) {
                        overlaps = true;
                        break;
                    }
                }
            }
        }
        EXPECT_TRUE(overlaps);
    }
}

TEST(FlagSkinPatternTest, OnlyCoreWearsRoughSkin) {
    EXPECT_EQ(flagSkinPattern(Faction::k_merc), SkinPattern::k_none);
    EXPECT_EQ(flagSkinPattern(Faction::k_core), SkinPattern::k_rough_skin);
    EXPECT_EQ(flagSkinPattern(Faction::k_deep), SkinPattern::k_none);
}

TEST(FlagMarkGlowTest, EachFactionTakesItsSuitCounterpartsGlow) {
    EXPECT_EQ(flagMarkGlow(Faction::k_merc), render::k_glow_peak_suit_seam);
    EXPECT_EQ(flagMarkGlow(Faction::k_core), render::k_glow_peak_tentacle_stripe);
    EXPECT_EQ(flagMarkGlow(Faction::k_deep), render::k_glow_peak_telescope_ring);
}

// flagPatchColor: the patch's colour rule, and the shader bound it is drawn under.
constexpr std::array<SDL_FColor, 4> k_patch_test_colors{{
    {0.95f, 0.76f, 0.31f, 1.0f},  // Deep-like amber
    {0.10f, 0.70f, 0.65f, 0.5f},  // teal, translucent
    {1.0f, 0.0f, 0.0f, 1.0f},     // pure red
    {1.0f, 1.0f, 1.0f, 1.0f},     // white
}};

float maxChannel(SDL_FColor c) { return std::max({c.r, c.g, c.b}); }

TEST(FlagPatchColor, ScalesRgbByTheShadeAndKeepsAlpha) {
    for (SDL_FColor const c : k_patch_test_colors) {
        SDL_FColor const p = flagPatchColor(c);
        EXPECT_FLOAT_EQ(p.r, c.r * k_flag_patch_shade);
        EXPECT_FLOAT_EQ(p.g, c.g * k_flag_patch_shade);
        EXPECT_FLOAT_EQ(p.b, c.b * k_flag_patch_shade);
        EXPECT_EQ(p.a, c.a);
    }
}

TEST(FlagPatchColor, BlackStaysBlack) {
    SDL_FColor const p = flagPatchColor(SDL_FColor{0.0f, 0.0f, 0.0f, 1.0f});
    EXPECT_EQ(p.r, 0.0f);
    EXPECT_EQ(p.g, 0.0f);
    EXPECT_EQ(p.b, 0.0f);
    EXPECT_EQ(p.a, 1.0f);
}

TEST(FlagPatchColor, KeepsTheRatioBetweenChannels) {
    for (SDL_FColor const c : k_patch_test_colors) {
        SDL_FColor const p = flagPatchColor(c);
        float const pm = maxChannel(p);
        float const cm = maxChannel(c);
        ASSERT_GT(pm, 0.0f);
        EXPECT_NEAR(p.r / pm, c.r / cm, 1e-6f);
        EXPECT_NEAR(p.g / pm, c.g / cm, 1e-6f);
        EXPECT_NEAR(p.b / pm, c.b / cm, 1e-6f);
    }
}

TEST(FlagPatchColor, LitPlusGlowStaysBelowBloomThresholdAndKeepsHue) {
    std::array<float, 3> const light{0.0f, 0.0f, 1.0f};
    std::array<std::array<float, 3>, 3> const normals{{
        {0.0f, 0.0f, 1.0f},   // facing the light
        {0.0f, 0.0f, -1.0f},  // away from it
        {1.0f, 0.0f, 0.0f},   // sideways
    }};
    for (SDL_FColor const c : k_patch_test_colors) {
        SDL_FColor const p = flagPatchColor(c);
        float const cm = maxChannel(c);
        std::array<float, 3> const hue{c.r / cm, c.g / cm, c.b / cm};
        for (auto const& n : normals) {
            for (int tone = 0; tone < 4; ++tone) {
                std::array<float, 3> const lit = entityLitColor(
                    k_flat_entity_lighting, {p.r, p.g, p.b}, tone, n, light, {0.0f, 0.0f, 1.0f});
                std::array<float, 3> out{};
                for (std::size_t i = 0; i < 3; ++i) {
                    out[i] = lit[i] + hue[i] * k_glow_peak_flag_patch;
                    EXPECT_LE(out[i], render::k_bloom_threshold) << "channel " << i;
                }
                float const om = std::max({out[0], out[1], out[2]});
                ASSERT_GT(om, 0.0f);
                for (std::size_t i = 0; i < 3; ++i) {
                    EXPECT_NEAR(out[i] / om, hue[i], 1e-5f) << "channel " << i;
                }
            }
        }
    }
}

}  // namespace
}  // namespace unbound::render3d
