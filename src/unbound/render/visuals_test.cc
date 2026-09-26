#include "src/unbound/render/visuals.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <optional>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "src/unbound/world/game_mode.hpp"
#include "src/unbound/world/structure_primitive.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/projectiles.hpp"

namespace unbound {
namespace {

// A default-constructed agent with the Light suit's own energy/armor maxima and a full arm pouch
// -- what a spawn factory gives a fresh body (PlayerState itself defaults all three to 0).
PlayerState freshAgent() {
    PlayerState state;
    state.vitals.energy = suit::describe(state.suit_type).energy;
    state.vitals.armor = suit::describe(state.suit_type).armor;
    state.arm.items_ready = suit::describe(state.suit_type).grenades;
    return state;
}

bool sameColor(SDL_FColor a, SDL_FColor b) {
    return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

TEST(WeaponColorTest, MeleeIsWhite) {
    SDL_FColor const c = weaponColor(weapon::WeaponType::k_melee);
    EXPECT_EQ(c.r, 1.0f);
    EXPECT_EQ(c.g, 1.0f);
    EXPECT_EQ(c.b, 1.0f);
    EXPECT_EQ(c.a, 1.0f);
}

// --- colorForProjectile / weaponColor / mineCoreColor: behavior of the color rule
// (unbound/common/weapon/weapons.hpp's weapon::color), not the RGB values. ---

SDL_FColor hueToColor(ProjectileHue const& hue) { return SDL_FColor{hue.r, hue.g, hue.b, 1.0f}; }

TEST(WeaponColorTest, AWeaponIsTheColourOfTheRoundsItFires) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        EXPECT_TRUE(sameColor(weaponColor(type), colorForProjectile(type))) << "weapon index " << i;
        EXPECT_EQ(weaponColor(type).a, 1.0f) << "weapon index " << i;
    }
}

TEST(WeaponColorTest, ShockLanceIsTheSharedShockHue) {
    EXPECT_TRUE(sameColor(weaponColor(weapon::WeaponType::k_shock_lance), hueToColor(k_shock_hue)));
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
                           colorForProjectile(weapon::WeaponType::k_impaler_ex_s)));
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
        EXPECT_TRUE(sameColor(mineCoreColor(payload), hueToColor(payloadHue(payload))))
            << "payload " << static_cast<int>(payload);
    }
}

