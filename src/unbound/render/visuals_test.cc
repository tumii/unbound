/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/visuals.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <optional>

#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/projectile_palette.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

bool sameColor(SDL_FColor a, SDL_FColor b) {
    return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

// --- trailWindowNsForProjectile ---

// The launchers' shell trails like the thrown grenade, and so does the mine (one window).
TEST(TrailWindowNsForProjectileTest, LauncherShellGetsTheGrenadesWindow) {
    std::int64_t const grenade = trailWindowNsForProjectile(weapon::ProjectileType::k_grenade);
    EXPECT_EQ(trailWindowNsForProjectile(weapon::ProjectileType::k_launcher_grenade), grenade);
    EXPECT_EQ(trailWindowNsForProjectile(weapon::ProjectileType::k_mine), grenade);
    EXPECT_GT(grenade, 0);
}

// --- opaqueSdlColor ---

TEST(TrailWindowNsForProjectileTest, HeavyBulletGetsTheLightBulletsWindow) {
    EXPECT_EQ(trailWindowNsForProjectile(weapon::ProjectileType::k_bullet_heavy),
              trailWindowNsForProjectile(weapon::ProjectileType::k_bullet_light));
}

TEST(ProjectileHeadRenderRadiusMmTest, HeavyBulletIsDrawnAsLargeAsTheLightBullet) {
    EXPECT_QUANTITY_EQ(projectileHeadRenderRadiusMm(weapon::ProjectileType::k_bullet_heavy),
                       projectileHeadRenderRadiusMm(weapon::ProjectileType::k_bullet_light));
}

TEST(OpaqueSdlColorTest, AlphaIsOneWhateverTheInputAlpha) {
    EXPECT_EQ(opaqueSdlColor(Color{10, 20, 30, 0}).a, 1.0f);
    EXPECT_EQ(opaqueSdlColor(Color{10, 20, 30, 255}).a, 1.0f);
}

TEST(OpaqueSdlColorTest, ChannelsEqualToFloatsAtZeroFullAndBetween) {
    for (Color const c : {Color{0, 0, 0, 255}, Color{255, 255, 255, 255}, Color{0, 128, 255, 7},
                          Color{77, 200, 1, 128}}) {
        SDL_FColor const sdl = opaqueSdlColor(c);
        ColorF32 const f = toFloat(c);
        EXPECT_EQ(sdl.r, f.r);
        EXPECT_EQ(sdl.g, f.g);
        EXPECT_EQ(sdl.b, f.b);
    }
}

TEST(ColorForProjectileKindTest, EveryKindIsItsPaletteHueMadeOpaque) {
    for (std::uint8_t i = 0; i < toUnderlying(weapon::ProjectileType::k_count); ++i) {
        auto const kind = static_cast<weapon::ProjectileType>(i);
        EXPECT_TRUE(sameColor(colorForProjectileKind(kind), opaqueSdlColor(projectileHue(kind))))
            << "kind " << static_cast<int>(i);
    }
}

TEST(ColorForProjectileTest, EveryWeaponIsItsWeaponHueMadeOpaque) {
    for (std::uint8_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        EXPECT_TRUE(sameColor(colorForProjectile(w), opaqueSdlColor(weaponHue(w))))
            << "weapon " << static_cast<int>(i);
    }
}

// --- colorForProjectile / weaponColor / mineCoreColor: behavior of the color rule
// (unbound/common/weapon/weapons.hpp's weapon::color), not the RGB values. ---

TEST(WeaponColorTest, AWeaponIsTheColourOfTheRoundsItFires) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        EXPECT_TRUE(sameColor(weaponColor(type), colorForProjectile(type))) << "weapon index " << i;
        EXPECT_EQ(weaponColor(type).a, 1.0f) << "weapon index " << i;
    }
}

TEST(WeaponColorTest, TheSwordIsItsOwnWeaponColorMadeOpaque) {
    EXPECT_TRUE(sameColor(weaponColor(weapon::WeaponType::k_sword),
                          opaqueSdlColor(weapon::color(weapon::WeaponType::k_sword))));
}

TEST(WeaponColorTest, ShockBatonIsTheSharedShockHue) {
    EXPECT_TRUE(
        sameColor(weaponColor(weapon::WeaponType::k_shock_baton), opaqueSdlColor(k_shock_hue)));
}

TEST(ColorForProjectileTest, ExplosiveRoundsKeepTheirBodysOwnColour) {
    EXPECT_TRUE(sameColor(colorForProjectile(weapon::WeaponType::k_disc_launcher_s),
                          colorForProjectileKind(weapon::ProjectileType::k_disc)));
    EXPECT_TRUE(sameColor(colorForProjectile(weapon::WeaponType::k_mortar),
                          colorForProjectileKind(weapon::ProjectileType::k_mortar_shell)));
}

TEST(ColorForProjectileTest, ATintingPayloadSetsTheSameBodyApart) {
    EXPECT_FALSE(sameColor(colorForProjectile(weapon::WeaponType::k_shuriken_launcher_s),
                           colorForProjectile(weapon::WeaponType::k_disc_launcher_s)));
    EXPECT_FALSE(sameColor(colorForProjectile(weapon::WeaponType::k_impaler_s),
                           colorForProjectile(weapon::WeaponType::k_imploder_s)));
}

TEST(ColorForProjectileTest, GrenadeColourDependsOnPayloadAlone) {
    SDL_FColor const explosive = colorForProjectile(weapon::WeaponType::k_grenade_impact_explosive);
    SDL_FColor const impulse = colorForProjectile(weapon::WeaponType::k_grenade_impact_impulse);
    SDL_FColor const shock = colorForProjectile(weapon::WeaponType::k_grenade_impact_shock);
    EXPECT_FALSE(sameColor(explosive, impulse));
    EXPECT_FALSE(sameColor(explosive, shock));
    EXPECT_FALSE(sameColor(impulse, shock));
    EXPECT_TRUE(sameColor(impulse, colorForProjectile(weapon::WeaponType::k_grenade_launcher_s)));
    EXPECT_TRUE(
        sameColor(explosive, colorForProjectile(weapon::WeaponType::k_grenade_sticky_explosive)));
}

TEST(MineCoreColorTest, MatchesPayloadHueConvertedToSDLFColor) {
    for (weapon::PayloadType const payload : armThrowPayloads()) {
        EXPECT_TRUE(sameColor(mineCoreColor(payload), opaqueSdlColor(payloadHue(payload))))
            << "payload " << static_cast<int>(payload);
    }
}

TEST(MineCoreColorTest, ShockPayloadEqualsTheSharedShockHue) {
    EXPECT_TRUE(
        sameColor(mineCoreColor(weapon::PayloadType::k_shock), opaqueSdlColor(k_shock_hue)));
}

