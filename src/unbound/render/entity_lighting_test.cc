/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/entity_lighting.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>

#include "src/unbound/render/entity_shader_uniforms.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/color.hpp"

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

// softCapScale (render/entity_lighting.hpp): classes of `peak` against `white`, and the relations.
constexpr float k_white = 2.0f;  // any white > 1 (the regime with the floor); not a tuning value

TEST(SoftCapScaleTest, ZeroPeakGivesOne) {
    for (float const w : {0.5f, 1.0f, k_white}) EXPECT_NEAR(softCapScale(0.0f, w), 1.0f, k_tol);
}

TEST(SoftCapScaleTest, PeakBelowWhiteIsDimmedButNotBelowTheFloor) {
    for (float const p : {0.1f, 0.5f, 1.0f, 1.9f}) {
        float const s = softCapScale(p, k_white);
        EXPECT_GT(s, 1.0f / (k_white * k_white)) << p;
        EXPECT_LT(s, 1.0f) << p;
        EXPECT_LT(p * s, p) << p;
    }
}

TEST(SoftCapScaleTest, PeakAtWhiteMapsToOne) {
    for (float const w : {0.5f, 1.0f, k_white, 4.0f}) {
        EXPECT_NEAR(w * softCapScale(w, w), 1.0f, k_tol) << w;
    }
}

TEST(SoftCapScaleTest, PeakAboveWhiteMapsAboveOne) {
    for (float const p : {2.1f, 3.0f, 10.0f}) EXPECT_GT(p * softCapScale(p, k_white), 1.0f) << p;
}

TEST(SoftCapScaleTest, ScaleFallsAndCappedPeakRisesWithPeak) {
    float prev_s = softCapScale(0.0f, k_white);
    float prev_out = 0.0f;
    for (float p = 0.25f; p <= 6.0f; p += 0.25f) {
        float const s = softCapScale(p, k_white);
        EXPECT_LT(s, prev_s) << p;
        EXPECT_GT(p * s, prev_out) << p;
        prev_s = s;
        prev_out = p * s;
    }
}

TEST(SoftCapScaleTest, WhiteOneGivesOneForEveryPeak) {
    for (float const p : {0.0f, 0.3f, 1.0f, 5.0f}) EXPECT_NEAR(softCapScale(p, 1.0f), 1.0f, k_tol);
}

TEST(SoftCapScaleTest, WhiteBelowOneRisesAboveOne) {
    for (float const w : {0.5f, 0.8f}) {
        for (float const p : {0.3f, 1.0f, 5.0f})
            EXPECT_GT(softCapScale(p, w), 1.0f) << w << " " << p;
    }
}

TEST(SoftCapScaleTest, CappedPeakRisesWithPeakForEveryWhite) {
    for (float const w : {0.5f, 1.0f, 3.0f}) {
        float prev = 0.0f;
        for (float p = 0.25f; p <= 6.0f; p += 0.25f) {
            float const out = p * softCapScale(p, w);
            EXPECT_GT(out, prev) << w << " " << p;
            prev = out;
        }
    }
}

// entityLitColor with exposure and the soft cap.
Rgb times(Rgb const& c, float k) { return {c[0] * k, c[1] * k, c[2] * k}; }
float peakOf(Rgb const& c) { return std::fmax(c[0], std::fmax(c[1], c[2])); }

EntityLighting withExposure(float exposure, float white) {
    EntityLighting l = k_suit_lighting;
    l.exposure = exposure;
    l.white = white;
    return l;
}

float ambientOf(EntityLighting const& l, Dir const& n) {
    return l.ambient_ground + (l.ambient_sky - l.ambient_ground) * (n[2] * 0.5f + 0.5f);
}

TEST(EntityLitColorTest, ExposureOneWithoutCapIsTheUncappedFormula) {
    EntityLighting const l = withExposure(1.0f, 0.0f);
    Dir const light = normalized(0.3f, -0.4f, 0.8f);
    Rgb const color{0.8f, 0.4f, 0.1f};
    for (Dir const& n : {light, k_up, k_down, normalized(0.4f, 0.3f, 0.0f)}) {
        expectRgbNear(entityLitColor(l, color, 2, n, light, k_zero),
                      times(color, ambientOf(l, n) + l.diffuse * lambertOf(n, light)));
    }
}

