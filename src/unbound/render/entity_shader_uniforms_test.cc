/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/entity_shader_uniforms.hpp"

#include <gtest/gtest.h>

#include <cstddef>

#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/mesh_view_uniforms.hpp"

// The fragment half of the entity record and the vertex as the headers state them, and the
// one-colour helper every non-mesh draw writes into its record.
namespace unbound::render3d {
namespace {

static_assert(sizeof(EntityFragUniforms) == 160);
static_assert(offsetof(EntityFragUniforms, palette) == 0);
static_assert(offsetof(EntityFragUniforms, glow) == 64);
static_assert(offsetof(EntityFragUniforms, tone_glow) == 80);
// std140: six vec4 after the vec4[4] palette.
static_assert(offsetof(EntityFragUniforms, light) == 96);
static_assert(offsetof(EntityFragUniforms, tone_specular) == 112);
static_assert(offsetof(EntityFragUniforms, view) == 128);
static_assert(offsetof(EntityFragUniforms, exposure) == 144);
static_assert(sizeof(EntityVertex) == 44);
static_assert(offsetof(EntityVertex, position) == 0);
static_assert(offsetof(EntityVertex, normal) == 12);
static_assert(offsetof(EntityVertex, tone) == 24);
static_assert(offsetof(EntityVertex, skin_ring) == 28);
static_assert(offsetof(EntityVertex, skin_girth_mm) == 36);
static_assert(offsetof(EntityVertex, skin_t_mm) == 40);

constexpr float k_color[4] = {0.1f, 0.2f, 0.3f, 0.4f};
constexpr float k_glow[4] = {2.5f, 0.0f, -0.6f, 0.8f};

// Usable in a constant expression.
constexpr EntityFragUniforms k_constant = uniformColorFragUniforms(k_color, k_glow);
static_assert(k_constant.palette[3 * 4 + 2] == k_color[2]);
static_assert(k_constant.glow[0] == k_glow[0]);
static_assert(k_constant.tone_glow[3] == 1.0f);

TEST(UniformColorFragUniformsTest, EveryPaletteEntryIsTheColour) {
    EntityFragUniforms const u = uniformColorFragUniforms(k_color, k_glow);
    for (int tone = 0; tone < 4; ++tone) {
        for (int channel = 0; channel < 4; ++channel) {
            EXPECT_EQ(u.palette[tone * 4 + channel], k_color[channel]) << tone << " " << channel;
        }
    }
}

TEST(UniformColorFragUniformsTest, GlowIsCopiedAndEveryToneGlowIsOne) {
    EntityFragUniforms const u = uniformColorFragUniforms(k_color, k_glow);
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(u.glow[i], k_glow[i]) << i;
        EXPECT_EQ(u.tone_glow[i], 1.0f) << i;
    }
}

static_assert(k_constant.light[0] == k_flat_entity_lighting.ambient_ground);
static_assert(k_constant.view[0] == 0.0f && k_constant.view[1] == 0.0f &&
              k_constant.view[2] == 0.0f);

TEST(UniformColorFragUniformsTest, LightingIsTheFlatSetAndViewIsZero) {
    EntityFragUniforms const u = uniformColorFragUniforms(k_color, k_glow);
    EXPECT_EQ(u.light[0], k_flat_entity_lighting.ambient_ground);
    EXPECT_EQ(u.light[1], k_flat_entity_lighting.ambient_sky);
    EXPECT_EQ(u.light[2], k_flat_entity_lighting.diffuse);
    EXPECT_EQ(u.light[3], k_flat_entity_lighting.shininess);
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(u.tone_specular[i], k_flat_entity_lighting.tone_specular[i]) << i;
    }
    for (int i = 0; i < 3; ++i) EXPECT_EQ(u.view[i], 0.0f) << i;
}

constexpr EntityFragUniforms suitLitConstant() {
    EntityFragUniforms u = uniformColorFragUniforms(k_color, k_glow);
    setFragLighting(u, k_suit_lighting);
    return u;
}
static_assert(suitLitConstant().light[3] == k_suit_lighting.shininess);

TEST(SetFragLightingTest, WritesLightAndToneSpecularAndLeavesTheRest) {
    EntityFragUniforms const before = uniformColorFragUniforms(k_color, k_glow);
    EntityFragUniforms u = before;
    u.view[0] = 0.6f;
    u.view[2] = -0.8f;
    setFragLighting(u, k_suit_lighting);
    EXPECT_EQ(u.light[0], k_suit_lighting.ambient_ground);
    EXPECT_EQ(u.light[1], k_suit_lighting.ambient_sky);
    EXPECT_EQ(u.light[2], k_suit_lighting.diffuse);
    EXPECT_EQ(u.light[3], k_suit_lighting.shininess);
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(u.tone_specular[i], k_suit_lighting.tone_specular[i]) << i;
        EXPECT_EQ(u.glow[i], before.glow[i]) << i;
        EXPECT_EQ(u.tone_glow[i], before.tone_glow[i]) << i;
    }
    for (int i = 0; i < 16; ++i) EXPECT_EQ(u.palette[i], before.palette[i]) << i;
    EXPECT_EQ(u.view[0], 0.6f);
    EXPECT_EQ(u.view[2], -0.8f);
}