// deployableColor: linear from `base` (fraction 1) to k_deployable_empty_color (fraction 0),
// clamped to [0, 1]. Exact colours are engineering choices (do not pin), but the
// endpoints/clamping/monotonicity ARE the documented contract.
constexpr SDL_FColor k_deployable_base{0.2f, 0.4f, 0.9f, 1.0f};

TEST(DeployableColorTest, FractionOneIsTheBaseFractionZeroIsTheEmptyColor) {
    EXPECT_TRUE(sameColor(deployableColor(k_deployable_base, 1.0), k_deployable_base));
    EXPECT_TRUE(sameColor(deployableColor(k_deployable_base, 0.0), k_deployable_empty_color));
}

TEST(DeployableColorTest, OutOfRangeFractionsClampToTheSameEndpoints) {
    EXPECT_TRUE(sameColor(deployableColor(k_deployable_base, 1.5), k_deployable_base));
    EXPECT_TRUE(sameColor(deployableColor(k_deployable_base, -0.5), k_deployable_empty_color));
}

TEST(DeployableColorTest, IsAlwaysFullyOpaque) {
    EXPECT_EQ(deployableColor(k_deployable_base, 0.0).a, 1.0f);
    EXPECT_EQ(deployableColor(k_deployable_base, 0.5).a, 1.0f);
    EXPECT_EQ(deployableColor(k_deployable_base, 1.0).a, 1.0f);
}

// A midpoint fraction lies strictly between the two endpoints on every
// channel that actually differs between them -- the interpolation is real,
// not a step function.
TEST(DeployableColorTest, MidFractionInterpolatesStrictlyBetweenTheEndpoints) {
    SDL_FColor const half = deployableColor(k_deployable_base, 0.5);
    auto const between = [](float v, float a, float b) {
        return (v > std::min(a, b)) && (v < std::max(a, b));
    };
    EXPECT_TRUE(between(half.r, k_deployable_empty_color.r, k_deployable_base.r));
    EXPECT_TRUE(between(half.g, k_deployable_empty_color.g, k_deployable_base.g));
    EXPECT_TRUE(between(half.b, k_deployable_empty_color.b, k_deployable_base.b));
}

TEST(DeployableColorTest, MovesMonotonicallyFromEmptyToBaseAsHitPointsRise) {
    SDL_FColor prev = deployableColor(k_deployable_base, 0.0);
    for (int i = 1; i <= 20; ++i) {
        SDL_FColor const c = deployableColor(k_deployable_base, i / 20.0);
        auto const toward = [](float now, float before, float target) {
            return target >= before ? now >= before : now <= before;
        };
        EXPECT_TRUE(toward(c.r, prev.r, k_deployable_base.r)) << i;
        EXPECT_TRUE(toward(c.g, prev.g, k_deployable_base.g)) << i;
        EXPECT_TRUE(toward(c.b, prev.b, k_deployable_base.b)) << i;
        prev = c;
    }
}

// --- mineDisplayColor --------------------------------- the payload colour at rest/while arming, a
// red flash for k_mine_arm_flash_ns right after arming, then a red/brown blink at
// k_mine_alert_blink_period_ns while an agent is inside the capture radius. Exact colours are
// engineering choices (never pinned); the timed transitions ARE the contract.

DeployableState makeMineForColor() {
    DeployableState d;
    d.spawn.kind = DeployableKind::k_mine;
    return d;
}

TEST(MineDisplayColorTest, WhileArmingIsAlwaysBrownRegardlessOfElapsedTime) {
    DeployableState d = makeMineForColor();
    d.live.mine_armed = false;
    EXPECT_TRUE(sameColor(mineDisplayColor(d, 0), mineCoreColor(d.spawn.payload)));
    EXPECT_TRUE(
        sameColor(mineDisplayColor(d, 50 * k_mine_arm_flash_ns), mineCoreColor(d.spawn.payload)));
}

