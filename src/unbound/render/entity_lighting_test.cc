#include "src/unbound/render/entity_lighting.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>

#include "src/unbound/render/entity_shader_uniforms.hpp"

// entityLitColor (render/entity_lighting.hpp \detail) and the two lighting sets' documented
// relations (render/entity_shader_uniforms.hpp). Relations only; no lighting value as a literal.
namespace unbound::render3d {
namespace {

using Rgb = std::array<float, 3>;
using Dir = std::array<float, 3>;

constexpr float k_tol = 1e-5f;

constexpr Dir k_up{0, 0, 1};
constexpr Dir k_down{0, 0, -1};
constexpr Dir k_zero{0, 0, 0};

// k_suit_lighting's documented relations.
static_assert(k_suit_lighting.ambient_ground < k_suit_lighting.ambient_sky);
static_assert(k_suit_lighting.ambient_sky < k_flat_entity_lighting.ambient_sky);
static_assert(k_suit_lighting.ambient_sky + k_suit_lighting.diffuse <= 1.0f);
static_assert(k_suit_lighting.tone_specular[0] > 0 && k_suit_lighting.tone_specular[0] <= 0.5f);
static_assert(k_suit_lighting.tone_specular[1] > 0 && k_suit_lighting.tone_specular[1] <= 0.5f);
static_assert(k_suit_lighting.tone_specular[2] == 0 && k_suit_lighting.tone_specular[3] == 0);
// k_flat_entity_lighting: equal ground and sky ambient, no highlight.
static_assert(k_flat_entity_lighting.ambient_ground == k_flat_entity_lighting.ambient_sky);
static_assert(k_flat_entity_lighting.tone_specular[0] == 0 &&
              k_flat_entity_lighting.tone_specular[1] == 0 &&
              k_flat_entity_lighting.tone_specular[2] == 0 &&
              k_flat_entity_lighting.tone_specular[3] == 0);

Dir normalized(float x, float y, float z) {
    float const l = std::sqrt(x * x + y * y + z * z);
    return {x / l, y / l, z / l};
}

float lambertOf(Dir const& n, Dir const& l) {
    return std::fmax(n[0] * l[0] + n[1] * l[1] + n[2] * l[2], 0.0f);
}

float sum(Rgb const& c) { return c[0] + c[1] + c[2]; }

void expectRgbNear(Rgb const& a, Rgb const& b) {
    for (int i = 0; i < 3; ++i) EXPECT_NEAR(a[i], b[i], k_tol) << "channel " << i;
}

TEST(EntityLitColorTest, FlatSetIsColourTimesAmbientPlusDiffuseLambertForEveryNormalViewAndTone) {
    Dir const light = normalized(0.3f, -0.4f, 0.8f);
    Dir const normals[] = {light, normalized(0.4f, 0.3f, 0.0f), normalized(-0.3f, 0.4f, -0.8f),
                           k_up, k_down};
    Dir const views[] = {k_zero, normalized(1, 1, 1), light, normalized(-0.3f, 0.4f, -0.8f)};
    Rgb const color{0.8f, 0.4f, 0.1f};
    EntityLighting const& f = k_flat_entity_lighting;
    for (Dir const& n : normals) {
        float const k = f.ambient_sky + f.diffuse * lambertOf(n, light);
        Rgb const expected{color[0] * k, color[1] * k, color[2] * k};
        for (Dir const& v : views) {
            for (int tone = 0; tone < 4; ++tone) {
                SCOPED_TRACE(tone);
                expectRgbNear(entityLitColor(f, color, tone, n, light, v), expected);
            }
        }
    }
}

TEST(EntityLitColorTest, UnlitSetIsTheColourForEveryNormalViewAndTone) {
    Dir const light = normalized(0.3f, -0.4f, 0.8f);
    Dir const normals[] = {light, normalized(0.4f, 0.3f, 0.0f), normalized(-0.3f, 0.4f, -0.8f),
                           k_up, k_down};
    Dir const views[] = {k_zero, normalized(1, 1, 1), light, normalized(-0.3f, 0.4f, -0.8f)};
    Rgb const colors[] = {{0.8f, 0.4f, 0.1f}, {1, 1, 1}, {0, 0, 0}};
    for (Rgb const& color : colors) {
        for (Dir const& n : normals) {
            for (Dir const& v : views) {
                for (int tone = 0; tone < 4; ++tone) {
                    SCOPED_TRACE(tone);
                    expectRgbNear(entityLitColor(k_unlit_entity_lighting, color, tone, n, light, v),
                                  color);
                }
            }
        }
    }
}

TEST(EntityLitColorTest, SuitSetUpwardNormalIsLighterThanDownwardAtEqualLambert) {
    Dir const light{1, 0, 0};
    Rgb const color{0.5f, 0.5f, 0.5f};
    EXPECT_GT(sum(entityLitColor(k_suit_lighting, color, 2, k_up, light, k_zero)),
              sum(entityLitColor(k_suit_lighting, color, 2, k_down, light, k_zero)));
}

TEST(EntityLitColorTest, SuitSetNormalTowardTheLightIsLighterThanAway) {
    Dir const light{1, 0, 0};
    Rgb const color{0.5f, 0.5f, 0.5f};
    EXPECT_GT(sum(entityLitColor(k_suit_lighting, color, 2, light, light, k_zero)),
              sum(entityLitColor(k_suit_lighting, color, 2, Dir{-1, 0, 0}, light, k_zero)));
}

TEST(EntityLitColorTest, SuitSetIsMonotoneInLambert) {
    // Normals in the horizontal plane keep the hemispheric ambient fixed; the angle to a
    // horizontal light sweeps lambert from 1 down to 0 and below.
    Dir const light{1, 0, 0};
    Rgb const color{0.6f, 0.5f, 0.4f};
    float previous = 1e9f;
    for (int step = 0; step <= 18; ++step) {
        float const a = static_cast<float>(step) * 3.14159265f / 18.0f;
        Dir const n{std::cos(a), std::sin(a), 0};
        float const s = sum(entityLitColor(k_suit_lighting, color, 2, n, light, k_zero));
        EXPECT_LE(s, previous + k_tol) << step;
        previous = s;
    }
}

TEST(EntityLitColorTest, HighlightIsLargestWhenTheNormalBisectsLightAndView) {
    // Black colour: the result is the highlight alone.
    Rgb const black{0, 0, 0};
    Dir const light = normalized(1, 0, 1);
    Dir const view = normalized(-1, 0, 1);
    Dir const bisector = k_up;
    for (int tone : {0, 1}) {
        SCOPED_TRACE(tone);
        float const best = sum(entityLitColor(k_suit_lighting, black, tone, bisector, light, view));
        EXPECT_GT(best, 0.0f);
        for (Dir const& n : {light, view, normalized(0.2f, 0, 1), normalized(0, 0.3f, 1)}) {
            EXPECT_LT(sum(entityLitColor(k_suit_lighting, black, tone, n, light, view)), best);
        }
    }
}

TEST(EntityLitColorTest, NoHighlightForUndersuitAndEmissiveTones) {
    Rgb const black{0, 0, 0};
    Dir const light = normalized(1, 0, 1);
    Dir const view = normalized(-1, 0, 1);
    for (int tone : {2, 3}) {
        expectRgbNear(entityLitColor(k_suit_lighting, black, tone, k_up, light, view), black);
    }
}

TEST(EntityLitColorTest, NoHighlightForAZeroView) {
    Rgb const black{0, 0, 0};
    Dir const light = normalized(1, 0, 1);
    for (int tone = 0; tone < 4; ++tone) {
        expectRgbNear(entityLitColor(k_suit_lighting, black, tone, light, light, k_zero), black);
    }
}

TEST(EntityLitColorTest, NoHighlightWhenLightAndViewCancel) {
    Rgb const black{0, 0, 0};
    Dir const light = normalized(1, 0, 1);
    Dir const view{-light[0], -light[1], -light[2]};
    for (int tone = 0; tone < 4; ++tone) {
        Rgb const c = entityLitColor(k_suit_lighting, black, tone, light, light, view);
        expectRgbNear(c, black);
        for (float ch : c) EXPECT_FALSE(std::isnan(ch));
    }
}

TEST(EntityLitColorTest, NoChannelExceedsOne) {
    Rgb const white{1, 1, 1};
    Dir const light = normalized(0, 0, 1);
    for (EntityLighting const& set : {k_suit_lighting, k_flat_entity_lighting}) {
        for (int tone = 0; tone < 4; ++tone) {
            Rgb const c = entityLitColor(set, white, tone, light, light, light);
            for (float ch : c) EXPECT_LE(ch, 1.0f) << tone;
        }
    }
}

TEST(EntityLitColorTest, BoundaryNormalsGiveTheDocumentedAmbient) {
    // Light horizontal so up, down and a horizontal perpendicular normal all have lambert 0.
    Dir const light{1, 0, 0};
    Rgb const color{0.8f, 0.6f, 0.4f};
    EntityLighting s = k_suit_lighting;
    s.exposure = 1.0f;
    s.white = 0.0f;
    auto scaled = [&](float k) { return Rgb{color[0] * k, color[1] * k, color[2] * k}; };
    expectRgbNear(entityLitColor(s, color, 2, k_up, light, k_zero), scaled(s.ambient_sky));
    expectRgbNear(entityLitColor(s, color, 2, k_down, light, k_zero), scaled(s.ambient_ground));
    expectRgbNear(entityLitColor(s, color, 2, Dir{0, 1, 0}, light, k_zero),
                  scaled((s.ambient_ground + s.ambient_sky) * 0.5f));
    // Straight up under a light from straight above: full lambert on top of the sky ambient.
    expectRgbNear(entityLitColor(s, color, 2, k_up, k_up, k_zero),
                  scaled(s.ambient_sky + s.diffuse));
}

}  // namespace
}  // namespace unbound::render3d
