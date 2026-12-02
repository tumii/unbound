/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/tutorial/bots.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <set>
#include <vector>

#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/tutorial/course.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// tutorial/bots.hpp: the roster and the three pure cluster scripts (hover, pair, ring) driven on
// hand-built states per their \detail, plus the heavy's and the mediums' cycles run through a
// flat-floor GameServer.
namespace unbound::tutorial {
namespace {

Vec3Point<ExactLength> pointMm(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3Point<ExactLength>{exactLengthFromMm(x), exactLengthFromMm(y), exactLengthFromMm(z)};
}

#define EXPECT_POINT_EQ(expected, actual)             \
    do {                                              \
        EXPECT_QUANTITY_EQ((expected).x, (actual).x); \
        EXPECT_QUANTITY_EQ((expected).y, (actual).y); \
        EXPECT_QUANTITY_EQ((expected).z, (actual).z); \
    } while (false)

double mmOf(ExactLength v) { return static_cast<double>(toMillimeters(v)); }

double horizontalMm(Vec3Point<ExactLength> a, Vec3Point<ExactLength> b) {
    return std::hypot(mmOf(a.x - b.x), mmOf(a.y - b.y));
}

std::int32_t fullEnergy(suit::SuitType s) { return suit::describe(s).energy; }

// A living bot body of `s` with full energy, at (x, y, z) mm, at rest.
PlayerState botAt(suit::SuitType s, std::int64_t x, std::int64_t y, std::int64_t z, bool grounded) {
    PlayerState b;
    b.spawn.suit_type = s;
    b.live.vitals.energy = fullEnergy(s);
    b.live.vitals.armor = suit::describe(s).armor;
    b.live.body.position = pointMm(x, y, z);
    b.live.body.prev_position = b.live.body.position;
    b.live.body.grounded = grounded;
    return b;
}

void setVz(PlayerState* b, std::int64_t vz_mm_s) {
    b->live.body.velocity = Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), vz_mm_s * (mm / s)};
}

bool noKeys(PlayerInputState const& in) {
    PlayerInputState idle;
    return in.controls.move_left == idle.controls.move_left &&
           in.controls.move_right == idle.controls.move_right &&
           in.controls.move_forward == idle.controls.move_forward &&
           in.controls.move_back == idle.controls.move_back && !in.controls.jet_held &&
           in.controls.thrust_z == 0 && !in.controls.fire_held && !in.intents.jump_pressed &&
           !in.intents.dash_pressed && !in.intents.fire_pressed && !in.intents.melee_pressed &&
           !in.intents.throw_held;
}

bool isDefaultButTick(PlayerInputState const& in) {
    return noKeys(in) && in.controls.view_yaw == 0 && in.controls.view_pitch == 0 &&
           !in.controls.aim_target.has_value() && !in.controls.ski_held &&
           !in.controls.attach_held && !in.controls.laser_held && !in.intents.reload_pressed &&
           !in.intents.select_slot.has_value();
}

bool attacks(PlayerInputState const& in) {
    return in.intents.fire_pressed || in.controls.fire_held || in.intents.melee_pressed;
}

// The unsigned angle between two yaws, in yaw units [0, 32768].
int yawGap(std::uint16_t a, std::uint16_t b) {
    int const d = static_cast<std::uint16_t>(a - b);
    return std::min(d, 65536 - d);
}

TickPoint tickAt(std::int64_t n) { return tickFromNanos(n * k_physics_tick_ns); }

constexpr auto k_heavy = suit::SuitType::k_heavy;
constexpr auto k_medium = suit::SuitType::k_medium;
constexpr auto k_light = suit::SuitType::k_light;

// -- The roster -----------------------------------------------------------------------------------

TEST(ScriptedAgentsTest, TheBossComesFirstAndNeverRespawnsThenSixBotsThatDo) {
    EXPECT_EQ(k_scripted_agents[0].id, k_boss_agent_id);
    EXPECT_EQ(k_scripted_agents[0].respawn, RespawnPolicy::k_never);
    std::set<std::uint64_t> ids;
    for (ScriptedAgent const& a : k_scripted_agents) {
        EXPECT_TRUE(ids.insert(a.id).second) << a.id;
        EXPECT_TRUE(validateLoadout(a.loadout)) << a.name;
    }
    for (std::size_t i = 1; i < k_scripted_agents.size(); ++i) {
        EXPECT_EQ(k_scripted_agents[i].respawn, RespawnPolicy::k_after_delay) << i;
    }
}

TEST(ScriptedAgentsTest, TheBotsAreOneHeavyTwoMediumsAndThreeLightsOnTheirZones) {
    EXPECT_EQ(k_scripted_agents[1].id, k_bot_heavy_id);
    EXPECT_EQ(k_scripted_agents[1].loadout.suit, k_heavy);
    EXPECT_EQ(k_scripted_agents[1].anchor_zone, k_bot_heavy_zone_name);
    EXPECT_EQ(k_scripted_agents[2].id, k_bot_medium_id);
    EXPECT_EQ(k_scripted_agents[3].id, k_bot_medium_id + 1);
    EXPECT_EQ(k_scripted_agents[2].anchor_zone, k_bot_medium_a_zone_name);
    EXPECT_EQ(k_scripted_agents[3].anchor_zone, k_bot_medium_b_zone_name);
    for (std::size_t i = 2; i <= 3; ++i) EXPECT_EQ(k_scripted_agents[i].loadout.suit, k_medium);
    for (std::size_t i = 4; i <= 6; ++i) {
        EXPECT_EQ(k_scripted_agents[i].id, k_bot_light_id + (i - 4));
        EXPECT_EQ(k_scripted_agents[i].loadout.suit, k_light);
        EXPECT_EQ(k_scripted_agents[i].anchor_zone, k_bot_ring_zone_name);
    }
}

