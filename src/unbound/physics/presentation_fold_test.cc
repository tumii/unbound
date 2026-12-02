/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The presentation a world step reports (WorldStepEvents::presentation), folded with
// foldWorldPresentation (kinematics/presentation_fold.hpp) over a two-agent scenario: a dash, a
// shield block, a slot switch and a chaingun spin.

#include "unbound/kinematics/presentation_fold.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/direct_hit.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

constexpr int k_ticks = 700;
constexpr std::uint64_t k_runner = 0;
constexpr std::uint64_t k_gunner = 1;
constexpr int k_dash_tick = 30;
constexpr int k_switch_tick = 100;
constexpr int k_switch_back_tick = 420;
constexpr int k_spin_from_tick = 200;
constexpr int k_spin_until_tick = 330;
constexpr int k_gunner_fire_from_tick = 50;
constexpr int k_gunner_fire_until_tick = 90;
constexpr int k_grapple_hold_from_tick = 450;
constexpr int k_grapple_hold_until_tick = 520;

constexpr std::size_t k_chaingun_slot = static_cast<std::size_t>(InventorySlot::k_weapon_2);

/// \brief The two agents: the runner (light, team 1, grapple arm) at x = -2500 mm and the gunner
///   (medium, team 2) at x = 2500 mm, both 1 m above the floor with the chaingun of `makeAgent` in
///   weapon slot 2 and the melee slot selected.
WorldState makeWorld() {
    WorldState world;
    world.tick = tickFromNanos(0);
    PlayerState runner = makeAgent(-2500.0, 1000.0, k_runner, suit::SuitType::k_light);
    runner.spawn.team_id = 1;
    runner.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_grapple;
    runner.spawn.arm_weapon = weapon::WeaponType::k_grapple;
    runner.live.arm.item = armItemForWeapon(runner.spawn.arm_weapon);
    runner.live.arm.items_ready = armCapacity(runner.spawn.suit_type, runner.live.arm.item);
    PlayerState gunner = makeAgent(2500.0, 1000.0, k_gunner, suit::SuitType::k_medium);
    gunner.spawn.team_id = 2;
    world.agents = {runner, gunner};
    return world;
}

/// \brief The feet of `agent_id` in `world` plus `lift_mm` in z; the origin when it is absent.
Vec3Point<ExactLength> liftedFeet(WorldState const& world, std::uint64_t agent_id,
                                  std::int64_t lift_mm) {
    for (PlayerState const& agent : world.agents) {
        if (agent.spawn.agent_id != agent_id) continue;
        Vec3Point<ExactLength> point = agent.live.body.position;
        point.z += exactLengthFromMm(lift_mm);
        return point;
    }
    return Vec3Point<ExactLength>{};
}

/// \brief The runner's input at tick `t`: a dash at `k_dash_tick`, a switch to the chaingun at
///   `k_switch_tick` and back to melee at `k_switch_back_tick`, fire held over
///   [`k_spin_from_tick`, `k_spin_until_tick`), the throw key held over the grapple window and
///   released on its last tick, aiming straight up over both (a miss), otherwise aiming at the
///   gunner; it walks and skis on cycles.
PlayerInputState runnerInput(int t, WorldState const& world) {
    PlayerInputState in;
    in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t + 1) * k_test_tick_ns);
    in.controls.move_right = (t / 60) % 2 == 0;
    in.controls.move_left = !in.controls.move_right;
    in.controls.ski_held = (t / 45) % 3 == 1;
    in.intents.jump_pressed = t % 90 == 40;
    in.intents.dash_pressed = t == k_dash_tick;
    if (t == k_switch_tick) in.intents.select_slot = static_cast<std::uint8_t>(k_chaingun_slot);
    if (t == k_switch_back_tick) {
        in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_melee);
    }
    in.controls.fire_held = t >= k_spin_from_tick && t < k_spin_until_tick;
    bool const grappling = t >= k_grapple_hold_from_tick && t < k_grapple_hold_until_tick;
    bool const aiming_up = t >= k_grapple_hold_from_tick && t <= k_grapple_hold_until_tick;
    in.intents.throw_held = grappling;
    in.controls.aim_target =
        aiming_up ? liftedFeet(world, k_runner, 40000) : liftedFeet(world, k_gunner, 900);
    return in;
}

/// \brief The gunner's input at tick `t`: its chaingun selected at once, fire held over
///   [`k_gunner_fire_from_tick`, `k_gunner_fire_until_tick`) at the runner's chest.
PlayerInputState gunnerInput(int t, WorldState const& world) {
    PlayerInputState in;
    in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t + 1) * k_test_tick_ns);
    if (t == 0) in.intents.select_slot = static_cast<std::uint8_t>(k_chaingun_slot);
    in.controls.fire_held = t >= k_gunner_fire_from_tick && t < k_gunner_fire_until_tick;
    in.intents.fire_pressed = t == k_gunner_fire_from_tick;
    in.controls.aim_target = liftedFeet(world, k_runner, 900);
    return in;
}