TEST(EntityLitColorTest, ExposureWithoutCapEqualsUnitExposureOfTheScaledColour) {
    Dir const light = normalized(0.3f, -0.4f, 0.8f);
    Rgb const color{0.3f, 0.2f, 0.1f};
    for (float const e : {0.5f, 1.5f, 2.0f}) {
        for (float const white : {0.0f, -1.0f}) {
            for (Dir const& n : {light, k_up, k_down}) {
                expectRgbNear(
                    entityLitColor(withExposure(e, white), color, 2, n, light, k_zero),
                    entityLitColor(withExposure(1.0f, 0.0f), times(color, e), 2, n, light, k_zero));
            }
        }
    }
}

TEST(EntityLitColorTest, CapKeepsTheChannelRatios) {
    Dir const light = normalized(0.3f, -0.4f, 0.8f);
    Rgb const color{0.8f, 0.4f, 0.1f};
    // Exposures within the budget, so the final min(., 1) clips no channel.
    for (float const e : {1.0f, 1.5f, 2.0f}) {
        for (Dir const& n : {light, k_up, k_down}) {
            Rgb const out = entityLitColor(withExposure(e, 2.0f), color, 2, n, light, k_zero);
            ASSERT_GT(out[0], 0.0f);
            EXPECT_NEAR(out[1] / out[0], color[1] / color[0], 1e-4f) << e;
            EXPECT_NEAR(out[2] / out[0], color[2] / color[0], 1e-4f) << e;
        }
    }
}

TEST(EntityLitColorTest, CappedResultGrowsWithColourLambertAndExposure) {
    Dir const light = normalized(0.3f, -0.4f, 0.8f);
    Rgb const color{0.3f, 0.2f, 0.1f};
    EntityLighting const l = withExposure(2.0f, 2.0f);
    EXPECT_GE(sum(entityLitColor(l, times(color, 2.0f), 2, light, light, k_zero)),
              sum(entityLitColor(l, color, 2, light, light, k_zero)));
    // Same height (z), so equal ambient; only the lambert term differs.
    Dir const away = normalized(-0.3f, 0.4f, 0.8f);
    Dir const side = normalized(0.4f, 0.3f, 0.8f);
    float const s_away = sum(entityLitColor(l, color, 2, away, light, k_zero));
    float const s_side = sum(entityLitColor(l, color, 2, side, light, k_zero));
    float const s_toward = sum(entityLitColor(l, color, 2, light, light, k_zero));
    EXPECT_GE(s_side, s_away);
    EXPECT_GE(s_toward, s_side);
    float prev = 0.0f;
    for (float const e : {0.5f, 1.0f, 2.0f, 4.0f}) {
        float const s = sum(entityLitColor(withExposure(e, 2.0f), color, 2, light, light, k_zero));
        EXPECT_GE(s, prev) << e;
        prev = s;
    }
}

TEST(EntityLitColorTest, BlackStaysBlackUnderTheCap) {
    Dir const light = normalized(0.3f, -0.4f, 0.8f);
    for (Dir const& n : {light, k_up, k_down}) {
        expectRgbNear(entityLitColor(withExposure(2.0f, 2.0f), {0, 0, 0}, 2, n, light, k_zero),
                      {0, 0, 0});
    }
}

TEST(EntityLitColorTest, CapWithinBudgetKeepsEveryChannelAtMostOne) {
    Dir const light = normalized(0.3f, -0.4f, 0.8f);
    EntityLighting const& l = k_suit_lighting;
    ASSERT_LE(l.exposure * (l.ambient_sky + l.diffuse), l.white);
    Dir const normals[] = {k_up, k_down, light, Dir{-light[0], -light[1], -light[2]}};
    Rgb const colors[] = {{1, 1, 1}, {1, 0, 0}, {0.5f, 0.9f, 0.2f}, {0.2f, 0.2f, 0.3f}};
    for (Dir const& n : normals) {
        for (Rgb const& c : colors) {
            for (int const tone : {2, 3}) {  // the tones without a highlight
                Rgb const out = entityLitColor(l, c, tone, n, light, normalized(1, 1, 1));
                for (int i = 0; i < 3; ++i) EXPECT_LE(out[i], 1.0f + k_tol) << i;
            }
        }
    }
}