TEST(ScriptedAgentsTest, OnlyTheHeavyCarriesTheProtectorAndEveryBotCarriesNoGun) {
    using W = weapon::WeaponType;
    for (std::size_t i = 1; i < k_scripted_agents.size(); ++i) {
        auto const& w = k_scripted_agents[i].loadout.weapons;
        EXPECT_EQ(w[0], W::k_sword) << i;
        for (std::size_t slot = 1; slot + 1 < w.size(); ++slot) EXPECT_EQ(w[slot], W::k_none) << i;
        EXPECT_EQ(w.back(), i == 1 ? W::k_protector : W::k_none) << i;
    }
    EXPECT_EQ(meleeOnlyLoadout(k_medium).suit, k_medium);
}

// -- ringPoint and the generator ----------------------------------------------------------------

TEST(RingPointTest, PointsLieOnTheRingAtSixtyDegreeStepsAndWrap) {
    Vec3Point<ExactLength> const c = pointMm(1000, -2000, 777);
    EXPECT_POINT_EQ(pointMm(1000 + k_ring_radius_mm, -2000, 777), ringPoint(c, 0));
    EXPECT_POINT_EQ(pointMm(1000 - k_ring_radius_mm, -2000, 777), ringPoint(c, 3));
    EXPECT_POINT_EQ(ringPoint(c, 0), ringPoint(c, k_ring_points));
    for (std::uint8_t k = 0; k < k_ring_points; ++k) {
        Vec3Point<ExactLength> const p = ringPoint(c, k);
        EXPECT_NEAR(horizontalMm(p, c), static_cast<double>(k_ring_radius_mm), 1.0) << int{k};
        EXPECT_QUANTITY_EQ(c.z, p.z) << int{k};
    }
    // Counter-clockwise from +x: point 1 lies at +y of the centre, point 4 at -y.
    EXPECT_GT(mmOf(ringPoint(c, 1).y), mmOf(c.y));
    EXPECT_LT(mmOf(ringPoint(c, 4).y), mmOf(c.y));
}

TEST(NextRingDrawTest, FollowsTheDocumentedCongruence) {
    std::uint32_t seed = 12345;
    for (int i = 0; i < 10; ++i) {
        std::uint32_t const before = seed;
        std::uint32_t const expected =
            static_cast<std::uint32_t>((1103515245ULL * before + 12345ULL) % (1ULL << 31));
        std::uint32_t const draw = nextRingDraw(&seed);
        EXPECT_EQ(seed, expected);
        EXPECT_EQ(draw, expected >> 16);
    }
}

TEST(MakeRingScriptTest, AFreshScriptStartsAtZeroTwoFourWithACountdownInTheWindow) {
    RingScript const r = makeRingScript();
    EXPECT_EQ(r.targets, (std::array<std::uint8_t, 3>{0, 2, 4}));
    EXPECT_EQ(r.last_dasher, -1);
    EXPECT_EQ(r.last_direction, -1);
    EXPECT_GE(r.next_dash_ticks, k_dash_min_ticks);
    EXPECT_LE(r.next_dash_ticks, k_dash_max_ticks);
    std::uint32_t seed = k_ring_seed;
    std::uint32_t const draw = nextRingDraw(&seed);
    EXPECT_EQ(r.seed, seed);
    EXPECT_EQ(r.next_dash_ticks,
              k_dash_min_ticks +
                  static_cast<std::int32_t>(
                      draw % static_cast<std::uint32_t>(k_dash_max_ticks - k_dash_min_ticks + 1)));
}

// -- hoverInput -----------------------------------------------------------------------------------

Vec3Point<ExactLength> const k_anchor = pointMm(0, 0, 0);
Vec3Point<ExactLength> const k_target = pointMm(3000, 0, 0);

TEST(HoverInputTest, StampsTheTickItIsCalledFor) {
    PlayerState const heavy = botAt(k_heavy, 0, 0, 0, true);
    HoverScript script;
    EXPECT_EQ(hoverInput(heavy, k_anchor, k_target, tickAt(42), &script).controls.tick, tickAt(42));
}

TEST(HoverInputTest, AtRestAtFullEnergyItLaunchesWithAJumpThenClimbs) {
    PlayerState heavy = botAt(k_heavy, 0, 0, 0, true);
    HoverScript script;
    PlayerInputState const first = hoverInput(heavy, k_anchor, k_target, tickAt(0), &script);
    EXPECT_TRUE(first.intents.jump_pressed);
    EXPECT_EQ(script.stage, HoverStage::k_launch);
    heavy.live.body.grounded = false;
    setVz(&heavy, 3000);
    for (int t = 1; t < k_hover_climb_ticks; ++t) {
        PlayerInputState const in = hoverInput(heavy, k_anchor, k_target, tickAt(t), &script);
        EXPECT_FALSE(in.intents.jump_pressed) << t;
        EXPECT_TRUE(in.controls.jet_held) << t;
        EXPECT_EQ(in.controls.thrust_z, 1) << t;
    }
    for (int t = k_hover_climb_ticks; t < 2 * k_hover_climb_ticks; ++t) {
        (void)hoverInput(heavy, k_anchor, k_target, tickAt(t), &script);
    }
    EXPECT_EQ(script.stage, HoverStage::k_hover);
}