/// \brief Which scenario moments were observed at least once.
struct Observed {
    bool dashed = false;
    bool shield_blocked = false;
    bool damaged_with_yaw = false;
    bool switched = false;
    bool spin_rising = false;
    bool spin_falling = false;
};

TEST(PresentationFoldScenarioTest, FoldedPresentationFollowsTheStepEveryTick) {
    GameMap const map = flatFloor();
    WorldState world = makeWorld();
    WorldPresentation presentation;
    Observed observed;
    for (int t = 0; t < k_ticks; ++t) {
        WorldInput input;
        for (PlayerState const& agent : world.agents) {
            input.agent_inputs.emplace_back(
                agent.spawn.agent_id == k_runner ? runnerInput(t, world) : gunnerInput(t, world));
        }
        WorldStepEvents events;
        WorldState const next = stepWorld(world, input, map, nullptr, &events);
        presentation = foldWorldPresentation(presentation, world, next, events);
        ASSERT_EQ(events.presentation.size(), next.agents.size()) << "tick " << t;
        for (PresentationSample const& sample : events.presentation) {
            SCOPED_TRACE(testing::Message() << "tick " << t << " agent " << sample.agent_id);
            AgentPresentation const folded = presentationOf(presentation, sample.agent_id);
            EXPECT_EQ(folded.ski_preparing, sample.ski_preparing);
            EXPECT_EQ(folded.ski_lock_assisting, sample.ski_lock_assisting);
            EXPECT_EQ(folded.structure_supported, sample.structure_supported);
            if (sample.dashed) {
                observed.dashed = true;
                EXPECT_EQ(folded.last_dash_at, next.tick);
            }
            if (sample.shield_blocked) {
                observed.shield_blocked = true;
                EXPECT_EQ(folded.last_shield_block, next.tick);
            }
            if (sample.damage_yaw.has_value()) {
                observed.damaged_with_yaw = true;
                EXPECT_EQ(folded.last_damage_yaw, *sample.damage_yaw);
            }
        }
        for (std::size_t a = 0; a < next.agents.size(); ++a) {
            PlayerState const& agent = next.agents[a];
            if (agent.spawn.agent_id != k_runner || a >= world.agents.size()) continue;
            PlayerState const& prior = world.agents[a];
            AgentPresentation const folded = presentationOf(presentation, k_runner);
            SCOPED_TRACE(testing::Message() << "tick " << t);
            if (agent.live.slots.current != prior.live.slots.current) {
                observed.switched = true;
                EXPECT_EQ(folded.previous_slot, prior.live.slots.current);
            }
            if (agent.live.slots.spin_ns > prior.live.slots.spin_ns) {
                observed.spin_rising = true;
                EXPECT_TRUE(folded.spin_rising);
            } else if (agent.live.slots.spin_ns < prior.live.slots.spin_ns &&
                       agent.live.slots.current == prior.live.slots.current) {
                observed.spin_falling = true;
                EXPECT_FALSE(folded.spin_rising);
            }
        }
        world = next;
    }
    EXPECT_TRUE(observed.dashed);
    EXPECT_TRUE(observed.shield_blocked);
    EXPECT_TRUE(observed.damaged_with_yaw);
    EXPECT_TRUE(observed.switched);
    EXPECT_TRUE(observed.spin_rising);
    EXPECT_TRUE(observed.spin_falling);
}

// --- stepWorld's per-agent sample aggregation (world_state.hpp) ---------------------------------

constexpr std::uint64_t k_target = 5;

/// A ball speed a little above k_contact_safe_speed: its bounce hurts a light, not a heavy.
constexpr ExactSpeed k_slow_ball = 20'000 * mm / s;

/// A chaingun round of agent `owner` (team 2) inside the target's chest, `side_mm` east (+) or west
/// (-) of it, flying toward it.
ProjectileState roundAt(WorldState const& world, std::uint64_t id, std::int64_t side_mm) {
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.owner = 9;
    p.spawn.owner_team = 2;
    p.spawn.weapon = weapon::WeaponType::k_chaingun_l;
    p.spawn.spawn_timestamp = world.tick;
    p.live.position = liftedFeet(world, k_target, 900);
    p.live.position.x += exactLengthFromMm(side_mm);
    p.live.prev_position = p.live.position;
    p.live.velocity =
        Vec3<ExactSpeed>{(side_mm > 0 ? -60000 : 60000) * mm / s, 0 * mm / s, 0 * mm / s};
    return p;
}

/// The target (team 1) standing on the floor, with `shield`, hit by two rounds from both sides in
/// the first step.
WorldState twoHitWorld(int shield) {
    WorldState world;
    world.tick = tickFromNanos(0);
    PlayerState target = makeAgent(0.0, 0.0, k_target, suit::SuitType::k_light);
    target.spawn.team_id = 1;
    target.live.vitals.shield = shield;
    world.agents = {target};
    world.projectiles = {roundAt(world, 1, 150), roundAt(world, 2, -150)};
    return world;
}

WorldStepEvents stepOnce(WorldState const& world, WorldState* next = nullptr) {
    GameMap const map = flatFloor();
    WorldInput input;
    input.agent_inputs.emplace_back();
    WorldStepEvents events;
    WorldState const out = stepWorld(world, input, map, nullptr, &events);
    if (next != nullptr) *next = out;
    return events;
}