TEST(EntityLitColorTest, WhiteColourAtTheWhitePointDrawsAtOne) {
    // Light horizontal, normal in the light's vertical plane at tilt t; bisect for the t where
    // (ambient + diffuse * lambert) * exposure == white.
    Dir const light{1, 0, 0};
    EntityLighting const l = withExposure(2.0f, 1.5f);
    auto normal_at = [](float t) { return Dir{std::cos(t), 0.0f, std::sin(t)}; };
    auto lit = [&](float t) {
        Dir const n = normal_at(t);
        return (ambientOf(l, n) + l.diffuse * lambertOf(n, light)) * l.exposure;
    };
    float lo = -1.5f;
    float hi = 0.0f;
    ASSERT_LT(lit(lo), l.white);
    ASSERT_GT(lit(hi), l.white);
    for (int i = 0; i < 60; ++i) {
        float const mid = 0.5f * (lo + hi);
        (lit(mid) < l.white ? lo : hi) = mid;
    }
    EXPECT_NEAR(peakOf(entityLitColor(l, {1, 1, 1}, 2, normal_at(lo), light, k_zero)), 1.0f, 1e-4f);
}

TEST(EntityLitColorTest, HighlightIsAddedAfterTheCap) {
    Dir const light = normalized(0.3f, -0.4f, 0.8f);
    Dir const view = normalized(-0.3f, 0.4f, 0.8f);
    Dir const half = normalized(light[0] + view[0], light[1] + view[1], light[2] + view[2]);
    EntityLighting const capped = withExposure(2.0f, 2.0f);
    for (int const tone : {0, 1}) {
        Rgb const out = entityLitColor(capped, {0, 0, 0}, tone, half, light, view);
        float const h = std::fmin(capped.tone_specular[tone], 1.0f);
        ASSERT_GT(h, 0.0f) << tone;
        expectRgbNear(out, {h, h, h});
    }
}

// k_suit_lighting's exposure relations (entity_shader_uniforms.hpp), never its literals.
static_assert(k_suit_lighting.exposure > 1.0f);
static_assert(k_suit_lighting.white > 0.0f);
static_assert(k_suit_lighting.exposure * (k_suit_lighting.ambient_sky + k_suit_lighting.diffuse) <=
              k_suit_lighting.white);
// The flat and unlit sets: no exposure gain, no soft cap.
static_assert(k_flat_entity_lighting.exposure == 1.0f && k_flat_entity_lighting.white <= 0.0f);
static_assert(k_unlit_entity_lighting.exposure == 1.0f && k_unlit_entity_lighting.white <= 0.0f);

Rgb primaryOf(std::uint8_t team) {
    Color const c = canonicalTeamColors(team).team;
    return {c.r / 255.0f, c.g / 255.0f, c.b / 255.0f};
}

TEST(SuitLightingTest, CoreAndDeepPrimariesKeepAtLeastHalfOnAVerticalFaceTurnedAway) {
    // Any key light with a horizontal component: the face turned away has lambert 0.
    for (Dir const& light : {normalized(0.3f, -0.4f, 0.8f), normalized(1.0f, 0.0f, 0.2f)}) {
        Dir const away = normalized(-light[0], -light[1], 0.0f);
        for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
            Rgb const c = primaryOf(team);
            ASSERT_GE(peakOf(c), 0.25f) << int(team);
            ASSERT_LE(peakOf(c), 1.0f / 3.0f) << int(team);
            Rgb const out = entityLitColor(k_suit_lighting, c, 2, away, light, k_zero);
            for (int i = 0; i < 3; ++i) EXPECT_GE(out[i], 0.5f * c[i]) << int(team) << " " << i;
        }
    }
}

TEST(SuitLightingTest, CoreAndDeepPrimariesDrawAtOneToOnePointTwoAtLambertPointSixFive) {
    // A vertical face (normal.z == 0) and a unit light with dot(normal, light) == 0.65.
    Dir const normal{1, 0, 0};
    Dir const light{0.65f, 0.0f, std::sqrt(1.0f - 0.65f * 0.65f)};
    ASSERT_NEAR(lambertOf(normal, light), 0.65f, k_tol);
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        Rgb const c = primaryOf(team);
        Rgb const out = entityLitColor(k_suit_lighting, c, 2, normal, light, k_zero);
        for (int i = 0; i < 3; ++i) {
            EXPECT_GE(out[i], 1.0f * c[i]) << int(team) << " " << i;
            EXPECT_LE(out[i], 1.2f * c[i]) << int(team) << " " << i;
        }
    }
}