TEST(HoverInputTest, AtRestBelowFullEnergyItWaits) {
    PlayerState heavy = botAt(k_heavy, 0, 0, 0, true);
    heavy.live.vitals.energy = fullEnergy(k_heavy) - 1;
    HoverScript script;
    EXPECT_TRUE(noKeys(hoverInput(heavy, k_anchor, k_target, tickAt(0), &script)));
    EXPECT_EQ(script.stage, HoverStage::k_rest);
}

TEST(HoverInputTest, AtRestNotGroundedItHoldsNoKeys) {
    PlayerState const heavy = botAt(k_heavy, 5000, 0, 2000, false);
    HoverScript script;
    EXPECT_TRUE(noKeys(hoverInput(heavy, k_anchor, k_target, tickAt(0), &script)));
    EXPECT_EQ(script.stage, HoverStage::k_rest);
}

TEST(HoverInputTest, HoverHoldsTheJetWithZeroThrustUnlessStillRising) {
    PlayerState heavy = botAt(k_heavy, 0, 0, 4000, false);
    HoverScript script{.stage = HoverStage::k_hover};
    setVz(&heavy, 0);
    PlayerInputState const holding = hoverInput(heavy, k_anchor, k_target, tickAt(0), &script);
    EXPECT_TRUE(holding.controls.jet_held);
    EXPECT_EQ(holding.controls.thrust_z, 0);
    EXPECT_FALSE(holding.intents.jump_pressed);
    setVz(&heavy, -500);
    PlayerInputState const sinking = hoverInput(heavy, k_anchor, k_target, tickAt(1), &script);
    EXPECT_TRUE(sinking.controls.jet_held);
    EXPECT_EQ(sinking.controls.thrust_z, 0);
    setVz(&heavy, 500);
    EXPECT_TRUE(noKeys(hoverInput(heavy, k_anchor, k_target, tickAt(2), &script)));
    EXPECT_EQ(script.stage, HoverStage::k_hover);
}

TEST(HoverInputTest, AnEmptyHoverReleasesAndFallsUntilGrounded) {
    PlayerState heavy = botAt(k_heavy, 0, 0, 4000, false);
    heavy.live.vitals.energy =
        static_cast<std::int32_t>(std::floor(k_bot_empty_fraction * fullEnergy(k_heavy)));
    HoverScript script{.stage = HoverStage::k_hover};
    EXPECT_TRUE(noKeys(hoverInput(heavy, k_anchor, k_target, tickAt(0), &script)));
    EXPECT_EQ(script.stage, HoverStage::k_fall);
    setVz(&heavy, -8000);
    EXPECT_TRUE(noKeys(hoverInput(heavy, k_anchor, k_target, tickAt(1), &script)));
    EXPECT_EQ(script.stage, HoverStage::k_fall);
    heavy.live.body.grounded = true;
    setVz(&heavy, 0);
    EXPECT_TRUE(noKeys(hoverInput(heavy, k_anchor, k_target, tickAt(2), &script)));
    EXPECT_EQ(script.stage, HoverStage::k_rest);
}

TEST(HoverInputTest, AboveTheEmptyShareTheHoverGoesOn) {
    PlayerState heavy = botAt(k_heavy, 0, 0, 4000, false);
    heavy.live.vitals.energy =
        static_cast<std::int32_t>(std::floor(k_bot_empty_fraction * fullEnergy(k_heavy))) + 2;
    HoverScript script{.stage = HoverStage::k_hover};
    EXPECT_TRUE(hoverInput(heavy, k_anchor, k_target, tickAt(0), &script).controls.jet_held);
    EXPECT_EQ(script.stage, HoverStage::k_hover);
}

TEST(HoverInputTest, OffItsAnchorAtRestItWalksHomeFacingTheAnchor) {
    HoverScript script;
    std::int64_t const far = 2 * k_bot_home_radius_mm;
    PlayerInputState const east =
        hoverInput(botAt(k_heavy, far, 0, 0, true), k_anchor, k_target, tickAt(0), &script);
    PlayerInputState const west =
        hoverInput(botAt(k_heavy, -far, 0, 0, true), k_anchor, k_target, tickAt(0), &script);
    PlayerInputState const north =
        hoverInput(botAt(k_heavy, 0, far, 0, true), k_anchor, k_target, tickAt(0), &script);
    for (PlayerInputState const* in : {&east, &west, &north}) {
        EXPECT_TRUE(in->controls.move_forward);
        EXPECT_FALSE(in->intents.jump_pressed);
        EXPECT_FALSE(in->controls.jet_held);
    }
    EXPECT_EQ(script.stage, HoverStage::k_rest);
    EXPECT_NEAR(yawGap(east.controls.view_yaw, west.controls.view_yaw), 32768, 2);
    EXPECT_NEAR(yawGap(west.controls.view_yaw, north.controls.view_yaw), 16384, 2);
}

TEST(HoverInputTest, InsideTheHomeRadiusAtFullEnergyItLaunchesInsteadOfWalking) {
    HoverScript script;
    PlayerInputState const in = hoverInput(botAt(k_heavy, k_bot_home_radius_mm / 2, 0, 0, true),
                                           k_anchor, k_target, tickAt(0), &script);
    EXPECT_TRUE(in.intents.jump_pressed);
    EXPECT_FALSE(in.controls.move_forward);
}

