#include "src/unbound/render/entity_shader_uniforms.hpp"

#include <gtest/gtest.h>

#include <cstddef>

#include "src/unbound/render/entity_vertex.hpp"

// PLAN-suit-mesh-pipeline: the std140 fragment block and the vertex as the headers state them,
// and the one-colour helper every non-mesh draw pushes.
namespace unbound::render3d {
namespace {

static_assert(sizeof(EntityFragUniforms) == 144);
static_assert(offsetof(EntityFragUniforms, palette) == 0);
static_assert(offsetof(EntityFragUniforms, glow) == 64);
static_assert(offsetof(EntityFragUniforms, tone_glow) == 80);
static_assert(sizeof(EntityVertex) == 28);
static_assert(offsetof(EntityVertex, position) == 0);
static_assert(offsetof(EntityVertex, normal) == 12);
static_assert(offsetof(EntityVertex, tone) == 24);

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

}  // namespace
}  // namespace unbound::render3d