TEST(SuitLightingTest, MercPrimaryStaysBelowOneOnAFaceStraightUp) {
    Rgb const c = primaryOf(0);
    for (Dir const& light : {normalized(0.3f, -0.4f, 0.8f), k_up}) {
        Rgb const out = entityLitColor(k_suit_lighting, c, 2, k_up, light, k_zero);
        for (int i = 0; i < 3; ++i) EXPECT_LT(out[i], 1.0f) << i;
    }
}

// --- entityLitColor with a scene key and ambient (eight-argument overload) --------

constexpr Rgb k_unit_rgb{1, 1, 1};

Rgb lit8(EntityLighting const& l, Rgb const& color, int tone, Dir const& n, Dir const& light,
         Dir const& view, Rgb const& key, Rgb const& ambient) {
    return entityLitColor(l, color, tone, n, light, view, key, ambient);
}

TEST(SceneLitColorTest, NotSceneLitIgnoresTheSceneColours) {
    Dir const light = normalized(0.3f, -0.4f, 0.8f);
    Dir const normals[] = {light, normalized(0.4f, 0.3f, 0.0f), k_down};
    Rgb const colours[] = {{0.9f, 0.3f, 0.5f}, {0, 0, 0}, {2.5f, 1.4f, 3.0f}};
    Rgb const color{0.7f, 0.4f, 0.2f};
    Dir const view = normalized(1, 1, 1);
    for (EntityLighting const& l : {k_flat_entity_lighting, k_unlit_entity_lighting}) {
        ASSERT_FALSE(l.scene_lit);
        for (Dir const& n : normals)
            for (int tone = 0; tone < 4; ++tone)
                for (Rgb const& key : colours)
                    for (Rgb const& amb : colours)
                        expectRgbNear(lit8(l, color, tone, n, light, view, key, amb),
                                      entityLitColor(l, color, tone, n, light, view));
    }
}

TEST(SceneLitColorTest, WhiteSceneColoursEqualTheSixArgumentResult) {
    Dir const light = normalized(0.3f, -0.4f, 0.8f);
    Dir const normals[] = {
        light,  normalized(0.4f, 0.3f, 0.0f), normalized(-0.3f, 0.4f, -0.8f), k_up,
        k_down, normalized(0.5f, -0.2f, 0.9f)};
    Dir const views[] = {k_zero, normalized(1, 1, 1), light, normalized(0, -1, 0.2f)};
    Rgb const color{0.7f, 0.4f, 0.2f};
    for (EntityLighting const& l : {k_suit_lighting, k_lit_entity_lighting}) {
        ASSERT_TRUE(l.scene_lit);
        for (Dir const& n : normals)
            for (Dir const& v : views)
                for (int tone = 0; tone < 4; ++tone)
                    expectRgbNear(lit8(l, color, tone, n, light, v, k_unit_rgb, k_unit_rgb),
                                  entityLitColor(l, color, tone, n, light, v));
    }
}

TEST(SceneLitColorTest, LitSetWithoutHighlightIsColourTimesScaledFlatWeights) {
    Dir const light = normalized(0.3f, -0.4f, 0.8f);
    Dir const normals[] = {light, normalized(0.4f, 0.3f, 0.0f), k_up, k_down};
    Rgb const color{0.8f, 0.5f, 0.3f};
    Rgb const key{0.9f, 0.6f, 0.3f};
    Rgb const amb{0.4f, 0.7f, 1.1f};
    for (Dir const& n : normals) {
        float const lam = lambertOf(n, light);
        Rgb const got =
            lit8(k_lit_entity_lighting, color, 0, n, light, normalized(1, 1, 1), key, amb);
        for (int c = 0; c < 3; ++c) {
            float const want = color[c] * (0.65f * amb[c] + 0.35f * lam * key[c]);
            ASSERT_LE(want, 1.0f);
            EXPECT_NEAR(got[c], want, k_tol) << c;
        }
    }
}