TEST(HoverInputTest, APendingProtectorGivesExactlyOneThrowTickAimedAtTheTarget) {
    PlayerState const heavy = botAt(k_heavy, 0, 0, 0, true);
    HoverScript script{.protector_pending = true};
    PlayerInputState const place = hoverInput(heavy, k_anchor, k_target, tickAt(0), &script);
    EXPECT_TRUE(place.intents.throw_held);
    ASSERT_TRUE(place.controls.aim_target.has_value());
    EXPECT_POINT_EQ(k_target, *place.controls.aim_target);
    EXPECT_FALSE(place.intents.jump_pressed);
    EXPECT_FALSE(script.protector_pending);
    // The target lies toward +x: the same yaw as walking home from the -x side.
    HoverScript walker;
    PlayerInputState const toward_plus_x =
        hoverInput(botAt(k_heavy, -2 * k_bot_home_radius_mm, 0, 0, true), k_anchor, k_target,
                   tickAt(0), &walker);
    EXPECT_LE(yawGap(place.controls.view_yaw, toward_plus_x.controls.view_yaw), 2);
    for (int t = 1; t < 50; ++t) {
        EXPECT_FALSE(hoverInput(heavy, k_anchor, k_target, tickAt(t), &script).intents.throw_held)
            << t;
    }
}

TEST(HoverInputTest, APendingProtectorWaitsWhileAirborne) {
    PlayerState heavy = botAt(k_heavy, 0, 0, 3000, false);
    HoverScript script{.stage = HoverStage::k_hover, .protector_pending = true};
    EXPECT_FALSE(hoverInput(heavy, k_anchor, k_target, tickAt(0), &script).intents.throw_held);
    EXPECT_TRUE(script.protector_pending);
    script.stage = HoverStage::k_fall;
    heavy.live.body.grounded = true;
    heavy.live.vitals.energy = 0;
    EXPECT_TRUE(hoverInput(heavy, k_anchor, k_target, tickAt(1), &script).intents.throw_held);
    EXPECT_FALSE(script.protector_pending);
}

TEST(HoverInputTest, NeverAttacksInAnyStageAndIsDeterministic) {
    std::vector<PlayerState> states;
    for (bool grounded : {true, false}) {
        for (std::int32_t energy : {0, fullEnergy(k_heavy) / 2, fullEnergy(k_heavy)}) {
            for (std::int64_t vz : {-7000, 0, 3000}) {
                for (std::int64_t x : {std::int64_t{0}, 4 * k_bot_home_radius_mm}) {
                    PlayerState b = botAt(k_heavy, x, 0, grounded ? 0 : 3000, grounded);
                    b.live.vitals.energy = energy;
                    setVz(&b, vz);
                    states.push_back(b);
                }
            }
        }
    }
    for (HoverStage stage :
         {HoverStage::k_rest, HoverStage::k_launch, HoverStage::k_hover, HoverStage::k_fall}) {
        for (bool pending : {false, true}) {
            for (PlayerState const& b : states) {
                HoverScript a{.stage = stage, .protector_pending = pending};
                HoverScript c = a;
                PlayerInputState const in = hoverInput(b, k_anchor, k_target, tickAt(5), &a);
                PlayerInputState const again = hoverInput(b, k_anchor, k_target, tickAt(5), &c);
                EXPECT_FALSE(attacks(in));
                EXPECT_EQ(in.controls.jet_held, again.controls.jet_held);
                EXPECT_EQ(in.intents.jump_pressed, again.intents.jump_pressed);
                EXPECT_EQ(in.intents.throw_held, again.intents.throw_held);
                EXPECT_EQ(in.controls.view_yaw, again.controls.view_yaw);
                EXPECT_EQ(a.stage, c.stage);
                EXPECT_EQ(a.stage_ticks, c.stage_ticks);
            }
        }
    }
}

// -- pairInputs -----------------------------------------------------------------------------------

Vec3Point<ExactLength> const k_anchor_a = pointMm(-4000, 0, 0);
Vec3Point<ExactLength> const k_anchor_b = pointMm(4000, 0, 0);

TEST(PairInputsTest, OnlyTheActiveMediumLaunches) {
    PlayerState const a = botAt(k_medium, -4000, 0, 0, true);
    PlayerState const b = botAt(k_medium, 4000, 0, 0, true);
    PairScript script;
    auto const in = pairInputs(&a, &b, k_anchor_a, k_anchor_b, tickAt(7), &script);
    EXPECT_TRUE(in[0].intents.jump_pressed);
    EXPECT_TRUE(in[0].controls.jet_held);
    EXPECT_EQ(in[0].controls.thrust_z, 1);
    EXPECT_TRUE(noKeys(in[1]));
    EXPECT_EQ(in[0].controls.tick, tickAt(7));
    EXPECT_EQ(in[1].controls.tick, tickAt(7));
    EXPECT_EQ(script.active, 0);
    EXPECT_EQ(script.stage, PairStage::k_launch);
}

TEST(PairInputsTest, TheClimbJetsUntilTheReserveThenFalls) {
    PlayerState a = botAt(k_medium, -4000, 0, 2000, false);
    PlayerState const b = botAt(k_medium, 4000, 0, 0, true);
    PairScript script{.active = 0, .stage = PairStage::k_launch, .stage_ticks = 5};
    setVz(&a, 4000);
    auto const climbing = pairInputs(&a, &b, k_anchor_a, k_anchor_b, tickAt(0), &script);
    EXPECT_TRUE(climbing[0].controls.jet_held);
    EXPECT_EQ(climbing[0].controls.thrust_z, 1);
    EXPECT_FALSE(climbing[0].intents.jump_pressed);
    EXPECT_EQ(script.stage, PairStage::k_launch);
    a.live.vitals.energy =
        static_cast<std::int32_t>(std::floor(k_pair_climb_reserve_fraction * fullEnergy(k_medium)));
    auto const spent = pairInputs(&a, &b, k_anchor_a, k_anchor_b, tickAt(1), &script);
    EXPECT_EQ(script.stage, PairStage::k_fall);
    EXPECT_FALSE(spent[0].intents.jump_pressed);
    EXPECT_TRUE(noKeys(spent[1]));
}

