#include "src/unbound/render/entity_visual_tuning.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>

#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/overcharge_visual.hpp"
#include "src/unbound/render/visuals.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectile_type.hpp"
#include "unbound/modelling/suit/thruster.hpp"

// `k_bullet_light` switches to the cone tracer with its own brighter head alpha and point-tail
// radius scale; every other kind keeps the general sphere-streak table. The exact chaingun head
// alpha (0.55f) is an engineering/look value that is not pinned -- these tests assert the relation
// to the shared table instead.

namespace unbound::render {
namespace {

// The drawn flame cone is as long as the exhaust every layout check sweeps.
TEST(ThrusterFlameLengthTest, IsTheModellingFlameLength) {
    EXPECT_DOUBLE_EQ(k_thruster_flame_length_mm,
                     static_cast<double>(k_thruster_flame_length.numerical_value_in(mm)));
}

TEST(UsesConeTracerTest, TrueOnlyForChaingunRoundAcrossEveryKind) {
    for (std::size_t i = 0; i < toUnderlying(weapon::ProjectileType::k_count); ++i) {
        auto const kind = static_cast<weapon::ProjectileType>(i);
        EXPECT_EQ(usesConeTracer(kind), kind == weapon::ProjectileType::k_bullet_light)
            << "kind index " << i;
    }
}

TEST(TracerHeadAlphaForProjectileTest, ChaingunRoundIsBrighterThanTheGeneralStreakDefault) {
    EXPECT_GT(tracerHeadAlphaForProjectile(weapon::ProjectileType::k_bullet_light),
              k_tracer_head_alpha);
}

TEST(TracerHeadAlphaForProjectileTest, EveryOtherKindMatchesTheGeneralStreakDefault) {
    for (std::size_t i = 0; i < toUnderlying(weapon::ProjectileType::k_count); ++i) {
        auto const kind = static_cast<weapon::ProjectileType>(i);
        if (kind == weapon::ProjectileType::k_bullet_light) continue;
        EXPECT_EQ(tracerHeadAlphaForProjectile(kind), k_tracer_head_alpha) << "kind index " << i;
    }
}

// tracerTailRadiusScaleForProjectile's own \detail names 0.0 for the chaingun round explicitly ("a
// point: the cone tracer's own tail comes to a sharp end") -- this is buildTracerCones's own
// contiguous-cone contract (the tail end radius is 0 at the window edge), not an incidental
// engineering constant, so it is asserted directly rather than only as a relation.
TEST(TracerTailRadiusScaleForProjectileTest, ChaingunRoundTapersToAPoint) {
    EXPECT_EQ(tracerTailRadiusScaleForProjectile(weapon::ProjectileType::k_bullet_light), 0.0);
}

TEST(TracerTailRadiusScaleForProjectileTest, EveryOtherKindMatchesTheGeneralStreakDefault) {
    for (std::size_t i = 0; i < toUnderlying(weapon::ProjectileType::k_count); ++i) {
        auto const kind = static_cast<weapon::ProjectileType>(i);
        if (kind == weapon::ProjectileType::k_bullet_light) continue;
        EXPECT_EQ(tracerTailRadiusScaleForProjectile(kind), k_tracer_tail_radius_scale)
            << "kind index " << i;
    }
}

// k_overcharge_shell_color's own comment names its rgb as render::k_overcharge_color's own (the
// single colour source, shared with the HUD overlay) and its alpha as the dedicated
// k_overcharge_outline_alpha -- deliberately NOT k_shield_shell_color's own alpha (at that
// alpha, EntityRenderer::addTranslucentCapsule's whole-face blend read as a muddy olive/brown over
// a coloured body). Asserted as relations, not either colour's own component literals.
TEST(OverchargeShellColorTest, RgbComesFromKOverchargeColorAndAlphaFromItsOwnOutlineConstant) {
    EXPECT_FLOAT_EQ(k_overcharge_shell_color.r, toFloat(k_overcharge_color).r);
    EXPECT_FLOAT_EQ(k_overcharge_shell_color.g, toFloat(k_overcharge_color).g);
    EXPECT_FLOAT_EQ(k_overcharge_shell_color.b, toFloat(k_overcharge_color).b);
    EXPECT_FLOAT_EQ(k_overcharge_shell_color.a, k_overcharge_outline_alpha);
}

void expectColorEq(SDL_FColor expected, SDL_FColor actual, char const* what) {
    EXPECT_FLOAT_EQ(expected.r, actual.r) << what;
    EXPECT_FLOAT_EQ(expected.g, actual.g) << what;
    EXPECT_FLOAT_EQ(expected.b, actual.b) << what;
    EXPECT_FLOAT_EQ(expected.a, actual.a) << what;
}

// The dulled armour colour, the team plate colour and the three-colour palette, as relations to the
// named constants (no colour value pinned).

float maxChannel(SDL_FColor c) { return std::max({c.r, c.g, c.b}); }
float minChannel(SDL_FColor c) { return std::min({c.r, c.g, c.b}); }

TEST(DulledArmorColorTest, AGrayStaysGrayAtTheValueShareOfItsLevel) {
    for (float const level : {0.0F, 0.3F, 1.0F}) {
        SCOPED_TRACE(level);
        SDL_FColor const out = dulledArmorColor(SDL_FColor{level, level, level, 0.6F});
        auto const expected = static_cast<float>(level * k_armor_value);
        EXPECT_NEAR(out.r, expected, 1e-5F);
        EXPECT_NEAR(out.g, expected, 1e-5F);
        EXPECT_NEAR(out.b, expected, 1e-5F);
        EXPECT_FLOAT_EQ(out.a, 0.6F);
    }
}

TEST(DulledArmorColorTest, SaturationDropsByTheDocumentedShareAndNoChannelRises) {
    for (SDL_FColor const c :
         {SDL_FColor{1.0F, 0.0F, 0.0F, 1.0F}, SDL_FColor{0.2F, 0.9F, 0.4F, 0.5F},
          SDL_FColor{0.1F, 0.3F, 1.0F, 0.0F}}) {
        SDL_FColor const out = dulledArmorColor(c);
        EXPECT_NEAR(maxChannel(out) - minChannel(out),
                    (maxChannel(c) - minChannel(c)) * k_armor_saturation * k_armor_value, 1e-5);
        EXPECT_LT(maxChannel(out) - minChannel(out), maxChannel(c) - minChannel(c));
        for (float const ch : {out.r, out.g, out.b}) EXPECT_LE(ch, maxChannel(c) + 1e-6F);
        EXPECT_FLOAT_EQ(out.a, c.a);
    }
}

TEST(SuitArmorColorTest, OneTeamGivesOneColourWhateverThePlayersOwn) {
    SDL_FColor const red{0.9F, 0.1F, 0.1F, 1.0F};
    SDL_FColor const green{0.1F, 0.8F, 0.2F, 1.0F};
    expectColorEq(suitArmorColor(1, red), suitArmorColor(1, green), "team 1");
    SDL_FColor const t1 = suitArmorColor(1, red);
    SDL_FColor const t2 = suitArmorColor(2, red);
    EXPECT_FALSE(t1.r == t2.r && t1.g == t2.g && t1.b == t2.b);
    expectColorEq(dulledArmorColor(*teamColor(1)), t1, "team 1 hue dulled");
}

TEST(SuitArmorColorTest, TeamZeroDullsThePlayersOwnColour) {
    SDL_FColor const player{0.9F, 0.5F, 0.1F, 1.0F};
    expectColorEq(dulledArmorColor(player), suitArmorColor(0, player), "team 0");
}

TEST(SuitMeshPaletteTest, EachToneIsItsDocumentedColour) {
    SDL_FColor const armor{0.6F, 0.4F, 0.2F, 0.8F};
    SDL_FColor const identity{0.1F, 0.9F, 0.3F, 1.0F};
    SDL_FColor const effect{0.2F, 0.3F, 1.0F, 0.5F};
    std::array<SDL_FColor, 4> const p = suitMeshPalette(armor, identity, effect);
    expectColorEq(armor, p[static_cast<std::size_t>(render3d::MeshTone::k_primary)], "primary");
    expectColorEq(effect, p[static_cast<std::size_t>(render3d::MeshTone::k_secondary)],
                  "secondary");
    expectColorEq(identity, p[static_cast<std::size_t>(render3d::MeshTone::k_emissive)],
                  "emissive");
    SDL_FColor const under = p[static_cast<std::size_t>(render3d::MeshTone::k_undersuit)];
    EXPECT_NEAR(under.r, armor.r * k_undersuit_tone_scale, 1e-6);
    EXPECT_NEAR(under.g, armor.g * k_undersuit_tone_scale, 1e-6);
    EXPECT_NEAR(under.b, armor.b * k_undersuit_tone_scale, 1e-6);
    EXPECT_FLOAT_EQ(under.a, armor.a);
}

// The mid-detail mannequin palette, in MeshTone order.
TEST(MannequinPaletteTest, MapsTheTonesAsDocumented) {
    SDL_FColor const armor{0.6F, 0.3F, 0.2F, 0.8F};
    SDL_FColor const body{0.1F, 0.7F, 0.9F, 1.0F};
    std::array<SDL_FColor, 4> const p = mannequinPalette(armor, body);
    expectColorEq(armor, p[static_cast<std::size_t>(render3d::MeshTone::k_primary)], "primary");
    expectColorEq(body, p[static_cast<std::size_t>(render3d::MeshTone::k_secondary)], "secondary");
    expectColorEq(body, p[static_cast<std::size_t>(render3d::MeshTone::k_emissive)], "emissive");
    SDL_FColor const under = p[static_cast<std::size_t>(render3d::MeshTone::k_undersuit)];
    EXPECT_NEAR(under.r, armor.r * k_undersuit_tone_scale, 1e-6);
    EXPECT_NEAR(under.g, armor.g * k_undersuit_tone_scale, 1e-6);
    EXPECT_NEAR(under.b, armor.b * k_undersuit_tone_scale, 1e-6);
    EXPECT_FLOAT_EQ(under.a, armor.a);
}

TEST(MannequinPaletteTest, TheUndersuitIsTheSuitMeshPalettesUndersuit) {
    SDL_FColor const armor{0.25F, 0.5F, 0.75F, 0.5F};
    SDL_FColor const body{0.9F, 0.1F, 0.4F, 1.0F};
    SDL_FColor const effect{0.2F, 0.2F, 0.2F, 1.0F};
    auto const under = static_cast<std::size_t>(render3d::MeshTone::k_undersuit);
    expectColorEq(suitMeshPalette(armor, body, effect)[under], mannequinPalette(armor, body)[under],
                  "undersuit");
}

}  // namespace
// ISSUE 26-10-05-05 Mannequin and compact-pod body test/doc nits
TEST(EyeOrbColorTest, ScalesRgbByTheCoreShadeAndKeepsAlpha) {
    SDL_FColor const body{0.9f, 0.4f, 0.1f, 0.75f};
    SDL_FColor const eye = eyeOrbColor(body);
    EXPECT_FLOAT_EQ(eye.r, static_cast<float>(body.r * k_eye_orb_core_shade));
    EXPECT_FLOAT_EQ(eye.g, static_cast<float>(body.g * k_eye_orb_core_shade));
    EXPECT_FLOAT_EQ(eye.b, static_cast<float>(body.b * k_eye_orb_core_shade));
    EXPECT_FLOAT_EQ(eye.a, body.a);
}

TEST(EyeOrbColorTest, IsDarkerThanThePlayerColourAndKeepsItsHueOrder) {
    SDL_FColor const body{0.2f, 1.0f, 0.6f, 1.0f};
    SDL_FColor const eye = eyeOrbColor(body);
    EXPECT_LT(eye.r, body.r);
    EXPECT_LT(eye.g, body.g);
    EXPECT_LT(eye.b, body.b);
    EXPECT_GT(eye.g, eye.b);
    EXPECT_GT(eye.b, eye.r);
}

TEST(EyeOrbColorTest, BlackStaysBlack) {
    SDL_FColor const eye = eyeOrbColor(SDL_FColor{0.0f, 0.0f, 0.0f, 1.0f});
    EXPECT_FLOAT_EQ(eye.r, 0.0f);
    EXPECT_FLOAT_EQ(eye.g, 0.0f);
    EXPECT_FLOAT_EQ(eye.b, 0.0f);
    EXPECT_FLOAT_EQ(eye.a, 1.0f);
}

}  // namespace unbound::render