TEST(MineCoreColorTest, ShockPayloadEqualsTheSharedShockHue) {
    EXPECT_TRUE(sameColor(mineCoreColor(weapon::PayloadType::k_shock), hueToColor(k_shock_hue)));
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

// --- mineDisplayColor (PLAN-mine-behaviour) ---------------------------------
// dark brown at rest/while arming, a red flash for k_mine_arm_flash_ns right after arming, then a
// red/brown blink at k_mine_alert_blink_period_ns while an agent is inside the capture radius.
// Exact colours are engineering choices (never pinned); the timed transitions ARE the contract.

DeployableState makeMineForColor() {
    DeployableState d;
    d.kind = DeployableKind::k_mine;
    return d;
}

TEST(MineDisplayColorTest, WhileArmingIsAlwaysBrownRegardlessOfElapsedTime) {
    DeployableState d = makeMineForColor();
    d.mine_armed = false;
    EXPECT_TRUE(sameColor(mineDisplayColor(d, 0), mineCoreColor(d.payload)));
    EXPECT_TRUE(sameColor(mineDisplayColor(d, 50 * k_mine_arm_flash_ns), mineCoreColor(d.payload)));
}

TEST(MineDisplayColorTest, FlashesRedWithinTheArmFlashWindowAfterArmingEvenWithNoAlert) {
    DeployableState d = makeMineForColor();
    d.mine_armed = true;
    d.mine_armed_at = tickFromNanos(1'000'000'000);
    d.mine_alert = false;
    std::int64_t const armed_at_ns = toNanos(d.mine_armed_at);
    EXPECT_TRUE(
        sameColor(mineDisplayColor(d, armed_at_ns + k_mine_arm_flash_ns / 2), k_mine_alert_color));
}

TEST(MineDisplayColorTest, ReturnsToBrownOncePastTheArmFlashWindowWithNoAlert) {
    DeployableState d = makeMineForColor();
    d.mine_armed = true;
    d.mine_armed_at = tickFromNanos(1'000'000'000);
    d.mine_alert = false;
    std::int64_t const armed_at_ns = toNanos(d.mine_armed_at);
    EXPECT_TRUE(sameColor(mineDisplayColor(d, armed_at_ns + k_mine_arm_flash_ns + 100'000'000),
                          mineCoreColor(d.payload)));
}

// Four points into the alert blink cycle -- start of a period (red), its midpoint (brown), the
// next period's own start (red again, confirming the blink actually repeats) and its own midpoint
// (brown) -- all comfortably past the arm flash window so only the alert blink is under test.
TEST(MineDisplayColorTest, AlertBlinksRedForTheFirstHalfOfEveryPeriodPastTheArmFlash) {
    DeployableState d = makeMineForColor();
    d.mine_armed = true;
    d.mine_armed_at = tickFromNanos(0);
    d.mine_alert = true;

    std::int64_t const period = k_mine_alert_blink_period_ns;
    std::int64_t base = k_mine_arm_flash_ns;
    if (base % period != 0) base += period - (base % period);
    base += period;  // comfortably clear of the flash window regardless of how it compares

    EXPECT_TRUE(sameColor(mineDisplayColor(d, base), k_mine_alert_color));
    EXPECT_TRUE(sameColor(mineDisplayColor(d, base + period / 2), mineCoreColor(d.payload)));
    EXPECT_TRUE(sameColor(mineDisplayColor(d, base + period), k_mine_alert_color));
    EXPECT_TRUE(
        sameColor(mineDisplayColor(d, base + period + period / 2), mineCoreColor(d.payload)));
}

// --- Beam trails (isBeamTrailProjectile/trailHeadAlphaForProjectile/beamTrailAlpha):
// PLAN-protector-arm-mines-findings item 0, the railgun's near-hitscan slug drawn as one fading
// beam segment instead of the general per-kind streak of intermediate samples. ---

TEST(IsBeamTrailProjectileTest, TrueOnlyForTheRailSlug) {
    EXPECT_TRUE(isBeamTrailProjectile(weapon::ProjectileType::k_rail_slug));
    EXPECT_FALSE(isBeamTrailProjectile(weapon::ProjectileType::k_bullet_light));
    EXPECT_FALSE(isBeamTrailProjectile(weapon::ProjectileType::k_disc));
    EXPECT_FALSE(isBeamTrailProjectile(weapon::ProjectileType::k_ball));
    EXPECT_FALSE(isBeamTrailProjectile(weapon::ProjectileType::k_grenade));
    EXPECT_FALSE(isBeamTrailProjectile(weapon::ProjectileType::k_mortar_shell));
}

// PLAN-rail-beam-visibility: the beam trail's own combined window is its hold-then-fade curve's
// own two pieces added together (trailWindowNsForProjectile's own \detail), NOT an independently
// re-pinned duration and, since the earlier PLAN-arm-alternatives version of this same relation
// happened to equal the railgun weapon's own fire_cooldown (1.5s, weapon_table.hpp), NOT that
// either -- that coincidence broke the moment the hold/fade split landed (1.3s + 0.2s is still
// 1.5s numerically, but nothing ties it to the weapon's cooldown any more).
TEST(TrailWindowNsForProjectileTest, RailSlugWindowIsTheBeamHoldPlusFadeConstants) {
    EXPECT_EQ(trailWindowNsForProjectile(weapon::ProjectileType::k_rail_slug),
              k_beam_hold_ns + k_beam_fade_ns);
}

// PLAN-shuriken-launcher: "flies flat and fast like the disc, so shares its trail window" -- a
// relation off the disc's own window, never a re-pinned duration.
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

// PLAN-rail-beam-visibility: beamTrailAlpha holds full head brightness for k_beam_hold_ns
// (including its own end), then fades linearly to 0 over the next k_beam_fade_ns -- not a single
// linear ramp over the whole window (trailWindowNsForProjectile's own combined value).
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

// --- beamSegment (2026-09-08 art-critic fix round 3): builds a beam trail's own drawn segment
// purely in world mm, both endpoints in the SAME frame -- start is the round's own muzzle
// (prev_position), end is start moved along normalize(velocity) by the round's own actual path
// length, never trusting position_at_despawn's own DIRECTION (round 2's own finding: a beam
// kind's collision resolution -- physics/projectile.cpp's map-edge wall clamp -- could leave the
// recorded position off the round's own straight line for a "nigh-hitscan" round; fixed at the
// source, but this builder stays defensive regardless).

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

// End-to-end: a railgun fired dead level at a 40m box through a real stepWorld tick lands within
// one grapple hook's own radius (the nearest "small tolerance" concept this codebase names,
// PLAN-arm-alternatives' own weapon::describe(weapon::ProjectileType::k_grapple_hook).radius) of
// the box's near face -- the physical ground truth beamSegment's own `position_at_despawn` argument
// is supposed to reproduce almost exactly (a structure hit is a clean swept-sphere stop, not the
// wall-clamp case above).
TEST(BeamSegmentTest, EndLiesWithinOneHookRadiusOfTheBoxFaceAtFortyMetresInAStepWorldFixture) {
    GameMap map;
    map.width_m = 200.0;
    map.depth_m = 200.0;
    map.cell_size_m = 100.0;
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {0.0f, 0.0f, 0.0f, 0.0f};
    layer.normals_xyz_m = {0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1};
    map.layers.push_back(layer);

    PlayerState agent = freshAgent();
    agent.suit_type = suit::SuitType::k_light;
    agent.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    agent.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_railgun;
    agent.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    agent.arm.item = ArmItem::k_weapon;

    Length const eye_height = eyePoint(agent).z;
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_x_mm = 40'000.0;
    box.center_y_mm = 0.0;
    box.center_z_mm = eye_height.numerical_value_in(mm);
    box.half_x_mm = 500.0;
    box.half_y_mm = 500.0;
    box.half_z_mm = 500.0;
    map.structures.push_back(box);

    WorldState world;
    world.constraint = freeHeading();
    world.agents.push_back(agent);

    PlayerInputState in;
    in.intents.select_slot = agent.slots.current;
    in.intents.aim_target = Vec3Point<ExactLength>{
        40'000 * mm, 0 * mm,
        exactLengthFromMm(
            static_cast<std::int64_t>(std::llround(eye_height.numerical_value_in(mm))))};
    in.intents.fire_held = true;
    in.intents.fire_pressed = true;

    WorldInput input;
    input.agent_inputs.push_back(in);
    WorldStepEvents events;
    world = stepWorld(world, input, map, nullptr, &events);

    ASSERT_EQ(events.fires.size(), 1u);
    ASSERT_EQ(world.projectiles.size(), 1u);
    ProjectileState const& round = world.projectiles.front();
    ASSERT_EQ(projectileBody(round), weapon::ProjectileType::k_rail_slug);

    Vec3<Length> const start{round.prev_position.x, round.prev_position.y, round.prev_position.z};
    Vec3<Length> const despawn_position{round.position.x, round.position.y, round.position.z};
    BeamSegment const segment = beamSegment(start, despawn_position, round.velocity);

    double const box_face_x_mm = box.center_x_mm - box.half_x_mm;
    double const tolerance_mm =
        weapon::describe(weapon::ProjectileType::k_grapple_hook).radius.numerical_value_in(mm);
    EXPECT_NEAR(segment.end.x.numerical_value_in(mm), box_face_x_mm, tolerance_mm);
    EXPECT_NEAR(segment.end.y.numerical_value_in(mm), box.center_y_mm, tolerance_mm);
    EXPECT_NEAR(segment.end.z.numerical_value_in(mm), box.center_z_mm, tolerance_mm);
}

// --- beamMuzzleFromFlight (PLAN-prenet-visual-fixes): recovers a beam-kind round's own muzzle
// from its flight state in the snapshot where a renderer first sees it -- prev_position minus
// velocity times the whole number of physics ticks named by age_ns (floored, negative treated as
// 0), independent of the firer's current pose. ---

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

// The fix's own point (see the plan's "relation to pin"): a synthetic round tagged with its own
// true muzzle M and velocity V, sampled n ticks after firing (so its prev_position is n ticks of
// straight flight downrange of M, exactly what a fresh WorldState snapshot would carry), recovers
// M when fed back through beamMuzzleFromFlight at age n ticks -- for n = 0, 1, 2 and 5.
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

TEST(TeamColorTest, SpawnZoneUnboundColorEqualsNoTeamHue) {
    EXPECT_EQ(k_spawn_zone_unbound_color.r, k_no_team_hue.r);
    EXPECT_EQ(k_spawn_zone_unbound_color.g, k_no_team_hue.g);
    EXPECT_EQ(k_spawn_zone_unbound_color.b, k_no_team_hue.b);
    EXPECT_EQ(k_spawn_zone_unbound_color.a, 1.0f);
}

// -- PLAN-tracer-visibility: mergeEndedRound and projectileTrailRadiusMm --------------------------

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

}  // namespace
}  // namespace unbound