TEST(PairInputsTest, TheFallBrakesOnlyLowAndFast) {
    PlayerState const b = botAt(k_medium, 4000, 0, 0, true);
    auto brake_at = [&](std::int64_t height_mm, std::int64_t vz) {
        PlayerState a = botAt(k_medium, -4000, 0, height_mm, false);
        a.live.vitals.energy = fullEnergy(k_medium) / 2;
        setVz(&a, vz);
        PairScript script{.active = 0, .stage = PairStage::k_fall};
        auto const in = pairInputs(&a, &b, k_anchor_a, k_anchor_b, tickAt(0), &script);
        EXPECT_EQ(script.active, 0);
        return in[0].controls.jet_held && in[0].controls.thrust_z == 1;
    };
    EXPECT_TRUE(brake_at(k_brake_height_mm / 2, -k_brake_speed_mm_s));
    EXPECT_TRUE(brake_at(k_brake_height_mm / 2, -2 * k_brake_speed_mm_s));
    EXPECT_FALSE(brake_at(k_brake_height_mm / 2, -k_brake_speed_mm_s / 2));
    EXPECT_FALSE(brake_at(2 * k_brake_height_mm, -2 * k_brake_speed_mm_s));
    EXPECT_FALSE(brake_at(k_brake_height_mm / 2, 1000));
}

TEST(PairInputsTest, LandingHandsOverAndTheOtherLaunchesNext) {
    PlayerState const a = botAt(k_medium, -4000, 0, 0, true);
    PlayerState const b = botAt(k_medium, 4000, 0, 0, true);
    PairScript script{.active = 0, .stage = PairStage::k_fall};
    auto const landing = pairInputs(&a, &b, k_anchor_a, k_anchor_b, tickAt(0), &script);
    EXPECT_EQ(script.active, 1);
    EXPECT_FALSE(landing[0].intents.jump_pressed);
    auto const next = pairInputs(&a, &b, k_anchor_a, k_anchor_b, tickAt(1), &script);
    EXPECT_TRUE(landing[1].intents.jump_pressed || next[1].intents.jump_pressed);
    EXPECT_FALSE(next[0].intents.jump_pressed);
    EXPECT_FALSE(next[0].controls.jet_held);
}

TEST(PairInputsTest, ADisplacedActiveMediumWalksHomeBeforeLaunching) {
    std::int64_t const off = 2 * k_bot_home_radius_mm;
    PlayerState const a = botAt(k_medium, -4000, off, 0, true);
    PlayerState const b = botAt(k_medium, 4000, 0, 0, true);
    PairScript script;
    auto const in = pairInputs(&a, &b, k_anchor_a, k_anchor_b, tickAt(0), &script);
    EXPECT_TRUE(in[0].controls.move_forward);
    EXPECT_FALSE(in[0].intents.jump_pressed);
    EXPECT_EQ(script.stage, PairStage::k_home);
}

TEST(PairInputsTest, ADisplacedInactiveMediumWalksHomeOtherwiseHoldsStill) {
    PlayerState const a = botAt(k_medium, -4000, 0, 3000, false);
    PlayerState const b_home = botAt(k_medium, 4000, 0, 0, true);
    PlayerState const b_off = botAt(k_medium, 4000 + 2 * k_bot_home_radius_mm, 0, 0, true);
    PairScript s1{.active = 0, .stage = PairStage::k_fall};
    PairScript s2 = s1;
    auto const still = pairInputs(&a, &b_home, k_anchor_a, k_anchor_b, tickAt(0), &s1);
    auto const walk = pairInputs(&a, &b_off, k_anchor_a, k_anchor_b, tickAt(0), &s2);
    EXPECT_TRUE(noKeys(still[1]));
    EXPECT_TRUE(walk[1].controls.move_forward);
    EXPECT_FALSE(walk[1].intents.jump_pressed);
    EXPECT_FALSE(walk[1].controls.jet_held);
}

TEST(PairInputsTest, ANullActiveMediumLeavesTheOtherActive) {
    PlayerState const b = botAt(k_medium, 4000, 0, 0, true);
    PairScript script{.active = 0, .stage = PairStage::k_launch, .stage_ticks = 3};
    auto const in = pairInputs(nullptr, &b, k_anchor_a, k_anchor_b, tickAt(9), &script);
    EXPECT_EQ(script.active, 1);
    EXPECT_TRUE(isDefaultButTick(in[0]));
    EXPECT_EQ(in[0].controls.tick, tickAt(9));
    // b is grounded at its anchor: it becomes active at home and so launches now or next tick.
    auto const next = pairInputs(nullptr, &b, k_anchor_a, k_anchor_b, tickAt(10), &script);
    EXPECT_TRUE(in[1].intents.jump_pressed || next[1].intents.jump_pressed);
    EXPECT_EQ(script.active, 1);
}

