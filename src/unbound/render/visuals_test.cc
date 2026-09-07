#include "src/unbound/render/visuals.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <optional>

#include "src/unbound/world/game_mode.hpp"
#include "src/unbound/world/team_palette.hpp"

namespace unbound {
namespace {

bool sameColor(SDL_FColor a, SDL_FColor b) {
    return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

TEST(WeaponColorTest, MeleeIsWhite) {
    SDL_FColor const c = weaponColor(WeaponType::k_melee);
    EXPECT_EQ(c.r, 1.0f);
    EXPECT_EQ(c.g, 1.0f);
    EXPECT_EQ(c.b, 1.0f);
    EXPECT_EQ(c.a, 1.0f);
}

TEST(WeaponColorTest, EveryProjectileWeaponMatchesItsOwnProjectileColor) {
    for (std::size_t i = 0; i < k_weapon_type_count; ++i) {
        auto const type = static_cast<WeaponType>(i);
        WeaponSpec const& spec = weaponSpec(type);
        if (spec.pellets == 0) continue;
        if (spec.kind == ProjectileKind::k_test_ball) continue;
        EXPECT_TRUE(sameColor(weaponColor(type), colorForProjectileKind(spec.kind)))
            << "weapon index " << i;
    }
}

// weaponColor's own \detail: k_ball_launcher gets its OWN colour rather than sharing
// k_test_ball's (fallback red) colorForProjectileKind would otherwise give it -- PLAN-tutorial-map.
TEST(WeaponColorTest, BallLauncherHasItsOwnColourDistinctFromTheTestBallProjectileColour) {
    EXPECT_FALSE(sameColor(weaponColor(WeaponType::k_ball_launcher),
                           colorForProjectileKind(ProjectileKind::k_test_ball)));
    EXPECT_EQ(weaponColor(WeaponType::k_ball_launcher).a, 1.0f);
}

TEST(WeaponColorTest, ArmThrowEqualsTheGrenadeColor) {
    EXPECT_TRUE(sameColor(weaponColor(WeaponType::k_arm_throw),
                          colorForProjectileKind(ProjectileKind::k_grenade)));
}

// teamColor(t) is documented as teamHue(t) converted to SDL_FColor -- engaged for exactly the
// same team ids, with the same channels, opaque.
TEST(TeamColorTest, MatchesTeamHueForEveryTeamIdAcrossTheRangeIncludingSpectator) {
    for (std::uint8_t const team : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2},
                                    std::uint8_t{3}, std::uint8_t{4}, k_spectator_team}) {
        std::optional<TeamHue> const hue = teamHue(team);
        std::optional<SDL_FColor> const color = teamColor(team);
        ASSERT_EQ(hue.has_value(), color.has_value()) << "team " << static_cast<int>(team);
        if (!hue) continue;
        EXPECT_EQ(color->r, hue->r) << "team " << static_cast<int>(team);
        EXPECT_EQ(color->g, hue->g) << "team " << static_cast<int>(team);
        EXPECT_EQ(color->b, hue->b) << "team " << static_cast<int>(team);
        EXPECT_EQ(color->a, 1.0f) << "team " << static_cast<int>(team);
    }
}

// deployableColor: linear from k_deployable_full_color (fraction 1) to
// k_deployable_empty_color (fraction 0), clamped to [0, 1]. Exact colours are
// engineering choices (do not pin), but the endpoints/clamping/monotonicity
// ARE the documented contract.
TEST(DeployableColorTest, FractionOneIsTheFullColorFractionZeroIsTheEmptyColor) {
    EXPECT_TRUE(sameColor(deployableColor(1.0), k_deployable_full_color));
    EXPECT_TRUE(sameColor(deployableColor(0.0), k_deployable_empty_color));
}

TEST(DeployableColorTest, OutOfRangeFractionsClampToTheSameEndpoints) {
    EXPECT_TRUE(sameColor(deployableColor(1.5), k_deployable_full_color));
    EXPECT_TRUE(sameColor(deployableColor(-0.5), k_deployable_empty_color));
}

TEST(DeployableColorTest, IsAlwaysFullyOpaque) {
    EXPECT_EQ(deployableColor(0.0).a, 1.0f);
    EXPECT_EQ(deployableColor(0.5).a, 1.0f);
    EXPECT_EQ(deployableColor(1.0).a, 1.0f);
}

// A midpoint fraction lies strictly between the two endpoints on every
// channel that actually differs between them -- the interpolation is real,
// not a step function.
TEST(DeployableColorTest, MidFractionInterpolatesStrictlyBetweenTheEndpoints) {
    SDL_FColor const half = deployableColor(0.5);
    auto const between = [](float v, float a, float b) {
        return (v > std::min(a, b)) && (v < std::max(a, b));
    };
    EXPECT_TRUE(between(half.r, k_deployable_empty_color.r, k_deployable_full_color.r));
    EXPECT_TRUE(between(half.g, k_deployable_empty_color.g, k_deployable_full_color.g));
    EXPECT_TRUE(between(half.b, k_deployable_empty_color.b, k_deployable_full_color.b));
}

// --- Beam trails (isBeamTrailProjectile/trailHeadAlphaForProjectile/beamTrailAlpha):
// PLAN-protector-arm-mines-findings item 0, the railgun's near-hitscan slug drawn as one fading
// beam segment instead of the general per-kind streak of intermediate samples. ---

TEST(IsBeamTrailProjectileTest, TrueOnlyForTheRailSlug) {
    EXPECT_TRUE(isBeamTrailProjectile(ProjectileKind::k_rail_slug));
    EXPECT_FALSE(isBeamTrailProjectile(ProjectileKind::k_chaingun_round));
    EXPECT_FALSE(isBeamTrailProjectile(ProjectileKind::k_disc));
    EXPECT_FALSE(isBeamTrailProjectile(ProjectileKind::k_test_ball));
    EXPECT_FALSE(isBeamTrailProjectile(ProjectileKind::k_grenade));
    EXPECT_FALSE(isBeamTrailProjectile(ProjectileKind::k_mortar));
}

// "the railgun's own 1.5s fire_cooldown" -- the beam trail's fade window is exactly the railgun
// weapon's own cooldown, a relation off the weapon table rather than a re-pinned duration.
TEST(TrailWindowNsForProjectileTest, RailSlugWindowMatchesTheRailgunsOwnFireCooldown) {
    EXPECT_EQ(trailWindowNsForProjectile(ProjectileKind::k_rail_slug),
              toNanos(weaponSpec(WeaponType::k_railgun).fire_cooldown));
}

TEST(TrailHeadAlphaForProjectileTest, FullBrightForTheBeamTrailMutedStreakForEveryOtherKind) {
    EXPECT_EQ(trailHeadAlphaForProjectile(ProjectileKind::k_rail_slug), 1.0f);
    for (ProjectileKind const kind :
         {ProjectileKind::k_chaingun_round, ProjectileKind::k_disc, ProjectileKind::k_test_ball,
          ProjectileKind::k_grenade, ProjectileKind::k_mortar}) {
        EXPECT_EQ(trailHeadAlphaForProjectile(kind), k_trail_start_alpha) << static_cast<int>(kind);
    }
}

TEST(BeamTrailAlphaTest, IsZeroForEveryNonBeamKindRegardlessOfAge) {
    for (ProjectileKind const kind :
         {ProjectileKind::k_chaingun_round, ProjectileKind::k_disc, ProjectileKind::k_test_ball,
          ProjectileKind::k_grenade, ProjectileKind::k_mortar}) {
        EXPECT_EQ(beamTrailAlpha(kind, 0), 0.0f) << static_cast<int>(kind);
        EXPECT_EQ(beamTrailAlpha(kind, 1'000'000), 0.0f) << static_cast<int>(kind);
    }
}

TEST(BeamTrailAlphaTest, IsFullHeadBrightnessAtOrBeforeAgeZero) {
    float const head = trailHeadAlphaForProjectile(ProjectileKind::k_rail_slug);
    EXPECT_EQ(beamTrailAlpha(ProjectileKind::k_rail_slug, 0), head);
    EXPECT_EQ(beamTrailAlpha(ProjectileKind::k_rail_slug, -1), head);
}

TEST(BeamTrailAlphaTest, IsPositiveStrictlyBeforeTheWindowEndsAndZeroAtOrBeyondIt) {
    std::int64_t const window_ns = trailWindowNsForProjectile(ProjectileKind::k_rail_slug);
    ASSERT_GT(window_ns, 0);
    EXPECT_GT(beamTrailAlpha(ProjectileKind::k_rail_slug, window_ns / 2), 0.0f);
    // 1% short of the window -- comfortably distinguishable from the window itself once the
    // nanosecond-scale age/window ratio is narrowed to a `float` (the function's own
    // implementation), unlike an off-by-one-nanosecond probe at these magnitudes.
    EXPECT_GT(beamTrailAlpha(ProjectileKind::k_rail_slug, window_ns - window_ns / 100), 0.0f);
    EXPECT_EQ(beamTrailAlpha(ProjectileKind::k_rail_slug, window_ns), 0.0f);
    EXPECT_EQ(beamTrailAlpha(ProjectileKind::k_rail_slug, window_ns + 1), 0.0f);
}

// "linearly down to 0 at trailWindowNsForProjectile(kind)" -- the exact documented formula, off
// the header's own head-alpha/window functions rather than a re-derived or pinned number.
TEST(BeamTrailAlphaTest, DecaysLinearlyFromTheHeadAlphaToZeroOverTheWindow) {
    std::int64_t const window_ns = trailWindowNsForProjectile(ProjectileKind::k_rail_slug);
    float const head = trailHeadAlphaForProjectile(ProjectileKind::k_rail_slug);
    for (std::int64_t const age_ns : {window_ns / 4, window_ns / 2, window_ns * 3 / 4}) {
        float const expected =
            head * (1.0f - static_cast<float>(age_ns) / static_cast<float>(window_ns));
        EXPECT_NEAR(beamTrailAlpha(ProjectileKind::k_rail_slug, age_ns), expected, 1e-5f)
            << "age_ns=" << age_ns;
    }
}

TEST(TeamColorTest, SpawnZoneUnboundColorEqualsNoTeamHue) {
    EXPECT_EQ(k_spawn_zone_unbound_color.r, k_no_team_hue.r);
    EXPECT_EQ(k_spawn_zone_unbound_color.g, k_no_team_hue.g);
    EXPECT_EQ(k_spawn_zone_unbound_color.b, k_no_team_hue.b);
    EXPECT_EQ(k_spawn_zone_unbound_color.a, 1.0f);
}

}  // namespace
}  // namespace unbound