TEST(SetFragLightingTest, WritesExposureWhiteAndSceneLitFlagAndZeroesW) {
    EntityFragUniforms const before = uniformColorFragUniforms(k_color, k_glow);
    EntityFragUniforms u = before;
    u.exposure[2] = 7.0f;
    u.exposure[3] = 7.0f;
    setFragLighting(u, k_suit_lighting);
    EXPECT_EQ(u.exposure[0], k_suit_lighting.exposure);
    EXPECT_EQ(u.exposure[1], k_suit_lighting.white);
    EXPECT_EQ(u.exposure[2], 1.0f);
    EXPECT_EQ(u.exposure[3], 0.0f);
    for (int i = 0; i < 4; ++i) EXPECT_EQ(u.view[i], before.view[i]) << i;
}

TEST(SetFragLightingTest, FlatSetRestoresExposureOneAndNoCap) {
    EntityFragUniforms u = suitLitConstant();
    setFragLighting(u, k_flat_entity_lighting);
    EXPECT_EQ(u.exposure[0], k_flat_entity_lighting.exposure);
    EXPECT_EQ(u.exposure[1], k_flat_entity_lighting.white);
}

TEST(UniformColorFragUniformsTest, ExposureIsThatOfTheFlatSet) {
    EntityFragUniforms const u = uniformColorFragUniforms(k_color, k_glow);
    EXPECT_EQ(u.exposure[0], 1.0f);
    EXPECT_EQ(u.exposure[1], 0.0f);
    EXPECT_EQ(u.exposure[2], 0.0f);
    EXPECT_EQ(u.exposure[3], 0.0f);
}

TEST(SetFragLightingTest, SceneLitFlagOverwritesAStaleValueInBothDirections) {
    EntityFragUniforms u = uniformColorFragUniforms(k_color, k_glow);
    u.exposure[2] = 0.0f;
    u.exposure[3] = 5.0f;
    setFragLighting(u, k_lit_entity_lighting);
    EXPECT_EQ(u.exposure[2], 1.0f);
    EXPECT_EQ(u.exposure[3], 0.0f);
    EXPECT_EQ(u.exposure[0], k_lit_entity_lighting.exposure);
    EXPECT_EQ(u.exposure[1], k_lit_entity_lighting.white);
    EXPECT_EQ(u.light[0], k_lit_entity_lighting.ambient_ground);
    EXPECT_EQ(u.light[1], k_lit_entity_lighting.ambient_sky);
    EXPECT_EQ(u.light[2], k_lit_entity_lighting.diffuse);
    EXPECT_EQ(u.light[3], k_lit_entity_lighting.shininess);
    for (EntityLighting const& unlit :
         {k_flat_entity_lighting, k_unlit_entity_lighting, k_clay_entity_lighting}) {
        u.exposure[2] = 1.0f;
        u.exposure[3] = 5.0f;
        setFragLighting(u, unlit);
        EXPECT_EQ(u.exposure[2], 0.0f);
        EXPECT_EQ(u.exposure[3], 0.0f);
    }
}

TEST(EntityLightingConstantsTest, LitSetIsTheFlatSetWithSceneLit) {
    EXPECT_EQ(k_lit_entity_lighting.ambient_ground, k_flat_entity_lighting.ambient_ground);
    EXPECT_EQ(k_lit_entity_lighting.ambient_sky, k_flat_entity_lighting.ambient_sky);
    EXPECT_EQ(k_lit_entity_lighting.diffuse, k_flat_entity_lighting.diffuse);
    EXPECT_EQ(k_lit_entity_lighting.shininess, k_flat_entity_lighting.shininess);
    for (int i = 0; i < 4; ++i)
        EXPECT_EQ(k_lit_entity_lighting.tone_specular[i], k_flat_entity_lighting.tone_specular[i]);
    EXPECT_EQ(k_lit_entity_lighting.exposure, k_flat_entity_lighting.exposure);
    EXPECT_EQ(k_lit_entity_lighting.white, k_flat_entity_lighting.white);
    EXPECT_TRUE(k_lit_entity_lighting.scene_lit);
    EXPECT_FALSE(k_flat_entity_lighting.scene_lit);
}

TEST(EntityLightingConstantsTest, OnlySuitAndLitSetsAreSceneLit) {
    EXPECT_TRUE(k_suit_lighting.scene_lit);
    EXPECT_FALSE(k_flat_entity_lighting.scene_lit);
    EXPECT_FALSE(k_unlit_entity_lighting.scene_lit);
    EXPECT_FALSE(k_clay_entity_lighting.scene_lit);
}

}  // namespace
}  // namespace unbound::render3d