TEST(PairInputsTest, NeverAttacksOrThrows) {
    for (PairStage stage : {PairStage::k_home, PairStage::k_launch, PairStage::k_fall}) {
        for (bool grounded : {true, false}) {
            for (std::int64_t vz : {-9000, 0, 4000}) {
                PlayerState a = botAt(k_medium, -4000, 0, grounded ? 0 : 3000, grounded);
                PlayerState b = botAt(k_medium, 7000, 0, 0, true);
                setVz(&a, vz);
                for (std::uint8_t active : {0, 1}) {
                    PairScript script{.active = active, .stage = stage};
                    for (auto const& in :
                         pairInputs(&a, &b, k_anchor_a, k_anchor_b, tickAt(0), &script)) {
                        EXPECT_FALSE(attacks(in));
                        EXPECT_FALSE(in.intents.throw_held);
                    }
                }
            }
        }
    }
}

// -- ringInputs -----------------------------------------------------------------------------------

Vec3Point<ExactLength> const k_ring_centre = pointMm(0, 0, 0);

PlayerState lightAtRingPoint(std::uint8_t k, std::int64_t dx_mm) {
    Vec3Point<ExactLength> const p = ringPoint(k_ring_centre, k);
    return botAt(k_light, toMillimeters(p.x) + dx_mm, toMillimeters(p.y), 0, true);
}

TEST(RingInputsTest, ALightWithinReachOfItsPointAdvancesToTheNext) {
    // Point 0 is at +x of the centre: an x offset is a pure horizontal distance to it.
    std::array<PlayerState, 3> lights = {lightAtRingPoint(0, k_ring_reach_mm - 1),
                                         lightAtRingPoint(2, k_ring_reach_mm + 1),
                                         lightAtRingPoint(4, 0)};
    RingScript script = makeRingScript();
    auto const in =
        ringInputs({&lights[0], &lights[1], &lights[2]}, k_ring_centre, tickAt(3), &script);
    EXPECT_EQ(script.targets[0], 1);
    EXPECT_EQ(script.targets[1], 2);
    EXPECT_EQ(script.targets[2], 5);
    for (auto const& i : in) {
        EXPECT_TRUE(i.controls.move_forward);
        EXPECT_EQ(i.controls.tick, tickAt(3));
    }
}

TEST(RingInputsTest, TheLastPointWrapsToTheFirst) {
    std::array<PlayerState, 3> lights = {lightAtRingPoint(5, 0), lightAtRingPoint(2, 3000),
                                         lightAtRingPoint(4, 3000)};
    RingScript script = makeRingScript();
    script.targets = {5, 2, 4};
    (void)ringInputs({&lights[0], &lights[1], &lights[2]}, k_ring_centre, tickAt(0), &script);
    EXPECT_EQ(script.targets[0], 0);
}

TEST(RingInputsTest, EachLightPassesAllSixPointsInOrderWhenMovedAlongTheRing) {
    RingScript script = makeRingScript();
    std::array<std::uint8_t, 3> const start = script.targets;
    for (std::uint8_t step = 0; step < k_ring_points; ++step) {
        std::array<PlayerState, 3> lights;
        for (std::size_t i = 0; i < 3; ++i) lights[i] = lightAtRingPoint(script.targets[i], 0);
        std::array<std::uint8_t, 3> const before = script.targets;
        (void)ringInputs({&lights[0], &lights[1], &lights[2]}, k_ring_centre, tickAt(step),
                         &script);
        for (std::size_t i = 0; i < 3; ++i) {
            EXPECT_EQ(script.targets[i], (before[i] + 1) % k_ring_points) << i;
        }
    }
    EXPECT_EQ(script.targets, start);
}

TEST(RingInputsTest, ALightRunsTowardItsTargetPoint) {
    // Light 0 targets point 0 (+x of the centre) from the centre's -x side, light 1 point 3
    // (-x) from the +x side: their yaws differ by half a turn.
    RingScript script = makeRingScript();
    script.targets = {0, 3, 4};
    std::array<PlayerState, 3> lights = {botAt(k_light, -3000, 0, 0, true),
                                         botAt(k_light, 3000, 0, 0, true),
                                         lightAtRingPoint(4, 3000)};
    auto const in =
        ringInputs({&lights[0], &lights[1], &lights[2]}, k_ring_centre, tickAt(0), &script);
    EXPECT_NEAR(yawGap(in[0].controls.view_yaw, in[1].controls.view_yaw), 32768, 2);
}

// The direction index a dash input encodes: 0 forward, 1 forward-left, 2 forward-right, + 3 up.
int dashDirection(PlayerInputState const& in) {
    int const side = in.controls.move_left ? 1 : in.controls.move_right ? 2 : 0;
    bool const up = in.controls.jet_held && in.controls.thrust_z == 1;
    return side + (up ? 3 : 0);
}

struct DashRecord {
    int dasher;
    int direction;
};

// Runs the ring script over `ticks` with the lights parked at their start points; null entries
// in `dead` are passed as null.
std::vector<DashRecord> runRing(std::int32_t ticks, std::array<bool, 3> dead = {}) {
    std::array<PlayerState, 3> lights = {lightAtRingPoint(0, 3000), lightAtRingPoint(2, 3000),
                                         lightAtRingPoint(4, 3000)};
    RingScript script = makeRingScript();
    std::vector<DashRecord> dashes;
    for (std::int32_t t = 0; t < ticks; ++t) {
        std::array<PlayerState const*, 3> ptrs{};
        for (std::size_t i = 0; i < 3; ++i) ptrs[i] = dead[i] ? nullptr : &lights[i];
        auto const in = ringInputs(ptrs, k_ring_centre, tickAt(t), &script);
        int dashers = 0;
        for (std::size_t i = 0; i < 3; ++i) {
            EXPECT_FALSE(attacks(in[i]));
            EXPECT_FALSE(in[i].intents.throw_held);
            if (dead[i]) EXPECT_TRUE(isDefaultButTick(in[i])) << t;
            if (!in[i].intents.dash_pressed) continue;
            ++dashers;
            dashes.push_back({static_cast<int>(i), dashDirection(in[i])});
        }
        EXPECT_LE(dashers, 1) << t;
    }
    return dashes;
}

