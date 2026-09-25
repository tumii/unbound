#include "src/unbound/render/entity_visual_tuning.hpp"

#include <gtest/gtest.h>

#include <cstddef>

#include "unbound/common/weapon/projectile_type.hpp"

// PLAN-chaingun-tracer: k_bullet_light switches to the cone tracer with its own brighter head
// alpha and point-tail radius scale; every other kind keeps the general sphere-streak table. The
// exact chaingun head alpha (0.55f) is an engineering/look value the plan says not to pin -- these
// tests assert the relation to the shared table instead.

namespace unbound::render {
namespace {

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

// k_overcharge_shell_color's own comment (PLAN-overcharge-visuals fix round 1) names its rgb as
// render::k_overcharge_color's own (the single colour source, shared with the HUD overlay) and its
// alpha as the dedicated k_overcharge_outline_alpha -- deliberately NOT k_shield_shell_color's own
// alpha any more (fix round 1: at that alpha, EntityRenderer::addTranslucentCapsule's whole-face
// blend read as a muddy olive/brown over a coloured body). Asserted as relations, not either
// colour's own component literals.
TEST(OverchargeShellColorTest, RgbComesFromKOverchargeColorAndAlphaFromItsOwnOutlineConstant) {
    EXPECT_FLOAT_EQ(k_overcharge_shell_color.r, static_cast<float>(k_overcharge_color[0]) / 255.0f);
    EXPECT_FLOAT_EQ(k_overcharge_shell_color.g, static_cast<float>(k_overcharge_color[1]) / 255.0f);
    EXPECT_FLOAT_EQ(k_overcharge_shell_color.b, static_cast<float>(k_overcharge_color[2]) / 255.0f);
    EXPECT_FLOAT_EQ(k_overcharge_shell_color.a, k_overcharge_outline_alpha);
}

}  // namespace
}  // namespace unbound::render