TEST(SceneLitColorTest, BlackKeyMakesFacingAndAwayEqualAndRemovesTheHighlight) {
    // A horizontal light, so the facing and the away normal see the same sky/ground ambient.
    Dir const light = normalized(0.6f, -0.8f, 0.0f);
    Dir const away{-light[0], -light[1], -light[2]};
    Dir const view = light;  // the highlight peaks with the normal along light and view
    Rgb const color{0.6f, 0.5f, 0.4f};
    Rgb const amb{0.7f, 0.8f, 0.9f};
    Rgb const black{0, 0, 0};
    ASSERT_GT(k_suit_lighting.tone_specular[0], 0.0f);
    for (EntityLighting const& l : {k_suit_lighting, k_lit_entity_lighting}) {
        expectRgbNear(lit8(l, color, 0, light, light, k_zero, black, amb),
                      lit8(l, color, 0, away, light, k_zero, black, amb));
    }
    // no highlight: a black colour stays black on the highlighted tone at the highlight's peak
    expectRgbNear(lit8(k_suit_lighting, black, 0, light, light, view, black, amb), black);
}

TEST(SceneLitColorTest, BlackAmbientLeavesAFaceTurnedAwayBlack) {
    Dir const light = normalized(0.3f, -0.4f, 0.8f);
    Dir const away{-light[0], -light[1], -light[2]};
    Rgb const color{0.6f, 0.5f, 0.4f};
    for (EntityLighting const& l : {k_suit_lighting, k_lit_entity_lighting})
        for (Dir const& v : {k_zero, normalized(1, 1, 1)})
            expectRgbNear(lit8(l, color, 0, away, light, v, Rgb{0.9f, 0.8f, 1.2f}, Rgb{0, 0, 0}),
                          Rgb{0, 0, 0});
}

TEST(SceneLitColorTest, AColouredKeyTintsTheHighlight) {
    Dir const light = normalized(0.3f, -0.4f, 0.8f);
    Rgb const key{0.6f, 0.3f, 0.15f};
    Rgb const got =
        lit8(k_suit_lighting, Rgb{0, 0, 0}, 0, light, light, light, key, Rgb{0.5f, 0.5f, 0.5f});
    ASSERT_GT(got[0], 0.0f);
    ASSERT_LT(got[0], 1.0f);
    EXPECT_NEAR(got[1] / got[0], key[1] / key[0], 1e-4f);
    EXPECT_NEAR(got[2] / got[0], key[2] / key[0], 1e-4f);
}

TEST(SceneLitColorTest, ScalingKeyOrAmbientUpNeverLowersAChannel) {
    Dir const light = normalized(0.3f, -0.4f, 0.8f);
    Dir const normals[] = {light, normalized(0.4f, 0.3f, 0.0f), k_up, k_down};
    Rgb const color{0.7f, 0.4f, 0.2f};
    Rgb const base{0.5f, 0.7f, 0.9f};
    float const scales[] = {0.0f, 0.5f, 1.0f, 1.5f, 3.0f, 8.0f};
    for (EntityLighting const& l : {k_suit_lighting, k_lit_entity_lighting})
        for (Dir const& n : normals)
            for (int tone = 0; tone < 4; ++tone) {
                Rgb prev_k{-1, -1, -1};
                Rgb prev_a{-1, -1, -1};
                for (float const s : scales) {
                    Rgb const sc{base[0] * s, base[1] * s, base[2] * s};
                    Rgb const by_k = lit8(l, color, tone, n, light, normalized(1, 1, 1), sc, base);
                    Rgb const by_a = lit8(l, color, tone, n, light, normalized(1, 1, 1), base, sc);
                    for (int c = 0; c < 3; ++c) {
                        EXPECT_GE(by_k[c], prev_k[c] - k_tol) << s << " " << c;
                        EXPECT_GE(by_a[c], prev_a[c] - k_tol) << s << " " << c;
                    }
                    prev_k = by_k;
                    prev_a = by_a;
                }
            }
}

TEST(SceneLitColorTest, BrightSceneColoursKeepEveryChannelAtMostOne) {
    Dir const light = normalized(0.3f, -0.4f, 0.8f);
    Rgb const bright{6.0f, 4.0f, 9.0f};
    for (Dir const& n : {light, k_up, normalized(0.4f, 0.3f, 0.0f)})
        for (int tone = 0; tone < 4; ++tone)
            for (Rgb const& color : {k_unit_rgb, Rgb{0.9f, 0.2f, 0.6f}}) {
                Rgb const got = lit8(k_suit_lighting, color, tone, n, light, light, bright, bright);
                for (int c = 0; c < 3; ++c) EXPECT_LE(got[c], 1.0f) << tone << " " << c;
            }
}

}  // namespace
}  // namespace unbound::render3d