TEST(RingInputsTest, OverSixThousandTicksTheGroupDashesTwentyToFortyFiveTimes) {
    std::vector<DashRecord> const dashes = runRing(6000);
    EXPECT_GE(dashes.size(), 20u);
    EXPECT_LE(dashes.size(), 45u);
}

TEST(RingInputsTest, NoTwoConsecutiveDashesShareADasherOrADirection) {
    std::vector<DashRecord> const dashes = runRing(6000);
    for (std::size_t i = 1; i < dashes.size(); ++i) {
        EXPECT_NE(dashes[i].dasher, dashes[i - 1].dasher) << i;
        EXPECT_NE(dashes[i].direction, dashes[i - 1].direction) << i;
    }
}

TEST(RingInputsTest, EveryDirectionOccurs) {
    std::set<int> directions;
    for (DashRecord const& d : runRing(6000)) directions.insert(d.direction);
    EXPECT_EQ(directions.size(), std::size_t{k_dash_directions});
}

TEST(RingInputsTest, NullLightsNeverDash) {
    for (DashRecord const& d : runRing(6000, {false, true, false})) EXPECT_NE(d.dasher, 1);
}

TEST(RingInputsTest, ANullLightKeepsItsTarget) {
    std::array<PlayerState, 3> lights = {lightAtRingPoint(0, 0), lightAtRingPoint(2, 0),
                                         lightAtRingPoint(4, 0)};
    RingScript script = makeRingScript();
    (void)ringInputs({&lights[0], nullptr, &lights[2]}, k_ring_centre, tickAt(0), &script);
    EXPECT_EQ(script.targets[1], 2);
}

TEST(RingInputsTest, TwoRunsFromAFreshScriptGiveIdenticalInputs) {
    std::array<PlayerState, 3> lights = {lightAtRingPoint(0, 2500), lightAtRingPoint(2, 900),
                                         botAt(k_light, 100, -200, 0, false)};
    RingScript a = makeRingScript();
    RingScript b = makeRingScript();
    for (std::int32_t t = 0; t < 2000; ++t) {
        auto const ia =
            ringInputs({&lights[0], &lights[1], &lights[2]}, k_ring_centre, tickAt(t), &a);
        auto const ib =
            ringInputs({&lights[0], &lights[1], &lights[2]}, k_ring_centre, tickAt(t), &b);
        for (std::size_t i = 0; i < 3; ++i) {
            ASSERT_EQ(ia[i].controls.view_yaw, ib[i].controls.view_yaw) << t;
            ASSERT_EQ(ia[i].controls.move_forward, ib[i].controls.move_forward) << t;
            ASSERT_EQ(ia[i].controls.move_left, ib[i].controls.move_left) << t;
            ASSERT_EQ(ia[i].controls.move_right, ib[i].controls.move_right) << t;
            ASSERT_EQ(ia[i].controls.jet_held, ib[i].controls.jet_held) << t;
            ASSERT_EQ(ia[i].intents.dash_pressed, ib[i].intents.dash_pressed) << t;
        }
        ASSERT_EQ(a.targets, b.targets) << t;
        ASSERT_EQ(a.seed, b.seed) << t;
        ASSERT_EQ(a.next_dash_ticks, b.next_dash_ticks) << t;
    }
}

// -- Cycles on a flat floor through GameServer::tick() ----------------------------------------

GameServer flatServer() {
    GameServer server(flatFloor(), Slice{}, 64);
    server.setConstraint(freeHeading());
    return server;
}

// A spawned body of `loadout` with its feet on the flat floor (z = 0) at (x, y), no hold.
PlayerState spawnOnFloor(Loadout const& loadout, std::uint64_t id, double x, double y) {
    PlayerState s = makeSpawnStateOnSurface(x, y, -k_spawn_height_above_ground_mm, loadout, 0 * ns);
    s.spawn.agent_id = id;
    return s;
}

std::optional<PlayerState> agentOf(GameServer const& server, std::uint64_t id) {
    for (PlayerState const& a : server.state().agents) {
        if (a.spawn.agent_id == id) return a;
    }
    return std::nullopt;
}