PresentationSample const* sampleFor(WorldStepEvents const& events, std::uint64_t id) {
    for (PresentationSample const& s : events.presentation) {
        if (s.agent_id == id) return &s;
    }
    return nullptr;
}

TEST(StepWorldSamplesTest, ShieldBlockedIsTheOrOverTheAgentsDamageEvents) {
    for (int shield : {0, 1000}) {
        WorldStepEvents const events = stepOnce(twoHitWorld(shield));
        bool any_block = false;
        int hits = 0;
        for (DamageEvent const& d : events.damage) {
            if (d.target_agent != k_target) continue;
            ++hits;
            any_block = any_block || d.shield_blocked;
        }
        ASSERT_GT(hits, 0) << "test setup: the rounds hit";
        PresentationSample const* sample = sampleFor(events, k_target);
        ASSERT_NE(sample, nullptr);
        EXPECT_EQ(sample->shield_blocked, any_block) << shield;
    }
}

TEST(StepWorldSamplesTest, DamageYawIsTheSourceYawOfTheLastEventThatHasOne) {
    WorldStepEvents const events = stepOnce(twoHitWorld(1000));
    std::optional<std::uint16_t> last_yaw;
    int with_yaw = 0;
    for (DamageEvent const& d : events.damage) {
        if (d.target_agent != k_target || !d.source_yaw.has_value()) continue;
        last_yaw = d.source_yaw;
        ++with_yaw;
    }
    ASSERT_GE(with_yaw, 2) << "test setup: both rounds hit with a direction";
    PresentationSample const* sample = sampleFor(events, k_target);
    ASSERT_NE(sample, nullptr);
    EXPECT_EQ(sample->damage_yaw, last_yaw);
}

TEST(StepWorldSamplesTest, AnUnhurtAgentHasNoBlockAndNoYaw) {
    WorldState world = twoHitWorld(1000);
    world.projectiles.clear();
    WorldStepEvents const events = stepOnce(world);
    PresentationSample const* sample = sampleFor(events, k_target);
    ASSERT_NE(sample, nullptr);
    EXPECT_FALSE(sample->shield_blocked);
    EXPECT_FALSE(sample->damage_yaw.has_value());
}

// The same slow balls hurt a light with an empty shield and stay within a heavy's reduction: the
// heavy is hit (its regen gate moves) yet nothing is removed, so no event and no blocked sample.
TEST(StepWorldSamplesTest, AFullyReducedHitEmitsNoDamageEventAndSetsLastDamage) {
    auto const hits_on = [](WorldStepEvents const& events) {
        int hits = 0;
        for (DamageEvent const& d : events.damage) hits += d.target_agent == k_target ? 1 : 0;
        return hits;
    };
    auto const slow_balls = [](WorldState world) {
        for (ProjectileState& p : world.projectiles) {
            p.spawn.weapon = weapon::WeaponType::k_ball_launcher;
            p.live.velocity.x = p.live.velocity.x > 0 * mm / s ? k_slow_ball : -k_slow_ball;
        }
        return world;
    };
    ASSERT_GT(hits_on(stepOnce(slow_balls(twoHitWorld(0)))), 0)
        << "test setup: the balls hurt a light";
    ASSERT_LE(
        bounceContactHitpoints(weapon::WeaponType::k_ball_launcher,
                               suit::describe(suit::SuitType::k_heavy).mass, Speed{k_slow_ball}),
        suit::describe(suit::SuitType::k_heavy).armor_damage_reduction)
        << "test setup: a ball stays within a heavy's reduction";

    WorldState heavy = slow_balls(twoHitWorld(0));
    heavy.agents[0].spawn.suit_type = suit::SuitType::k_heavy;
    heavy.agents[0].live.vitals.armor = suit::describe(suit::SuitType::k_heavy).armor;
    heavy.agents[0].live.vitals.last_damage = std::nullopt;
    WorldState next;
    WorldStepEvents const events = stepOnce(heavy, &next);

    EXPECT_EQ(hits_on(events), 0);
    ASSERT_EQ(next.agents.size(), 1U);
    EXPECT_EQ(next.agents[0].live.vitals.armor, suit::describe(suit::SuitType::k_heavy).armor);
    EXPECT_TRUE(next.agents[0].live.vitals.last_damage.has_value());
    PresentationSample const* sample = sampleFor(events, k_target);
    ASSERT_NE(sample, nullptr);
    EXPECT_FALSE(sample->shield_blocked);
}

TEST(StepWorldSamplesTest, AnAgentThatDiedThisStepGetsNoSample) {
    WorldState world = twoHitWorld(0);
    world.agents[0].live.vitals.armor = 1;
    WorldState next;
    WorldStepEvents const events = stepOnce(world, &next);
    bool survived = false;
    for (PlayerState const& a : next.agents) survived = survived || a.spawn.agent_id == k_target;
    ASSERT_FALSE(survived) << "test setup: the target dies this step";
    EXPECT_EQ(sampleFor(events, k_target), nullptr);
}

}  // namespace
}  // namespace unbound