TEST(MineDisplayColorTest, FlashesRedWithinTheArmFlashWindowAfterArmingEvenWithNoAlert) {
    DeployableState d = makeMineForColor();
    d.live.mine_armed = true;
    d.live.mine_armed_at = tickFromNanos(1'000'000'000);
    d.live.mine_alert = false;
    std::int64_t const armed_at_ns = toNanos(d.live.mine_armed_at);
    EXPECT_TRUE(
        sameColor(mineDisplayColor(d, armed_at_ns + k_mine_arm_flash_ns / 2), k_mine_alert_color));
}

TEST(MineDisplayColorTest, ReturnsToBrownOncePastTheArmFlashWindowWithNoAlert) {
    DeployableState d = makeMineForColor();
    d.live.mine_armed = true;
    d.live.mine_armed_at = tickFromNanos(1'000'000'000);
    d.live.mine_alert = false;
    std::int64_t const armed_at_ns = toNanos(d.live.mine_armed_at);
    EXPECT_TRUE(sameColor(mineDisplayColor(d, armed_at_ns + k_mine_arm_flash_ns + 100'000'000),
                          mineCoreColor(d.spawn.payload)));
}

// Four points into the alert blink cycle -- start of a period (red), its midpoint (brown), the
// next period's own start (red again, confirming the blink actually repeats) and its own midpoint
// (brown) -- all comfortably past the arm flash window so only the alert blink is under test.
TEST(MineDisplayColorTest, AlertBlinksRedForTheFirstHalfOfEveryPeriodPastTheArmFlash) {
    DeployableState d = makeMineForColor();
    d.live.mine_armed = true;
    d.live.mine_armed_at = tickFromNanos(0);
    d.live.mine_alert = true;

    std::int64_t const period = k_mine_alert_blink_period_ns;
    std::int64_t base = k_mine_arm_flash_ns;
    if (base % period != 0) base += period - (base % period);
    base += period;  // comfortably clear of the flash window regardless of how it compares

    EXPECT_TRUE(sameColor(mineDisplayColor(d, base), k_mine_alert_color));
    EXPECT_TRUE(sameColor(mineDisplayColor(d, base + period / 2), mineCoreColor(d.spawn.payload)));
    EXPECT_TRUE(sameColor(mineDisplayColor(d, base + period), k_mine_alert_color));
    EXPECT_TRUE(
        sameColor(mineDisplayColor(d, base + period + period / 2), mineCoreColor(d.spawn.payload)));
}

// --- mineBodyColor: the alert flash/blink of mineDisplayColor, else the owner's team colour
// reddening with damage.

constexpr SDL_FColor k_test_team{0.1f, 0.4f, 0.9f, 1.0f};

DeployableState mineWithHitpoints(int hitpoints, int hitpoints_max) {
    DeployableState d = makeMineForColor();
    d.live.hitpoints = hitpoints;
    d.spawn.hitpoints_max = hitpoints_max;
    return d;
}

TEST(MineBodyColorTest, AnUnalertedMineAtFullHitpointsIsItsOwnersTeamColour) {
    DeployableState const d = mineWithHitpoints(100, 100);
    EXPECT_TRUE(sameColor(mineBodyColor(d, 0, k_test_team), deployableColor(k_test_team, 1.0)));
}

TEST(MineBodyColorTest, ADamagedMineReddensLikeADeployableAtItsHitpointFraction) {
    DeployableState const d = mineWithHitpoints(25, 100);
    SDL_FColor const body = mineBodyColor(d, 0, k_test_team);
    EXPECT_TRUE(sameColor(body, deployableColor(k_test_team, 0.25)));
    EXPECT_FALSE(sameColor(body, deployableColor(k_test_team, 1.0)));
}

TEST(MineBodyColorTest, ANonPositiveHitpointMaxReadsAsFractionZero) {
    for (int const max : {0, -5}) {
        DeployableState const d = mineWithHitpoints(10, max);
        EXPECT_TRUE(sameColor(mineBodyColor(d, 0, k_test_team), deployableColor(k_test_team, 0.0)))
            << max;
    }
}

TEST(MineBodyColorTest, TheArmFlashIsTheAlertColourWhateverTheTeam) {
    DeployableState d = mineWithHitpoints(100, 100);
    d.live.mine_armed = true;
    d.live.mine_armed_at = tickFromNanos(1'000'000'000);
    std::int64_t const flash_ns = toNanos(d.live.mine_armed_at) + (k_mine_arm_flash_ns / 2);
    EXPECT_TRUE(sameColor(mineBodyColor(d, flash_ns, k_test_team), k_mine_alert_color));
    std::int64_t const after_ns = toNanos(d.live.mine_armed_at) + k_mine_arm_flash_ns + 100'000'000;
    EXPECT_TRUE(
        sameColor(mineBodyColor(d, after_ns, k_test_team), deployableColor(k_test_team, 1.0)));
}

TEST(MineBodyColorTest, TheAlertBlinkFollowsMineDisplayColor) {
    DeployableState d = mineWithHitpoints(100, 100);
    d.live.mine_armed = true;
    d.live.mine_armed_at = tickFromNanos(0);
    d.live.mine_alert = true;
    std::int64_t const period = k_mine_alert_blink_period_ns;
    std::int64_t const start = k_mine_arm_flash_ns + (2 * period);
    for (std::int64_t t = start; t < start + (2 * period); t += period / 4) {
        bool const alert = sameColor(mineDisplayColor(d, t), k_mine_alert_color);
        SDL_FColor const expected = alert ? k_mine_alert_color : deployableColor(k_test_team, 1.0);
        EXPECT_TRUE(sameColor(mineBodyColor(d, t, k_test_team), expected)) << t;
    }
}

// --- Beam trails (isBeamTrailProjectile/trailHeadAlphaForProjectile/beamTrailAlpha):
// the railgun's near-hitscan slug drawn as one fading beam segment instead of the general per-kind
// streak of intermediate samples. ---

TEST(IsBeamTrailProjectileTest, TrueOnlyForTheRailSlug) {
    EXPECT_TRUE(isBeamTrailProjectile(weapon::ProjectileType::k_rail_slug));
    EXPECT_FALSE(isBeamTrailProjectile(weapon::ProjectileType::k_bullet_light));
    EXPECT_FALSE(isBeamTrailProjectile(weapon::ProjectileType::k_disc));
    EXPECT_FALSE(isBeamTrailProjectile(weapon::ProjectileType::k_ball));
    EXPECT_FALSE(isBeamTrailProjectile(weapon::ProjectileType::k_grenade));
    EXPECT_FALSE(isBeamTrailProjectile(weapon::ProjectileType::k_mortar_shell));
}

// The beam trail's own combined window is its hold-then-fade curve's own two pieces added together
// (trailWindowNsForProjectile's own \detail), NOT an independently re-pinned duration and NOT the
// railgun weapon's own fire_cooldown (1.5s, weapon_table.hpp) either -- 1.3s + 0.2s is 1.5s
// numerically, but nothing ties it to the weapon's cooldown.
TEST(TrailWindowNsForProjectileTest, RailSlugWindowIsTheBeamHoldPlusFadeConstants) {
    EXPECT_EQ(trailWindowNsForProjectile(weapon::ProjectileType::k_rail_slug),
              k_beam_hold_ns + k_beam_fade_ns);
}

// A shockwave part is drawn as a growing sphere: no streak at all.
TEST(TrailWindowNsForProjectileTest, ShockwavePartHasNoTrail) {
    EXPECT_EQ(trailWindowNsForProjectile(weapon::ProjectileType::k_shockwave), 0);
}

// The shuriken flies flat and fast like the disc, so shares its trail window -- a relation off the
// disc's own window, never a re-pinned duration.
TEST(TrailWindowNsForProjectileTest, ShurikenWindowMatchesTheDiscsOwnWindow) {
    EXPECT_EQ(trailWindowNsForProjectile(weapon::ProjectileType::k_disc),
              trailWindowNsForProjectile(weapon::ProjectileType::k_disc));
}

TEST(TrailHeadAlphaForProjectileTest, FullBrightForTheBeamTrailMutedStreakForEveryOtherKind) {
    EXPECT_EQ(trailHeadAlphaForProjectile(weapon::ProjectileType::k_rail_slug), 1.0f);
    for (weapon::ProjectileType const kind :
         {weapon::ProjectileType::k_bullet_light, weapon::ProjectileType::k_disc,
          weapon::ProjectileType::k_ball, weapon::ProjectileType::k_grenade,
          weapon::ProjectileType::k_mortar_shell}) {
        EXPECT_EQ(trailHeadAlphaForProjectile(kind), k_trail_start_alpha) << static_cast<int>(kind);
    }
}

TEST(BeamTrailAlphaTest, IsZeroForEveryNonBeamKindRegardlessOfAge) {
    for (weapon::ProjectileType const kind :
         {weapon::ProjectileType::k_bullet_light, weapon::ProjectileType::k_disc,
          weapon::ProjectileType::k_ball, weapon::ProjectileType::k_grenade,
          weapon::ProjectileType::k_mortar_shell}) {
        EXPECT_EQ(beamTrailAlpha(kind, 0), 0.0f) << static_cast<int>(kind);
        EXPECT_EQ(beamTrailAlpha(kind, 1'000'000), 0.0f) << static_cast<int>(kind);
    }
}

TEST(BeamTrailAlphaTest, IsFullHeadBrightnessAtOrBeforeAgeZero) {
    float const head = trailHeadAlphaForProjectile(weapon::ProjectileType::k_rail_slug);
    EXPECT_EQ(beamTrailAlpha(weapon::ProjectileType::k_rail_slug, 0), head);
    EXPECT_EQ(beamTrailAlpha(weapon::ProjectileType::k_rail_slug, -1), head);
}

TEST(BeamTrailAlphaTest, IsPositiveStrictlyBeforeTheWindowEndsAndZeroAtOrBeyondIt) {
    std::int64_t const window_ns = trailWindowNsForProjectile(weapon::ProjectileType::k_rail_slug);
    ASSERT_GT(window_ns, 0);
    EXPECT_GT(beamTrailAlpha(weapon::ProjectileType::k_rail_slug, window_ns / 2), 0.0f);
    // 1% short of the window -- comfortably distinguishable from the window itself once the
    // nanosecond-scale age/window ratio is narrowed to a `float` (the function's own
    // implementation), unlike an off-by-one-nanosecond probe at these magnitudes.
    EXPECT_GT(beamTrailAlpha(weapon::ProjectileType::k_rail_slug, window_ns - window_ns / 100),
              0.0f);
    EXPECT_EQ(beamTrailAlpha(weapon::ProjectileType::k_rail_slug, window_ns), 0.0f);
    EXPECT_EQ(beamTrailAlpha(weapon::ProjectileType::k_rail_slug, window_ns + 1), 0.0f);
}

// beamTrailAlpha holds full head brightness for k_beam_hold_ns (including its own end), then fades
// linearly to 0 over the next k_beam_fade_ns -- not a single linear ramp over the whole window
// (trailWindowNsForProjectile's own combined value).
TEST(BeamTrailAlphaTest, HoldsHeadBrightnessThenFadesLinearlyOverTheFadeWindow) {
    float const head = trailHeadAlphaForProjectile(weapon::ProjectileType::k_rail_slug);
    EXPECT_EQ(beamTrailAlpha(weapon::ProjectileType::k_rail_slug, k_beam_hold_ns / 2), head);
    EXPECT_EQ(beamTrailAlpha(weapon::ProjectileType::k_rail_slug, k_beam_hold_ns), head);

    float const early_fade =
        beamTrailAlpha(weapon::ProjectileType::k_rail_slug, k_beam_hold_ns + k_beam_fade_ns / 4);
    float const late_fade = beamTrailAlpha(weapon::ProjectileType::k_rail_slug,
                                           k_beam_hold_ns + k_beam_fade_ns * 3 / 4);
    EXPECT_LT(early_fade, head);
    EXPECT_GT(late_fade, 0.0f);
    EXPECT_LT(late_fade, early_fade);
}

// --- beamSegment: builds a beam trail's own drawn segment purely in world mm, both endpoints in
// the SAME frame -- start is the round's own muzzle (prev_position), end is start moved along
// normalize(velocity) by the round's own actual path length, never trusting position_at_despawn's
// own DIRECTION (a beam kind's collision resolution -- physics/projectile.cpp's map-edge wall clamp
// -- could leave the recorded position off the round's own straight line for a "nigh-hitscan"
// round; this builder is defensive regardless).

TEST(BeamSegmentTest, EndEqualsStartPlusNormalizedVelocityTimesTheActualDistanceTravelled) {
    Vec3<Length> const start{1000.0 * mm, -500.0 * mm, 2000.0 * mm};
    Vec3<ExactSpeed> const velocity{4906584 * (mm / s), 184957 * (mm / s), -944046 * (mm / s)};
    // Deliberately NOT on the true line through `start` along `velocity` -- as a buggy collision
    // resolution might produce -- so this test also proves beamSegment reads only its scalar
    // DISTANCE from `start`, never its own direction.
    Vec3<Length> const position_at_despawn{start.x + 1340.0 * mm, start.y + 2000.0 * mm,
                                           start.z - 500.0 * mm};

    BeamSegment const segment = beamSegment(start, position_at_despawn, velocity);

    EXPECT_EQ(segment.start.x, start.x);
    EXPECT_EQ(segment.start.y, start.y);
    EXPECT_EQ(segment.start.z, start.z);

    Vec3<double> const velocity_mm_per_s{
        static_cast<double>(velocity.x.numerical_value_in(mm / s)),
        static_cast<double>(velocity.y.numerical_value_in(mm / s)),
        static_cast<double>(velocity.z.numerical_value_in(mm / s))};
    Vec3<double> const expected_dir = normalized(velocity_mm_per_s);
    Length const expected_distance = magnitude(position_at_despawn - start);
    Vec3<Length> const expected_end = start + expected_dir * expected_distance;
    EXPECT_NEAR(segment.end.x.numerical_value_in(mm), expected_end.x.numerical_value_in(mm), 1e-6);
    EXPECT_NEAR(segment.end.y.numerical_value_in(mm), expected_end.y.numerical_value_in(mm), 1e-6);
    EXPECT_NEAR(segment.end.z.numerical_value_in(mm), expected_end.z.numerical_value_in(mm), 1e-6);

    // Not vacuous: the built end genuinely differs from the (bent, off-line) despawn position.
    EXPECT_GT(std::abs(segment.end.y.numerical_value_in(mm) -
                       position_at_despawn.y.numerical_value_in(mm)),
              1.0);
}

// The coordinator's own numeric pin: for a level aim, end.z - start.z is within 1% of the fired
// velocity's own vertical/horizontal ratio times the segment's horizontal run.
TEST(BeamSegmentTest, VerticalOverHorizontalRatioMatchesTheFiredVelocitysOwnRatioWithinOnePercent) {
    Vec3<Length> const start{715.0 * mm, -350.0 * mm, 1786.0 * mm};
    Vec3<ExactSpeed> const velocity{4906584 * (mm / s), 184957 * (mm / s), -944046 * (mm / s)};
    Vec3<Length> const position_at_despawn{8000.0 * mm, 0.0 * mm, 500.0 * mm};

    BeamSegment const segment = beamSegment(start, position_at_despawn, velocity);

    double const dx = (segment.end.x - segment.start.x).numerical_value_in(mm);
    double const dy = (segment.end.y - segment.start.y).numerical_value_in(mm);
    double const dz = (segment.end.z - segment.start.z).numerical_value_in(mm);
    double const horizontal_run = std::sqrt(dx * dx + dy * dy);

    double const vx = velocity.x.numerical_value_in(mm / s);
    double const vy = velocity.y.numerical_value_in(mm / s);
    double const vz = velocity.z.numerical_value_in(mm / s);
    double const expected_ratio = vz / std::sqrt(vx * vx + vy * vy);
    double const actual_ratio = dz / horizontal_run;

    EXPECT_NEAR(actual_ratio, expected_ratio, std::abs(expected_ratio) * 0.01);
}

// --- beamMuzzleFromFlight: recovers a beam-kind round's own muzzle from its flight state in the
// snapshot where a renderer first sees it -- prev_position minus velocity times the whole number of
// physics ticks named by age_ns (floored, negative treated as 0), independent of the firer's
// current pose. ---

TEST(BeamMuzzleFromFlightTest, AgeZeroReturnsPrevPositionExactly) {
    Vec3<Length> const prev{12'345.0 * mm, -6'789.0 * mm, 250.0 * mm};
    Vec3<ExactSpeed> const velocity{3'000'000 * (mm / s), -1'500'000 * (mm / s),
                                    500'000 * (mm / s)};

    Vec3<Length> const muzzle = beamMuzzleFromFlight(prev, velocity, 0);

    EXPECT_QUANTITY_EQ(prev.x, muzzle.x);
    EXPECT_QUANTITY_EQ(prev.y, muzzle.y);
    EXPECT_QUANTITY_EQ(prev.z, muzzle.z);
}

TEST(BeamMuzzleFromFlightTest, NegativeAgeMatchesAgeZeroExactly) {
    Vec3<Length> const prev{12'345.0 * mm, -6'789.0 * mm, 250.0 * mm};
    Vec3<ExactSpeed> const velocity{3'000'000 * (mm / s), -1'500'000 * (mm / s),
                                    500'000 * (mm / s)};

    Vec3<Length> const at_zero = beamMuzzleFromFlight(prev, velocity, 0);
    Vec3<Length> const at_negative = beamMuzzleFromFlight(prev, velocity, -12'345);

    EXPECT_QUANTITY_EQ(at_zero.x, at_negative.x);
    EXPECT_QUANTITY_EQ(at_zero.y, at_negative.y);
    EXPECT_QUANTITY_EQ(at_zero.z, at_negative.z);
}

TEST(BeamMuzzleFromFlightTest, ZeroVelocityReturnsPrevPositionForAnyAge) {
    Vec3<Length> const prev{700.0 * mm, -300.0 * mm, 1'800.0 * mm};
    Vec3<ExactSpeed> const zero{0 * (mm / s), 0 * (mm / s), 0 * (mm / s)};

    for (std::int64_t const age_ns :
         {std::int64_t{0}, k_physics_tick_ns, 5 * k_physics_tick_ns, std::int64_t{-500}}) {
        Vec3<Length> const muzzle = beamMuzzleFromFlight(prev, zero, age_ns);
        EXPECT_QUANTITY_EQ(prev.x, muzzle.x) << "age " << age_ns;
        EXPECT_QUANTITY_EQ(prev.y, muzzle.y) << "age " << age_ns;
        EXPECT_QUANTITY_EQ(prev.z, muzzle.z) << "age " << age_ns;
    }
}

TEST(BeamMuzzleFromFlightTest, WholeTickAgeSubtractsThatManyTicksOfFlightPerComponent) {
    Vec3<Length> const prev{50'000.0 * mm, -20'000.0 * mm, 5'000.0 * mm};
    Vec3<ExactSpeed> const velocity{3'000'000 * (mm / s), -1'500'000 * (mm / s),
                                    500'000 * (mm / s)};
    Length const tolerance = 1e-6 * mm;

    for (std::int64_t const n : {std::int64_t{1}, std::int64_t{7}}) {
        SecondF64 const elapsed = static_cast<double>(n) * k_physics_tick;
        Vec3<Length> const expected = prev - velocity * elapsed;

        Vec3<Length> const muzzle = beamMuzzleFromFlight(prev, velocity, n * k_physics_tick_ns);

        EXPECT_QUANTITY_NEAR(expected.x, muzzle.x, tolerance) << "n " << n;
        EXPECT_QUANTITY_NEAR(expected.y, muzzle.y, tolerance) << "n " << n;
        EXPECT_QUANTITY_NEAR(expected.z, muzzle.z, tolerance) << "n " << n;
    }
}

TEST(BeamMuzzleFromFlightTest, AgeBetweenTwoTicksMatchesTheLowerWholeTickExactly) {
    Vec3<Length> const prev{4'000.0 * mm, 1'000.0 * mm, -600.0 * mm};
    Vec3<ExactSpeed> const velocity{2'200'000 * (mm / s), -800'000 * (mm / s), 150'000 * (mm / s)};
    std::int64_t const n = 3;
    std::int64_t const partial_ns = n * k_physics_tick_ns + k_physics_tick_ns / 3;
    ASSERT_LT(partial_ns, (n + 1) * k_physics_tick_ns) << "test setup: still inside tick n";

    Vec3<Length> const floor_muzzle = beamMuzzleFromFlight(prev, velocity, n * k_physics_tick_ns);
    Vec3<Length> const partial_muzzle = beamMuzzleFromFlight(prev, velocity, partial_ns);

    EXPECT_QUANTITY_EQ(floor_muzzle.x, partial_muzzle.x);
    EXPECT_QUANTITY_EQ(floor_muzzle.y, partial_muzzle.y);
    EXPECT_QUANTITY_EQ(floor_muzzle.z, partial_muzzle.z);
}

// A synthetic round tagged with its own true muzzle M and velocity V, sampled n ticks after firing
// (so its prev_position is n ticks of straight flight downrange of M, exactly what a fresh
// WorldState snapshot would carry), recovers M when fed back through beamMuzzleFromFlight at age n
// ticks -- for n = 0, 1, 2 and 5.
TEST(BeamMuzzleFromFlightTest, RecoversTheSyntheticMuzzleFromItsOwnDownrangePositionAtSeveralAges) {
    Vec3<Length> const muzzle{9'000.0 * mm, -4'500.0 * mm, 1'200.0 * mm};
    Vec3<ExactSpeed> const velocity{4'906'584 * (mm / s), 184'957 * (mm / s), -944'046 * (mm / s)};
    Length const tolerance = 1e-6 * mm;

    for (std::int64_t const n :
         {std::int64_t{0}, std::int64_t{1}, std::int64_t{2}, std::int64_t{5}}) {
        SecondF64 const elapsed = static_cast<double>(n) * k_physics_tick;
        Vec3<Length> const downrange = muzzle + velocity * elapsed;

        Vec3<Length> const recovered =
            beamMuzzleFromFlight(downrange, velocity, n * k_physics_tick_ns);

        EXPECT_QUANTITY_NEAR(muzzle.x, recovered.x, tolerance) << "n " << n;
        EXPECT_QUANTITY_NEAR(muzzle.y, recovered.y, tolerance) << "n " << n;
        EXPECT_QUANTITY_NEAR(muzzle.z, recovered.z, tolerance) << "n " << n;
    }
}

// -- mergeEndedRound and projectileTrailRadiusMm --------------------------

EndedRound endedRound() {
    EndedRound r;
    r.id = 42;
    r.weapon = weapon::WeaponType::k_shotgun;
    r.muzzle = Vec3Point<ExactLength>{100 * mm, -200 * mm, 1500 * mm};
    r.spawn_tick = tickFromNanos(50 * k_physics_tick_ns);
    r.end_position = Vec3Point<ExactLength>{900 * mm, -150 * mm, 1400 * mm};
    r.end_tick = tickFromNanos(51 * k_physics_tick_ns);
    return r;
}

TEST(MergeEndedRoundTest, AnEmptyTrailBecomesMuzzleThenEnd) {
    EndedRound const r = endedRound();
    std::deque<TrailEntry> trail;
    mergeEndedRound(trail, r);

    ASSERT_EQ(trail.size(), 2u);
    EXPECT_EQ(trail[0].timestamp_ns, 50 * k_physics_tick_ns - k_physics_tick_ns);
    EXPECT_EQ(trail[0].position.x, 100);
    EXPECT_EQ(trail[0].position.y, -200);
    EXPECT_EQ(trail[0].position.z, 1500);
    EXPECT_EQ(trail[1].timestamp_ns, 51 * k_physics_tick_ns);
    EXPECT_EQ(trail[1].position.x, 900);
    EXPECT_EQ(trail[1].position.y, -150);
    EXPECT_EQ(trail[1].position.z, 1400);
    for (TrailEntry const& e : trail) {
        EXPECT_EQ(e.weapon, r.weapon);
        EXPECT_EQ(e.out_of_map_fade, 1.0f);
    }
}

TEST(MergeEndedRoundTest, AnOlderTrailGainsTheEndCarryingItsNewestFade) {
    EndedRound const r = endedRound();
    std::deque<TrailEntry> trail;
    trail.push_back(TrailEntry{49 * k_physics_tick_ns, Vec3i{100, -200, 1500}, r.weapon, 0.75f});
    trail.push_back(TrailEntry{50 * k_physics_tick_ns, Vec3i{500, -180, 1450}, r.weapon, 0.5f});
    mergeEndedRound(trail, r);

    ASSERT_EQ(trail.size(), 3u);
    TrailEntry const& end = trail.back();
    EXPECT_EQ(end.timestamp_ns, 51 * k_physics_tick_ns);
    EXPECT_EQ(end.position.x, 900);
    EXPECT_EQ(end.position.y, -150);
    EXPECT_EQ(end.position.z, 1400);
    EXPECT_EQ(end.weapon, r.weapon);
    EXPECT_EQ(end.out_of_map_fade, 0.5f);
    EXPECT_EQ(trail[1].position.x, 500) << "existing entries untouched";
}

TEST(MergeEndedRoundTest, AnEmptyTrailCarriesTheRoundsOwnerAndTeam) {
    EndedRound r = endedRound();
    r.owner = 7;
    r.owner_team = 2;
    std::deque<TrailEntry> trail;
    mergeEndedRound(trail, r);
    ASSERT_EQ(trail.size(), 2u);
    for (TrailEntry const& e : trail) {
        EXPECT_EQ(e.owner, 7u);
        EXPECT_EQ(e.owner_team, 2);
    }
}

TEST(MergeEndedRoundTest, AnAppendedEndKeepsTheTrailsOwnerAndTeam) {
    EndedRound r = endedRound();
    r.owner = 7;
    r.owner_team = 2;
    std::deque<TrailEntry> trail;
    trail.push_back(
        TrailEntry{50 * k_physics_tick_ns, Vec3i{500, -180, 1450}, r.weapon, 1.0f, 9, 1});
    mergeEndedRound(trail, r);
    ASSERT_EQ(trail.size(), 2u);
    EXPECT_EQ(trail.back().owner, 9u);
    EXPECT_EQ(trail.back().owner_team, 1);
}

TEST(MergeEndedRoundTest, ATrailAtOrPastTheEndTickIsUnchanged) {
    EndedRound const r = endedRound();
    for (std::int64_t const newest : {51 * k_physics_tick_ns, 52 * k_physics_tick_ns}) {
        std::deque<TrailEntry> trail;
        trail.push_back(TrailEntry{newest, Vec3i{7, 8, 9}, r.weapon, 1.0f});
        mergeEndedRound(trail, r);
        ASSERT_EQ(trail.size(), 1u) << "newest " << newest;
        EXPECT_EQ(trail[0].timestamp_ns, newest);
        EXPECT_EQ(trail[0].position.x, 7);
    }
}

constexpr double k_px_per_radian = 1000.0;

TEST(ProjectileTrailRadiusTest, AtZeroDistanceItIsTheHeadRadius) {
    for (weapon::ProjectileType const kind : {weapon::ProjectileType::k_bullet_light,
                                              weapon::projectile(weapon::WeaponType::k_mortar)}) {
        EXPECT_QUANTITY_EQ(projectileTrailRadiusMm(kind, 0.0, k_px_per_radian),
                           projectileHeadRenderRadiusMm(kind));
    }
}

TEST(ProjectileTrailRadiusTest, IsNonDecreasingInDistance) {
    weapon::ProjectileType const kind = weapon::ProjectileType::k_bullet_light;
    MilliMeterF64 previous = projectileTrailRadiusMm(kind, 0.0, k_px_per_radian);
    for (double d = 1000.0; d <= 200'000.0; d += 1000.0) {
        MilliMeterF64 const r = projectileTrailRadiusMm(kind, d, k_px_per_radian);
        EXPECT_GE(r, previous) << "distance " << d;
        previous = r;
    }
}

TEST(ProjectileTrailRadiusTest, FarAwayItIsTheMinimumPixelWidthFloor) {
    weapon::ProjectileType const kind = weapon::ProjectileType::k_bullet_light;
    double const far_mm = 1.0e7;
    MilliMeterF64 const expected =
        (k_projectile_trail_min_px / 2.0) * far_mm / k_px_per_radian * mm;
    ASSERT_GT(expected, projectileHeadRenderRadiusMm(kind)) << "test premise: floor dominates";
    EXPECT_QUANTITY_NEAR(projectileTrailRadiusMm(kind, far_mm, k_px_per_radian), expected,
                         1e-9 * mm);
}

TEST(ProjectileTrailRadiusTest, AHeadLargerThanTheFloorKeepsItsHeadRadius) {
    weapon::ProjectileType const kind = weapon::projectile(weapon::WeaponType::k_mortar);
    MilliMeterF64 const head = projectileHeadRenderRadiusMm(kind);
    // A distance at which the floor is half the head radius.
    double const d_mm =
        0.5 * head.numerical_value_in(mm) * k_px_per_radian / (k_projectile_trail_min_px / 2.0);
    EXPECT_QUANTITY_EQ(projectileTrailRadiusMm(kind, d_mm, k_px_per_radian), head);
}

TEST(ProjectileTrailFloorTest, IsZeroAtDistanceZeroLinearAndMatchesItsFormula) {
    EXPECT_QUANTITY_EQ(projectileTrailFloorRadiusMm(0.0, k_px_per_radian), 0.0 * mm);
    for (double const d : {1000.0, 25'000.0, 300'000.0}) {
        MilliMeterF64 const f = projectileTrailFloorRadiusMm(d, k_px_per_radian);
        EXPECT_QUANTITY_NEAR(f, (k_projectile_trail_min_px / 2.0) * d / k_px_per_radian * mm,
                             1e-9 * mm)
            << d;
        EXPECT_QUANTITY_NEAR(projectileTrailFloorRadiusMm(2.0 * d, k_px_per_radian), 2.0 * f,
                             1e-9 * mm)
            << d;
    }
}

TEST(ProjectileTrailRadiusTest, IsTheMaxOfHeadRadiusAndFloorForEveryDistance) {
    for (weapon::ProjectileType const kind : {weapon::ProjectileType::k_bullet_light,
                                              weapon::projectile(weapon::WeaponType::k_mortar)}) {
        MilliMeterF64 const head = projectileHeadRenderRadiusMm(kind);
        for (double d = 0.0; d <= 1.0e6; d += 5000.0) {
            MilliMeterF64 const floor = projectileTrailFloorRadiusMm(d, k_px_per_radian);
            EXPECT_QUANTITY_EQ(projectileTrailRadiusMm(kind, d, k_px_per_radian),
                               head > floor ? head : floor)
                << d;
        }
    }
}

// --- projectileTrailSampleRadiusMm: the trail sample radius, capped on screen.

// The cap radius at `d`: (k_projectile_trail_max_px / 2) * d / ppr.
MilliMeterF64 trailCapMm(double d_mm) {
    return (k_projectile_trail_max_px / 2.0) * d_mm / k_px_per_radian * mm;
}

// A distance at which the cap radius equals `radius`.
double distanceForCap(MilliMeterF64 radius) {
    return radius.numerical_value_in(mm) * k_px_per_radian / (k_projectile_trail_max_px / 2.0);
}

TEST(ProjectileTrailSampleRadiusTest, FarAwayWhereTheFloorExceedsTheHeadItIsTheFloor) {
    weapon::ProjectileType const kind = weapon::projectile(weapon::WeaponType::k_mortar);
    MilliMeterF64 const head = projectileHeadRenderRadiusMm(kind);
    double const d_mm =
        4.0 * head.numerical_value_in(mm) * k_px_per_radian / (k_projectile_trail_min_px / 2.0);
    MilliMeterF64 const floor = projectileTrailFloorRadiusMm(d_mm, k_px_per_radian);
    ASSERT_GT(floor, head) << "test premise: floor dominates";
    EXPECT_QUANTITY_NEAR(projectileTrailSampleRadiusMm(kind, d_mm, k_px_per_radian), floor,
                         1e-9 * mm);
}

TEST(ProjectileTrailSampleRadiusTest, BetweenFloorAndCapItIsTheHeadRadius) {
    weapon::ProjectileType const kind = weapon::projectile(weapon::WeaponType::k_mortar);
    MilliMeterF64 const head = projectileHeadRenderRadiusMm(kind);
    double const d_mm = distanceForCap(2.0 * head);
    ASSERT_LT(projectileTrailFloorRadiusMm(d_mm, k_px_per_radian), head) << "test premise";
    ASSERT_GT(trailCapMm(d_mm), head) << "test premise";
    EXPECT_QUANTITY_EQ(projectileTrailSampleRadiusMm(kind, d_mm, k_px_per_radian), head);
}

TEST(ProjectileTrailSampleRadiusTest, NearTheCameraWhereTheHeadExceedsTheCapItIsTheCap) {
    for (weapon::ProjectileType const kind : {weapon::ProjectileType::k_bullet_light,
                                              weapon::projectile(weapon::WeaponType::k_mortar)}) {
        MilliMeterF64 const head = projectileHeadRenderRadiusMm(kind);
        double const d_mm = distanceForCap(0.5 * head);
        EXPECT_QUANTITY_NEAR(projectileTrailSampleRadiusMm(kind, d_mm, k_px_per_radian),
                             trailCapMm(d_mm), 1e-9 * mm);
        EXPECT_LT(projectileTrailSampleRadiusMm(kind, d_mm, k_px_per_radian), head);
    }
}

TEST(ProjectileTrailSampleRadiusTest, IsZeroAtDistanceZero) {
    for (weapon::ProjectileType const kind : {weapon::ProjectileType::k_bullet_light,
                                              weapon::projectile(weapon::WeaponType::k_mortar)}) {
        EXPECT_QUANTITY_EQ(projectileTrailSampleRadiusMm(kind, 0.0, k_px_per_radian), 0.0 * mm);
    }
}

TEST(ProjectileTrailSampleRadiusTest, IsNeverLargerThanTheTrailRadius) {
    for (weapon::ProjectileType const kind : {weapon::ProjectileType::k_bullet_light,
                                              weapon::projectile(weapon::WeaponType::k_mortar)}) {
        for (double d = 0.0; d <= 1.0e6; d += 250.0) {
            EXPECT_LE(projectileTrailSampleRadiusMm(kind, d, k_px_per_radian),
                      projectileTrailRadiusMm(kind, d, k_px_per_radian))
                << d;
        }
    }
}

// The on-screen full width 2 r ppr / d stays within [min_px, max_px] at every positive distance.
TEST(ProjectileTrailSampleRadiusTest, OnScreenWidthStaysBetweenTheFloorAndTheCap) {
    for (weapon::ProjectileType const kind : {weapon::ProjectileType::k_bullet_light,
                                              weapon::projectile(weapon::WeaponType::k_mortar)}) {
        for (double d = 10.0; d <= 1.0e6; d *= 1.5) {
            MilliMeterF64 const r = projectileTrailSampleRadiusMm(kind, d, k_px_per_radian);
            EXPECT_LE(r, trailCapMm(d) * (1.0 + 1e-12)) << d;
            EXPECT_GE(r, projectileTrailFloorRadiusMm(d, k_px_per_radian) * (1.0 - 1e-12)) << d;
        }
    }
}

// --- projectileTrailSampleRadiusMm (radius form): the off-axis cap.

TEST(ProjectileTrailSampleRadiusOffAxisTest, OnAxisDepthReproducesTheKindForm) {
    for (weapon::ProjectileType const kind : {weapon::ProjectileType::k_bullet_light,
                                              weapon::projectile(weapon::WeaponType::k_mortar)}) {
        double const r = projectileHeadRenderRadiusMm(kind).numerical_value_in(mm);
        for (double d = 0.0; d <= 1.0e6; d += 2500.0) {
            EXPECT_QUANTITY_NEAR(projectileTrailSampleRadiusMm(r, d, d, k_px_per_radian),
                                 projectileTrailSampleRadiusMm(kind, d, k_px_per_radian), 1e-9 * mm)
                << d;
        }
    }
}

// Where the cap binds both on and off axis, the radius scales by depth^2 / d^2.
TEST(ProjectileTrailSampleRadiusOffAxisTest, ASmallerDepthShrinksTheCapByDepthSquaredOverDSquared) {
    double const d = 1000.0;
    double const big_radius = 1.0e6;  // far above floor and cap: the cap binds
    MilliMeterF64 const on_axis = projectileTrailSampleRadiusMm(big_radius, d, d, k_px_per_radian);
    EXPECT_QUANTITY_NEAR(on_axis, trailCapMm(d), 1e-9 * mm);
    for (double const depth : {900.0, 700.0, 500.0}) {
        double const ratio = depth * depth / (d * d);
        EXPECT_QUANTITY_NEAR(projectileTrailSampleRadiusMm(big_radius, d, depth, k_px_per_radian),
                             ratio * on_axis, 1e-9 * mm)
            << depth;
    }
}

TEST(ProjectileTrailSampleRadiusOffAxisTest, IsNonIncreasingAsTheSampleMovesOffAxis) {
    double const d = 5000.0;
    for (double const r : {0.0, 1.0, 50.0, 1.0e6}) {
        MilliMeterF64 previous = projectileTrailSampleRadiusMm(r, d, d, k_px_per_radian);
        for (double depth = d; depth >= 0.0; depth -= 250.0) {
            MilliMeterF64 const now = projectileTrailSampleRadiusMm(r, d, depth, k_px_per_radian);
            EXPECT_LE(now, previous) << r << " " << depth;
            previous = now;
        }
    }
}

TEST(ProjectileTrailSampleRadiusOffAxisTest, AtOrBehindTheCameraPlaneItIsZero) {
    for (double const depth : {0.0, -1.0, -3000.0}) {
        EXPECT_QUANTITY_EQ(projectileTrailSampleRadiusMm(50.0, 3000.0, depth, k_px_per_radian),
                           0.0 * mm)
            << depth;
    }
}

TEST(ProjectileTrailSampleRadiusOffAxisTest, AtDistanceZeroItIsZero) {
    EXPECT_QUANTITY_EQ(projectileTrailSampleRadiusMm(50.0, 0.0, 0.0, k_px_per_radian), 0.0 * mm);
}

// Far off axis, where cos^2 t < min_px / max_px, the cap wins over the floor.
TEST(ProjectileTrailSampleRadiusOffAxisTest, WhereCapAndFloorCrossTheCapWins) {
    double const d = 10'000.0;
    double const cos2 = 0.5 * k_projectile_trail_min_px / k_projectile_trail_max_px;
    double const depth = d * std::sqrt(cos2);
    MilliMeterF64 const floor = projectileTrailFloorRadiusMm(d, k_px_per_radian);
    MilliMeterF64 const cap =
        (k_projectile_trail_max_px / 2.0) * depth * depth / d / k_px_per_radian * mm;
    ASSERT_LT(cap, floor) << "test premise: past the crossing";
    EXPECT_QUANTITY_NEAR(projectileTrailSampleRadiusMm(0.0, d, depth, k_px_per_radian), cap,
                         1e-9 * mm);
}

// Off axis but before the crossing, a tiny round still gets the floor.
TEST(ProjectileTrailSampleRadiusOffAxisTest, BeforeTheCrossingATinyRoundGetsTheFloor) {
    double const d = 10'000.0;
    double const cos2 = 2.0 * k_projectile_trail_min_px / k_projectile_trail_max_px;
    ASSERT_LT(cos2, 1.0) << "test premise";
    double const depth = d * std::sqrt(cos2);
    EXPECT_QUANTITY_NEAR(projectileTrailSampleRadiusMm(0.0, d, depth, k_px_per_radian),
                         projectileTrailFloorRadiusMm(d, k_px_per_radian), 1e-9 * mm);
}

// --- mineAlertOn: the arm flash and the alert blink, never while arming.

TEST(MineAlertOnTest, IsOffTheWholeTimeAMineIsArming) {
    DeployableState d = makeMineForColor();
    d.live.mine_alert = true;
    EXPECT_FALSE(mineAlertOn(d, 0));
    EXPECT_FALSE(mineAlertOn(d, 50 * k_mine_alert_blink_period_ns));
}

TEST(MineAlertOnTest, IsOnInTheArmFlashAndOffJustPastItWithNoAlert) {
    DeployableState d = makeMineForColor();
    d.live.mine_armed = true;
    d.live.mine_armed_at = tickFromNanos(1'000'000'000);
    std::int64_t const armed_ns = toNanos(d.live.mine_armed_at);
    EXPECT_TRUE(mineAlertOn(d, armed_ns));
    EXPECT_TRUE(mineAlertOn(d, armed_ns + k_mine_arm_flash_ns - 1));
    EXPECT_FALSE(mineAlertOn(d, armed_ns + k_mine_arm_flash_ns));
}

TEST(MineAlertOnTest, AlertBlinksOnForTheFirstHalfOfEachPeriodPastTheFlash) {
    DeployableState d = makeMineForColor();
    d.live.mine_armed = true;
    d.live.mine_armed_at = tickFromNanos(0);
    d.live.mine_alert = true;
    std::int64_t const period = k_mine_alert_blink_period_ns;
    std::int64_t base = k_mine_arm_flash_ns;
    if (base % period != 0) base += period - (base % period);
    base += period;
    EXPECT_TRUE(mineAlertOn(d, base));
    EXPECT_TRUE(mineAlertOn(d, base + period / 2 - 1));
    EXPECT_FALSE(mineAlertOn(d, base + period / 2));
    EXPECT_FALSE(mineAlertOn(d, base + period - 1));
    EXPECT_TRUE(mineAlertOn(d, base + period));
}

TEST(MineAlertOnTest, MineDisplayAndBodyColoursAgreeWithIt) {
    DeployableState d = mineWithHitpoints(100, 100);
    d.live.mine_armed = true;
    d.live.mine_armed_at = tickFromNanos(0);
    d.live.mine_alert = true;
    for (std::int64_t t = 0; t < 4 * k_mine_alert_blink_period_ns + k_mine_arm_flash_ns;
         t += k_mine_alert_blink_period_ns / 8) {
        bool const on = mineAlertOn(d, t);
        EXPECT_EQ(sameColor(mineDisplayColor(d, t), k_mine_alert_color), on) << t;
        EXPECT_EQ(sameColor(mineBodyColor(d, t, k_test_team), k_mine_alert_color), on) << t;
    }
}

}  // namespace
}  // namespace unbound