TEST(HoverCycleTest, TheHeavyFromRestClimbsHoversFallsRestsAndRepeats) {
    GameServer server = flatServer();
    server.resetAgent(k_bot_heavy_id, spawnOnFloor(k_bot_heavy_loadout, k_bot_heavy_id, 0, 0));
    HoverScript script;
    std::vector<HoverStage> stages;
    double peak_mm = 0;
    int launches = 0;
    bool grounded_in_hover = false;
    double launch_z_mm = 0;
    double max_rise_mm = 0;
    for (int t = 0; t < 20000 && launches < 3; ++t) {
        std::optional<PlayerState> const heavy = agentOf(server, k_bot_heavy_id);
        ASSERT_TRUE(heavy.has_value()) << t;
        HoverStage const before = script.stage;
        PlayerInputState const in =
            hoverInput(*heavy, k_anchor, k_target, server.state().tick, &script);
        EXPECT_FALSE(attacks(in));
        if (before != HoverStage::k_launch && script.stage == HoverStage::k_launch) {
            ++launches;
            launch_z_mm = mmOf(heavy->live.body.position.z);
        }
        if (launches > 0) {
            max_rise_mm = std::max(max_rise_mm, mmOf(heavy->live.body.position.z) - launch_z_mm);
        }
        if (stages.empty() || stages.back() != script.stage) stages.push_back(script.stage);
        if (script.stage == HoverStage::k_hover && heavy->live.body.grounded) {
            grounded_in_hover = true;
        }
        peak_mm = std::max(peak_mm, mmOf(heavy->live.body.position.z));
        server.setInput(k_bot_heavy_id, in);
        server.tick();
        for (FireEvent const& f : server.events().fires) EXPECT_NE(f.owner, k_bot_heavy_id);
        for (MeleeSwingEvent const& m : server.events().melee_swings) {
            EXPECT_NE(m.owner, k_bot_heavy_id);
        }
    }
    EXPECT_GE(launches, 3);
    EXPECT_FALSE(grounded_in_hover);
    EXPECT_GT(peak_mm, 1000.0);
    EXPECT_LT(max_rise_mm, 6000.0);
    // The first cycle runs through every stage in order.
    std::vector<HoverStage> const cycle = {HoverStage::k_launch, HoverStage::k_hover,
                                           HoverStage::k_fall, HoverStage::k_rest};
    ASSERT_GE(stages.size(), 5u);
    EXPECT_EQ(stages[0], HoverStage::k_rest);
    EXPECT_EQ(std::vector<HoverStage>(stages.begin() + 1, stages.begin() + 5), cycle);
}

struct PairRun {
    int handovers = 0;
    bool both_airborne = false;
    bool landing_damage = false;
    bool attacked = false;
};

PairRun runPair(GameServer& server, PairScript* script, int ticks, int stop_after_handovers,
                std::uint64_t watch_jump = 0, double* watch_distance = nullptr) {
    PairRun run;
    std::uint64_t const ids[2] = {k_bot_medium_id, k_bot_medium_id + 1};
    for (int t = 0; t < ticks && run.handovers < stop_after_handovers; ++t) {
        std::optional<PlayerState> const a = agentOf(server, ids[0]);
        std::optional<PlayerState> const b = agentOf(server, ids[1]);
        if (!a || !b) {
            ADD_FAILURE() << "a medium died at tick " << t;
            return run;
        }
        // Flying: off the ground by more than a landing's settle (a body may lift a few mm as it
        // lands).
        auto const flying = [](PlayerState const& m) {
            return !m.live.body.grounded && mmOf(m.live.body.position.z) > 300.0;
        };
        if (flying(*a) && flying(*b)) run.both_airborne = true;
        std::uint8_t const active = script->active;
        auto const in = pairInputs(&*a, &*b, k_anchor_a, k_anchor_b, server.state().tick, script);
        if (script->active != active) ++run.handovers;
        for (std::size_t i = 0; i < 2; ++i) {
            if (attacks(in[i]) || in[i].intents.throw_held) run.attacked = true;
            if (ids[i] == watch_jump && in[i].intents.jump_pressed && watch_distance != nullptr &&
                *watch_distance < 0) {
                PlayerState const& self = i == 0 ? *a : *b;
                *watch_distance =
                    horizontalMm(self.live.body.position, i == 0 ? k_anchor_a : k_anchor_b);
            }
            server.setInput(ids[i], in[i]);
        }
        server.tick();
        for (DamageEvent const& d : server.events().damage) {
            if ((d.target_agent == ids[0] || d.target_agent == ids[1]) &&
                d.source == DamageSource::k_environment) {
                run.landing_damage = true;
            }
        }
    }
    return run;
}

GameServer pairServer() {
    GameServer server = flatServer();
    Loadout const medium = meleeOnlyLoadout(k_medium);
    server.resetAgent(k_bot_medium_id, spawnOnFloor(medium, k_bot_medium_id, -4000, 0));
    server.resetAgent(k_bot_medium_id + 1, spawnOnFloor(medium, k_bot_medium_id + 1, 4000, 0));
    return server;
}

TEST(PairCycleTest, TheMediumsFlyOneAtATimeAlternatingWithoutLandingDamage) {
    GameServer server = pairServer();
    PairScript script;
    PairRun const run = runPair(server, &script, 40000, 6);
    EXPECT_GE(run.handovers, 6);
    EXPECT_FALSE(run.both_airborne);
    EXPECT_FALSE(run.landing_damage);
    EXPECT_FALSE(run.attacked);
}

TEST(PairCycleTest, APushedOffMediumIsBackHomeBeforeItFliesAgain) {
    GameServer server = pairServer();
    PairScript script;
    // a flies first; push b 5 m off its anchor while a is in the air.
    (void)runPair(server, &script, 30, 1);
    std::optional<PlayerState> b = agentOf(server, k_bot_medium_id + 1);
    ASSERT_TRUE(b.has_value());
    b->live.body.position.y = b->live.body.position.y + exactLengthFromMm(5000);
    b->live.body.prev_position = b->live.body.position;
    server.resetAgent(k_bot_medium_id + 1, *b);
    double distance_at_launch = -1;
    (void)runPair(server, &script, 40000, 3, k_bot_medium_id + 1, &distance_at_launch);
    ASSERT_GE(distance_at_launch, 0.0) << "b never launched";
    EXPECT_LE(distance_at_launch, static_cast<double>(k_bot_home_radius_mm));
}

}  // namespace
}  // namespace unbound::tutorial
