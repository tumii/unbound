#include <cmath>
#include <cstdint>
#include <variant>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/ski_field.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rubber_patch.hpp"

// Locks in the core determinism property stepWorld() exists to provide: a
// recorded (initial WorldState + per-tick WorldInput) stream re-simulates to
// a bit-identical trajectory. This is the foundation the snapshot/rollback
// netcode is built on -- if it ever regresses, replay/spectator/correction
// all silently break, so it must fail loudly here first.
namespace unbound {
namespace {

// A default-constructed agent with the Light suit's own energy/armor maxima and a full arm pouch
// -- what a spawn factory gives a fresh body (PlayerState itself defaults all three to 0).
PlayerState freshAgent() {
    PlayerState state;
    state.live.vitals.energy = suit::describe(state.spawn.suit_type).energy;
    state.live.vitals.armor = suit::describe(state.spawn.suit_type).armor;
    state.live.arm.items_ready = armCapacity(state.spawn.suit_type, state.live.arm.item);
    return state;
}

// makeFlatMap (a flat, in-memory 2x2 heightfield -- ground at z=0, up-normal
// everywhere, so the test needs no map asset on disk) comes from
// testing/net_test_util.hpp.

PlayerState makeAgent(std::uint64_t agent_id, double x_mm, double y_mm, double z_mm,
                      suit::SuitType suit) {
    PlayerState s = freshAgent();
    s.spawn.agent_id = agent_id;
    s.live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                                  exactLengthFromMm(std::llround(y_mm)),
                                                  exactLengthFromMm(std::llround(z_mm))};
    s.live.body.prev_position = s.live.body.position;
    s.spawn.suit_type = suit;
    return s;
}

ProjectileState makeProjectile(weapon::ProjectileType kind, std::uint64_t id, double x_mm,
                               double y_mm, double z_mm, double vx, double vy, double vz) {
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.owner = 99;  // no agent has this index, so it collides with everyone
    p.spawn.weapon = referenceWeapon(kind);
    p.live.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                             exactLengthFromMm(std::llround(y_mm)),
                                             exactLengthFromMm(std::llround(z_mm))};
    p.live.prev_position = p.live.position;
    p.live.velocity = Vec3<ExactSpeed>{static_cast<std::int64_t>(std::llround(vx)) * (mm / s),
                                       static_cast<std::int64_t>(std::llround(vy)) * (mm / s),
                                       static_cast<std::int64_t>(std::llround(vz)) * (mm / s)};
    return p;
}

WorldState makeInitialWorld() {
    WorldState w;
    w.rules.slice = Slice{};  // origin (0,0), +x -- all agents share this one line
    w.tick = tickFromNanos(0);
    PlayerState ego = makeAgent(0, 0.0, 0.0, 5000.0, suit::SuitType::k_light);
    ego.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_chaingun_s;
    w.agents.push_back(ego);  // ego (id 0)
    w.agents.push_back(
        makeAgent(1, 1500.0, 0.0, 5000.0, suit::SuitType::k_medium));  // bot ahead (id 1)
    w.agents.push_back(
        makeAgent(2, -2000.0, 0.0, 6000.0, suit::SuitType::k_heavy));  // bot behind (id 2)
    // A grenade falling onto the forward bot (exercises fuse/proximity ->
    // explosion -> splash) and a bouncing test ball moving down the slice.
    // High ids so they don't alias the ego's owner-scoped shot ids.
    w.projectiles.push_back(makeProjectile(weapon::ProjectileType::k_grenade, 1'000'001, 1500.0,
                                           0.0, 8000.0, 0.0, 0.0, -2000.0));
    w.projectiles.push_back(makeProjectile(weapon::ProjectileType::k_ball, 1'000'002, 0.0, 0.0,
                                           6000.0, 1000.0, 0.0, 0.0));
    return w;
}

// A varied but fully deterministic ego-input script (bots get default/no-input
// entries) -- movement, jets, skiing, jumps, and firing all toggled on
// different cycles so the whole pipeline is exercised each run.
std::vector<WorldInput> makeInputScript(int ticks, std::size_t agent_count) {
    std::vector<WorldInput> out;
    out.reserve(ticks);
    bool prev_jet_held = false;
    int last_jet_rise_tick = -1'000'000;
    for (int t = 0; t < ticks; ++t) {
        PlayerInputState ego;
        ego.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * 10'000'000);
        ego.controls.move_right = (t / 20) % 2 == 0;
        ego.controls.move_left = (t / 20) % 2 == 1;
        bool const jump_now = (t % 50) == 0;
        ego.intents.jump_pressed = jump_now;
        bool const jet_now = (t % 3) != 0;
        ego.controls.jet_held = jet_now;
        bool const jet_rising = jet_now && !prev_jet_held;
        if (jet_rising) {
            if (t - last_jet_rise_tick <= 25) ego.intents.dash_pressed = true;
            last_jet_rise_tick = t;
        }
        prev_jet_held = jet_now;
        ego.controls.ski_held = (t / 30) % 2 == 0;
        ego.controls.attach_held = ego.controls.ski_held;
        if (jump_now && !ego.controls.ski_held) {
            ego.controls.thrust_z = 1;
        } else if (ego.controls.ski_held && !jump_now) {
            ego.controls.thrust_z = -1;
        }
        ego.controls.fire_held = (t % 60) < 45;
        ego.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        ego.controls.aim_target = Vec3Point<ExactLength>{50000 * mm, 0 * mm, 3000 * mm};

        WorldInput wi;
        wi.agent_inputs.push_back(ego);
        for (std::size_t a = 1; a < agent_count; ++a) wi.agent_inputs.push_back(PlayerInputState{});
        out.push_back(std::move(wi));
    }
    return out;
}

// A compact integer fingerprint of the authoritative state -- exact fixed-point
// fields only (no doubles), so equality is unambiguous.
void appendAgent(std::vector<std::int64_t>& sig, PlayerState const& a) {
    sig.push_back(toMillimeters(a.live.body.position.x));
    sig.push_back(toMillimeters(a.live.body.position.y));
    sig.push_back(toMillimeters(a.live.body.position.z));
    sig.push_back(a.live.body.velocity.x.numerical_value_in(mm / s));
    sig.push_back(a.live.body.velocity.y.numerical_value_in(mm / s));
    sig.push_back(a.live.body.velocity.z.numerical_value_in(mm / s));
    sig.push_back(a.live.vitals.energy);
    sig.push_back(a.live.vitals.armor);
    sig.push_back(a.live.vitals.shield);
    sig.push_back(static_cast<std::int64_t>(a.spawn.suit_type));
    sig.push_back(a.live.body.ski_locked ? 1 : 0);
    sig.push_back(toNanos(a.live.vitals.spawn_hold_remaining_ns));
}

std::vector<std::int64_t> signature(WorldState const& w) {
    std::vector<std::int64_t> sig;
    sig.push_back(toNanos(w.tick));
    sig.push_back(static_cast<std::int64_t>(w.agents.size()));
    for (PlayerState const& a : w.agents) appendAgent(sig, a);
    sig.push_back(static_cast<std::int64_t>(w.projectiles.size()));
    for (ProjectileState const& p : w.projectiles) {
        sig.push_back(static_cast<std::int64_t>(p.spawn.id));
        sig.push_back(static_cast<std::int64_t>(p.spawn.owner));
        sig.push_back(toMillimeters(p.live.position.x));
        sig.push_back(toMillimeters(p.live.position.y));
        sig.push_back(toMillimeters(p.live.position.z));
        sig.push_back(p.live.velocity.x.numerical_value_in(mm / s));
        sig.push_back(p.live.velocity.y.numerical_value_in(mm / s));
        sig.push_back(p.live.velocity.z.numerical_value_in(mm / s));
        sig.push_back(static_cast<std::int64_t>(projectileBody(p)));
        sig.push_back(p.live.should_despawn ? 1 : 0);
    }
    sig.push_back(static_cast<std::int64_t>(w.explosions.size()));
    sig.push_back(static_cast<std::int64_t>(w.deployables.size()));
    for (DeployableState const& d : w.deployables) {
        sig.push_back(static_cast<std::int64_t>(d.spawn.id));
        sig.push_back(toMillimeters(d.spawn.center.x));
        sig.push_back(toMillimeters(d.spawn.center.y));
        sig.push_back(toMillimeters(d.spawn.center.z));
        sig.push_back(d.live.hitpoints);
        sig.push_back(d.live.shield);
        sig.push_back(static_cast<std::int64_t>(d.spawn.kind));
        sig.push_back(d.live.mine_armed ? 1 : 0);
        sig.push_back(d.live.mine_nearest_mm);
        sig.push_back(toNanos(d.live.mine_arm_remaining_ns));
        sig.push_back(toNanos(d.live.mine_armed_at));
        sig.push_back(d.live.mine_alert ? 1 : 0);
        sig.push_back(d.live.aim_yaw);
        sig.push_back(d.live.aim_pitch);
        sig.push_back(toNanos(d.live.fire_cooldown_remaining_ns));
        sig.push_back(static_cast<std::int64_t>(d.live.rounds_fired));
    }
    sig.push_back(static_cast<std::int64_t>(w.next_deployable_id));
    return sig;
}

TEST(ReplayTest, MultiAgentWorldReSimulatesIdentically) {
    GameMap const map = makeFlatMap();
    WorldState const initial = makeInitialWorld();
    int const ticks = 300;
    std::vector<WorldInput> const inputs = makeInputScript(ticks, initial.agents.size());

    std::vector<std::vector<std::int64_t>> trajectory_a;
    trajectory_a.reserve(ticks);
    WorldState a = initial;
    for (int t = 0; t < ticks; ++t) {
        a = stepWorld(a, inputs[t], map);
        trajectory_a.push_back(signature(a));
    }

    WorldState b = initial;
    for (int t = 0; t < ticks; ++t) {
        b = stepWorld(b, inputs[t], map);
        ASSERT_EQ(signature(b), trajectory_a[t]) << "replay diverged at tick " << t;
    }

    // Guard against a vacuously-true test: the sim must actually have advanced
    // (the ego fell under gravity from its 5m spawn).
    EXPECT_LT(toMillimeters(a.agents.front().live.body.position.z), 5000);
}

// A railgun-armed agent (equipping and firing the arm slot on a duty cycle)
// and a grapple-armed agent (throw held/released on a duty cycle) replay bit-for-bit identically,
// including the fields the general signature()/appendAgent() above do not themselves fingerprint
// (current_slot, arm.items_ready, arm_item, grapple.anchor/grapple.remaining_ns/grapple.target/
// grapple.target_id/grapple.rest_length_mm). The grapple aims at the railgunner's own capsule
// centre, so the throw_held duty cycle repeatedly attaches a k_agent tether
// and cuts it again -- exercising applyGrappleTethers' pull and step()'s cut rule, not just a
// miss-line timer, under the same replay-determinism check.
TEST(ReplayTest, ArmAlternativesWorldReSimulatesIdentically) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.rules.slice = Slice{};

    PlayerState railgunner = makeAgent(0, 0.0, 0.0, 5000.0, suit::SuitType::k_light);
    railgunner.live.arm.item = ArmItem::k_weapon;
    railgunner.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_railgun;

    PlayerState grappler = makeAgent(1, 2000.0, 0.0, 5000.0, suit::SuitType::k_light);
    grappler.live.arm.item = ArmItem::k_grapple;
    // With both agents at rest, the horizontal separation never
    // changes (the vertical free-fall is synchronized), so the tether stays exactly at its own
    // rest length -- slack -- for the whole attached window, and tetherImpulse's spring/hard-stop
    // arithmetic (the actual determinism risk this fixture exists to cover) never runs. A steady
    // initial velocity straight away from the railgunner (not input-driven -- movement input is a
    // no-op while airborne, see step()'s grounded-only ground/ski dispatch) keeps stretching the
    // cord past its rest length for the whole attached window instead.
    grappler.live.body.velocity = Vec3<ExactSpeed>{3000 * (mm / s), 0 * (mm / s), 0 * (mm / s)};

    initial.agents = {railgunner, grappler};

    int const ticks = 200;
    std::vector<WorldInput> inputs;
    inputs.reserve(ticks);
    for (int t = 0; t < ticks; ++t) {
        WorldInput wi;

        PlayerInputState railgun_in;
        railgun_in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * 10'000'000);
        railgun_in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_arm);
        railgun_in.controls.fire_held = (t % 40) < 2;
        railgun_in.intents.fire_pressed = (t % 40) == 0;
        railgun_in.controls.aim_target = Vec3Point<ExactLength>{50000 * mm, 0 * mm, 5000 * mm};
        wi.agent_inputs.push_back(railgun_in);

        PlayerInputState grapple_in;
        grapple_in.controls.tick = railgun_in.controls.tick;
        grapple_in.intents.throw_held = (t % 60) < 30;  // pressed then released periodically
        // The railgunner's own capsule centre (light suit, 1800mm tall, feet at z=5000) -- a hit,
        // not a miss, so a tether actually forms.
        grapple_in.controls.aim_target = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5900 * mm};
        wi.agent_inputs.push_back(grapple_in);

        inputs.push_back(std::move(wi));
    }

    auto const arm_signature = [](WorldState const& w) {
        std::vector<std::int64_t> sig = signature(w);
        for (PlayerState const& a : w.agents) {
            sig.push_back(a.live.slots.current);
            sig.push_back(a.live.arm.items_ready);
            sig.push_back(static_cast<std::int64_t>(a.live.arm.item));
            sig.push_back(toMillimeters(a.live.grapple.anchor.x));
            sig.push_back(toMillimeters(a.live.grapple.anchor.y));
            sig.push_back(toMillimeters(a.live.grapple.anchor.z));
            sig.push_back(toNanos(a.live.grapple.remaining_ns));
            sig.push_back(static_cast<std::int64_t>(a.live.grapple.target));
            sig.push_back(static_cast<std::int64_t>(a.live.grapple.target_id));
            sig.push_back(a.live.grapple.rest_length_mm);
        }
        return sig;
    };

    std::vector<std::vector<std::int64_t>> trajectory_a;
    trajectory_a.reserve(ticks);
    WorldState a = initial;
    for (int t = 0; t < ticks; ++t) {
        a = stepWorld(a, inputs[t], map);
        trajectory_a.push_back(arm_signature(a));
    }

    WorldState b = initial;
    for (int t = 0; t < ticks; ++t) {
        b = stepWorld(b, inputs[t], map);
        ASSERT_EQ(arm_signature(b), trajectory_a[t])
            << "arm-alternatives replay diverged at tick " << t;
    }
}

// A held agent (spawn_hold_remaining_ns > 0) replays bit-for-bit exactly like
// any other -- the freeze itself is deterministic sim state (folded into signature() above via
// appendAgent), not an out-of-band special case. Spans the hold's own boundary and runs on well
// past it, so both the held and the live halves of the trajectory are covered.
TEST(ReplayTest, HeldAgentWorldReSimulatesIdentically) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.rules.slice = Slice{};
    PlayerState ego = makeAgent(0, 0.0, 0.0, 5000.0, suit::SuitType::k_light);
    ego.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_chaingun_s;
    ego.live.vitals.spawn_hold_remaining_ns = 200'000'000 * ns;  // 20 ticks
    initial.agents.push_back(ego);

    int const ticks = 60;  // spans the hold boundary and runs on well past it
    std::vector<WorldInput> const inputs = makeInputScript(ticks, initial.agents.size());

    std::vector<std::vector<std::int64_t>> trajectory_a;
    trajectory_a.reserve(ticks);
    WorldState a = initial;
    for (int t = 0; t < ticks; ++t) {
        a = stepWorld(a, inputs[t], map);
        trajectory_a.push_back(signature(a));
    }

    WorldState b = initial;
    for (int t = 0; t < ticks; ++t) {
        b = stepWorld(b, inputs[t], map);
        ASSERT_EQ(signature(b), trajectory_a[t]) << "held-agent replay diverged at tick " << t;
    }

    ASSERT_FALSE(a.agents.empty());
    EXPECT_EQ(toNanos(a.agents.front().live.vitals.spawn_hold_remaining_ns), 0)
        << "test setup: the hold must have run out well before the end of this trajectory";
}

// stepWorld surfaces its fire/explosion events (the authoritative, typed source
// sounds consume -- no world-diffing guesswork). The ego holds the chaingun
// trigger on a duty cycle, and the falling grenade fuses/detonates within the
// window, so both kinds must appear, owner-tagged and kind-typed, each stamped
// with the tick that produced it.
TEST(ReplayTest, StepWorldEmitsFireAndExplosionEvents) {
    GameMap const map = makeFlatMap();
    WorldState world = makeInitialWorld();
    int const ticks = 300;
    std::vector<WorldInput> const inputs = makeInputScript(ticks, world.agents.size());

    int fire_count = 0;
    int ego_chaingun_fires = 0;
    int explosion_count = 0;
    bool grenade_exploded = false;
    for (int t = 0; t < ticks; ++t) {
        WorldStepEvents events;
        world = stepWorld(world, inputs[t], map, /*timing_out=*/nullptr, &events);
        for (FireEvent const& f : events.fires) {
            ++fire_count;
            EXPECT_EQ(toNanos(f.tick), toNanos(world.tick));  // stamped with its tick
            if (f.owner == 0 &&
                weapon::projectile(f.weapon) == weapon::ProjectileType::k_bullet_light)
                ++ego_chaingun_fires;
        }
        for (ExplosionEvent const& e : events.explosions) {
            ++explosion_count;
            EXPECT_EQ(toNanos(e.tick), toNanos(world.tick));
            EXPECT_NE(e.projectile_id, 0u);  // the detonating projectile's stable id, populated
            if (weapon::projectile(e.weapon) == weapon::ProjectileType::k_grenade) {
                grenade_exploded = true;
                EXPECT_EQ(e.projectile_id, 1'000'001u);  // the grenade from makeInitialWorld
            }
        }
    }
    EXPECT_GT(fire_count, 0);
    EXPECT_GT(ego_chaingun_fires, 0);
    EXPECT_GT(explosion_count, 0);
    EXPECT_TRUE(grenade_exploded);
}

// The event stream is a pure side-channel: whether or not the caller collects
// events, the authoritative trajectory is bit-identical (nullptr is the
// client/replay hot path). If this fails, emitting events changed the sim.
// The free-heading (unclamped) sim mode re-simulates just as deterministically
// as the clamped default: cos/sin of the quantized view_yaw are pure functions
// of the input, rounded into fixed-point at the tick boundary like everything
// else, so the same input stream yields a bit-identical trajectory twice. This
// is the baseline for the mode that OPENS the sim.
std::vector<WorldInput> makeUnclampedInputScript(int ticks, std::size_t agent_count) {
    std::vector<WorldInput> out;
    out.reserve(ticks);
    bool prev_jet_held = false;
    int last_jet_rise_tick = -1'000'000;
    for (int t = 0; t < ticks; ++t) {
        PlayerInputState ego;
        ego.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * 10'000'000);
        // Hold forward, strafe on a duty cycle, and sweep the heading around the
        // full circle so accel is genuinely off any single line every tick.
        ego.controls.move_forward = true;
        ego.controls.move_back = (t % 40) >= 30;
        ego.controls.move_right = (t / 15) % 2 == 0;
        ego.controls.move_left = (t / 15) % 2 == 1;
        ego.controls.view_yaw = static_cast<std::uint16_t>((t * 907) & 0xFFFF);  // wraps modularly
        ego.controls.view_pitch =
            static_cast<std::int16_t>((t % 5) * 1000);  // must not affect movement
        bool const jump_now = (t % 50) == 0;
        ego.intents.jump_pressed = jump_now;
        bool const jet_now = (t % 3) != 0;
        ego.controls.jet_held = jet_now;
        bool const jet_rising = jet_now && !prev_jet_held;
        if (jet_rising) {
            if (t - last_jet_rise_tick <= 25) ego.intents.dash_pressed = true;
            last_jet_rise_tick = t;
        }
        prev_jet_held = jet_now;
        ego.controls.ski_held = (t / 30) % 2 == 0;
        ego.controls.attach_held = ego.controls.ski_held;
        if (jump_now && !ego.controls.ski_held) {
            ego.controls.thrust_z = 1;
        } else if (ego.controls.ski_held && !jump_now) {
            ego.controls.thrust_z = -1;
        }

        WorldInput wi;
        wi.agent_inputs.push_back(ego);
        for (std::size_t a = 1; a < agent_count; ++a) wi.agent_inputs.push_back(PlayerInputState{});
        out.push_back(std::move(wi));
    }
    return out;
}

TEST(ReplayTest, UnclampedWorldReSimulatesIdentically) {
    GameMap const map = makeFlatMap();
    WorldState initial = makeInitialWorld();
    initial.rules.constraint = freeHeading();
    int const ticks = 300;
    std::vector<WorldInput> const inputs = makeUnclampedInputScript(ticks, initial.agents.size());

    std::vector<std::vector<std::int64_t>> trajectory_a;
    trajectory_a.reserve(ticks);
    WorldState a = initial;
    for (int t = 0; t < ticks; ++t) {
        a = stepWorld(a, inputs[t], map);
        trajectory_a.push_back(signature(a));
    }

    WorldState b = initial;
    for (int t = 0; t < ticks; ++t) {
        b = stepWorld(b, inputs[t], map);
        ASSERT_EQ(signature(b), trajectory_a[t]) << "unclamped replay diverged at tick " << t;
    }

    // Not vacuous: free heading must have driven the ego OFF the +x slice line
    // (nonzero y), which the clamped sim can never do.
    EXPECT_NE(toMillimeters(a.agents.front().live.body.position.y), 0);
}

StructurePrimitive boxStructure(double cx, double cy, double cz, double hx, double hy, double hz) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.half_x_mm = hx;
    s.half_y_mm = hy;
    s.half_z_mm = hz;
    return s;
}

// A structured map (a box in the agents'/projectiles' path) re-simulates just
// as deterministically as the terrain-only one: the structure query is pure
// and rounds to fixed-point at the mm boundary like sampleGround, so a
// recorded input stream reproduces the same trajectory twice. This is the
// Phase-1 tripwire against any wall-clock/RNG/float-state creep in the query.
TEST(ReplayTest, StructuresWorldReSimulatesIdentically) {
    GameMap map = makeFlatMap();
    map.structures.push_back(boxStructure(2000.0, 0.0, 1000.0, 1000.0, 3000.0, 2000.0));
    WorldState const initial = makeInitialWorld();
    int const ticks = 300;
    std::vector<WorldInput> const inputs = makeInputScript(ticks, initial.agents.size());

    std::vector<std::vector<std::int64_t>> trajectory_a;
    trajectory_a.reserve(ticks);
    WorldState a = initial;
    for (int t = 0; t < ticks; ++t) {
        a = stepWorld(a, inputs[t], map);
        trajectory_a.push_back(signature(a));
    }

    WorldState b = initial;
    for (int t = 0; t < ticks; ++t) {
        b = stepWorld(b, inputs[t], map);
        ASSERT_EQ(signature(b), trajectory_a[t]) << "structured replay diverged at tick " << t;
    }
}

// A k_world tether (a real box structure, not another agent) replays
// bit-for-bit too, alongside the k_agent
// scenario above (ArmAlternativesWorldReSimulatesIdentically). A tangential initial velocity (not
// input-driven, same reasoning as that fixture) keeps stretching the cord past
// its rest length instead of sitting slack at it, so the spring/hard-stop arithmetic actually
// runs every tick this replays.
TEST(ReplayTest, GrappleWorldAnchorReSimulatesIdentically) {
    GameMap map = makeFlatMap();
    map.structures.push_back(boxStructure(8000.0, 0.0, 5900.0, 1000.0, 1000.0, 1000.0));
    WorldState initial;
    initial.rules.slice = Slice{};

    PlayerState grappler = makeAgent(0, 0.0, 0.0, 5000.0, suit::SuitType::k_light);
    grappler.live.arm.item = ArmItem::k_grapple;
    grappler.live.body.velocity = Vec3<ExactSpeed>{0 * (mm / s), 3000 * (mm / s), 0 * (mm / s)};
    initial.agents = {grappler};

    int const ticks = 200;
    std::vector<WorldInput> inputs;
    inputs.reserve(ticks);
    for (int t = 0; t < ticks; ++t) {
        PlayerInputState grapple_in;
        grapple_in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * 10'000'000);
        grapple_in.intents.throw_held = (t % 80) < 40;  // pressed then released periodically
        grapple_in.controls.aim_target =
            Vec3Point<ExactLength>{7000 * mm, 0 * mm, 5900 * mm};  // the box
        WorldInput wi;
        wi.agent_inputs.push_back(grapple_in);
        inputs.push_back(std::move(wi));
    }

    auto const world_anchor_signature = [](WorldState const& w) {
        std::vector<std::int64_t> sig = signature(w);
        for (PlayerState const& a : w.agents) {
            sig.push_back(a.live.arm.items_ready);
            sig.push_back(static_cast<std::int64_t>(a.live.arm.item));
            sig.push_back(toMillimeters(a.live.grapple.anchor.x));
            sig.push_back(toMillimeters(a.live.grapple.anchor.y));
            sig.push_back(toMillimeters(a.live.grapple.anchor.z));
            sig.push_back(toNanos(a.live.grapple.remaining_ns));
            sig.push_back(static_cast<std::int64_t>(a.live.grapple.target));
            sig.push_back(static_cast<std::int64_t>(a.live.grapple.target_id));
            sig.push_back(a.live.grapple.rest_length_mm);
        }
        return sig;
    };

    std::vector<std::vector<std::int64_t>> trajectory_a;
    trajectory_a.reserve(ticks);
    WorldState a = initial;
    bool ever_attached_to_world = false;
    for (int t = 0; t < ticks; ++t) {
        a = stepWorld(a, inputs[t], map);
        trajectory_a.push_back(world_anchor_signature(a));
        if (!a.agents.empty() &&
            a.agents.front().live.grapple.target == GrappleTargetKind::k_world) {
            ever_attached_to_world = true;
        }
    }
    EXPECT_TRUE(ever_attached_to_world) << "test setup: the cast never actually hit the box";

    WorldState b = initial;
    for (int t = 0; t < ticks; ++t) {
        b = stepWorld(b, inputs[t], map);
        ASSERT_EQ(world_anchor_signature(b), trajectory_a[t])
            << "grapple world-anchor replay diverged at tick " << t;
    }
}

// Appends grapple.target/grapple.bend_count/grapple.bends to signature() -- shared by the two
// replay pins below (wrap/unwrap and the three-pillar cut).
std::vector<std::int64_t> bendSignature(WorldState const& w) {
    std::vector<std::int64_t> sig = signature(w);
    for (PlayerState const& a : w.agents) {
        sig.push_back(static_cast<std::int64_t>(a.live.grapple.target));
        sig.push_back(a.live.grapple.bend_count);
        for (Vec3Point<ExactLength> const& bend : a.live.grapple.bends) {
            sig.push_back(toMillimeters(bend.x));
            sig.push_back(toMillimeters(bend.y));
            sig.push_back(toMillimeters(bend.z));
        }
    }
    return sig;
}

// A k_world tether wraps around a pillar as the owner drifts across the
// straight owner->anchor line's own shadow of it, then unwraps again once clear -- the
// "wrap then unwrap sequence" replay pin. The owner floats clear of the ground (z=5000, same
// reasoning as GrappleWorldAnchorReSimulatesIdentically above) and carries a
// steady lateral drift (not input-driven) that sweeps the owner->anchor line across the pillar.
TEST(ReplayTest, GrappleWrapThenUnwrapAroundAPillarReSimulatesIdentically) {
    GameMap map = makeFlatMap();
    map.structures.push_back(boxStructure(10000.0, 0.0, 5000.0, 500.0, 500.0, 5000.0));  // wall
    map.structures.push_back(boxStructure(5000.0, 0.0, 5000.0, 300.0, 300.0, 5000.0));   // pillar

    WorldState initial;
    initial.rules.slice = Slice{};
    initial.rules.constraint = freeHeading();
    PlayerState grappler = makeAgent(0, 0.0, 3000.0, 5000.0, suit::SuitType::k_light);
    grappler.live.arm.item = ArmItem::k_grapple;
    grappler.live.body.velocity = Vec3<ExactSpeed>{0 * (mm / s), -3000 * (mm / s), 0 * (mm / s)};
    initial.agents = {grappler};

    int const ticks = 500;
    std::vector<WorldInput> inputs;
    inputs.reserve(ticks);
    for (int t = 0; t < ticks; ++t) {
        PlayerInputState grapple_in;
        grapple_in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * 10'000'000);
        grapple_in.intents.throw_held = (t == 0);
        grapple_in.controls.aim_target =
            Vec3Point<ExactLength>{10000 * mm, 0 * mm, 5000 * mm};  // the wall
        WorldInput wi;
        wi.agent_inputs.push_back(grapple_in);
        inputs.push_back(std::move(wi));
    }

    std::vector<std::vector<std::int64_t>> trajectory_a;
    trajectory_a.reserve(ticks);
    WorldState a = initial;
    bool ever_attached = false;
    bool ever_bent = false;
    bool unwrapped_after_bending = false;
    for (int t = 0; t < ticks; ++t) {
        a = stepWorld(a, inputs[t], map);
        trajectory_a.push_back(bendSignature(a));
        ASSERT_FALSE(a.agents.empty()) << "tick " << t;
        PlayerState const& agent = a.agents.front();
        if (agent.live.grapple.target == GrappleTargetKind::k_world) ever_attached = true;
        if (agent.live.grapple.bend_count > 0) ever_bent = true;
        if (ever_bent && agent.live.grapple.bend_count == 0 &&
            agent.live.grapple.target == GrappleTargetKind::k_world) {
            unwrapped_after_bending = true;
        }
    }
    EXPECT_TRUE(ever_attached) << "test setup: the cast never actually hit the wall";
    EXPECT_TRUE(ever_bent) << "test setup: the rope never wrapped the pillar";
    EXPECT_TRUE(unwrapped_after_bending) << "test setup: the rope never unwrapped again";

    WorldState b = initial;
    for (int t = 0; t < ticks; ++t) {
        b = stepWorld(b, inputs[t], map);
        ASSERT_EQ(bendSignature(b), trajectory_a[t]) << "wrap/unwrap replay diverged at tick " << t;
    }
}

// Three pillars collinear with a k_world anchor, all straddled at once as the
// owner's drift carries the owner->anchor line across every one of their shadows together --
// updateGrappleBends latches the nearest-to-the-anchor pillar first, then the next nearer one
// (pushing the first to bends[1]), then a third bend attempt cuts the cord exactly like an F-cut.
// Same floating/drifting setup as the wrap/unwrap pin above, but the arm starts charged to the
// grapple's spin-up, so the tick-0 tap casts on tick 1 while the drift still crosses all three.
TEST(ReplayTest, GrappleThreePillarsCutsTheCordReSimulatesIdentically) {
    GameMap map = makeFlatMap();
    map.structures.push_back(boxStructure(16000.0, 0.0, 5000.0, 500.0, 500.0, 5000.0));  // wall
    map.structures.push_back(boxStructure(4000.0, 0.0, 5000.0, 300.0, 300.0, 5000.0));   // pillar A
    map.structures.push_back(boxStructure(8000.0, 0.0, 5000.0, 300.0, 300.0, 5000.0));   // pillar B
    map.structures.push_back(boxStructure(13000.0, 0.0, 5000.0, 300.0, 300.0, 5000.0));  // pillar C

    WorldState initial;
    initial.rules.slice = Slice{};
    initial.rules.constraint = freeHeading();
    PlayerState grappler = makeAgent(0, 0.0, 3000.0, 5000.0, suit::SuitType::k_light);
    grappler.live.arm.item = ArmItem::k_grapple;
    grappler.live.arm.charge_ns = armSpinupNs(ArmItem::k_grapple);
    grappler.live.body.velocity = Vec3<ExactSpeed>{0 * (mm / s), -3000 * (mm / s), 0 * (mm / s)};
    initial.agents = {grappler};

    int const ticks = 500;
    std::vector<WorldInput> inputs;
    inputs.reserve(ticks);
    for (int t = 0; t < ticks; ++t) {
        PlayerInputState grapple_in;
        grapple_in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * 10'000'000);
        grapple_in.intents.throw_held = (t == 0);
        grapple_in.controls.aim_target =
            Vec3Point<ExactLength>{16000 * mm, 0 * mm, 5000 * mm};  // the wall
        WorldInput wi;
        wi.agent_inputs.push_back(grapple_in);
        inputs.push_back(std::move(wi));
    }

    std::vector<std::vector<std::int64_t>> trajectory_a;
    trajectory_a.reserve(ticks);
    WorldState a = initial;
    bool ever_attached = false;
    bool ever_cut = false;
    for (int t = 0; t < ticks; ++t) {
        a = stepWorld(a, inputs[t], map);
        trajectory_a.push_back(bendSignature(a));
        ASSERT_FALSE(a.agents.empty()) << "tick " << t;
        PlayerState const& agent = a.agents.front();
        if (agent.live.grapple.target == GrappleTargetKind::k_world) ever_attached = true;
        if (ever_attached && agent.live.grapple.target == GrappleTargetKind::k_none)
            ever_cut = true;
    }
    EXPECT_TRUE(ever_attached) << "test setup: the cast never actually hit the wall";
    EXPECT_TRUE(ever_cut) << "test setup: three pillars never actually cut the cord";
    EXPECT_EQ(a.agents.front().live.grapple.target, GrappleTargetKind::k_none)
        << "must end detached, not re-attached";

    WorldState b = initial;
    for (int t = 0; t < ticks; ++t) {
        b = stepWorld(b, inputs[t], map);
        ASSERT_EQ(bendSignature(b), trajectory_a[t])
            << "three-pillar cut replay diverged at tick " << t;
    }
}

// A deployable sitting where the falling grenade's own splash (and the
// forward bot's own path) reaches it: replaying deployable damage/destruction
// (folded into signature() above via
// id/center/hitpoints/shield) must be exactly as deterministic as everything
// else stepWorld touches.
TEST(ReplayTest, DeployablesWorldReSimulatesIdentically) {
    GameMap const map = makeFlatMap();
    WorldState initial = makeInitialWorld();
    DeployableState deployable;
    deployable.spawn.id = 77;
    deployable.spawn.center = Vec3Point<ExactLength>{1500 * mm, 0 * mm, 4000 * mm};
    deployable.spawn.half_extents = Vec3<ExactLength>{1000 * mm, 1000 * mm, 2000 * mm};
    deployable.live.hitpoints = 500;
    deployable.spawn.hitpoints_max = 500;
    initial.deployables = {deployable};

    int const ticks = 300;
    std::vector<WorldInput> const inputs = makeInputScript(ticks, initial.agents.size());

    std::vector<std::vector<std::int64_t>> trajectory_a;
    trajectory_a.reserve(ticks);
    WorldState a = initial;
    bool deployable_ever_damaged = false;
    for (int t = 0; t < ticks; ++t) {
        a = stepWorld(a, inputs[t], map);
        if (a.deployables.empty() || a.deployables.front().live.hitpoints < 500) {
            deployable_ever_damaged = true;
        }
        trajectory_a.push_back(signature(a));
    }

    WorldState b = initial;
    for (int t = 0; t < ticks; ++t) {
        b = stepWorld(b, inputs[t], map);
        ASSERT_EQ(signature(b), trajectory_a[t]) << "deployables replay diverged at tick " << t;
    }

    EXPECT_TRUE(deployable_ever_damaged) << "test setup: the deployable was never actually hit";
}

// Terrain-only behavior is preserved byte-for-byte: a structure the agents and
// projectiles never reach must not perturb the trajectory at all. Running the
// exact same script on the terrain-only map and on a copy carrying a distant,
// untouched box must yield an identical trajectory every tick -- the guard that
// the sim changes only where a body actually contacts a structure.
TEST(ReplayTest, DistantStructureLeavesTrajectoryByteIdentical) {
    GameMap const terrain_only = makeFlatMap();
    GameMap with_distant = makeFlatMap();
    with_distant.structures.push_back(
        boxStructure(500000.0, 500000.0, 1000.0, 1000.0, 1000.0, 1000.0));
    WorldState const initial = makeInitialWorld();
    int const ticks = 200;
    std::vector<WorldInput> const inputs = makeInputScript(ticks, initial.agents.size());

    WorldState plain = initial;
    WorldState structured = initial;
    for (int t = 0; t < ticks; ++t) {
        plain = stepWorld(plain, inputs[t], terrain_only);
        structured = stepWorld(structured, inputs[t], with_distant);
        ASSERT_EQ(signature(structured), signature(plain))
            << "a distant structure perturbed the terrain-only sim at tick " << t;
    }
}

// An all-surface layer at `height_m` covering the whole map, matching
// makeFlatMap's grid -- a slab face stacked over the terrain.
MapLayer flatLayer(float height_m) {
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m.assign(4, height_m);
    layer.normals_xyz_m = {0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F};
    return layer;
}

// A multi-layer map (the agents jet into the slab's underside and ride its
// ceiling) re-simulates just as deterministically as the terrain-only one: the
// layer query is pure and rounds to fixed-point at the mm boundary like
// sampleGround. The tripwire against any wall-clock/RNG/float-state creep in
// the multi-layer path.
TEST(ReplayTest, MultiLayerWorldReSimulatesIdentically) {
    GameMap map = makeFlatMap();
    map.layers.push_back(flatLayer(10.0F));  // slab underside
    map.layers.push_back(flatLayer(12.0F));  // its walkable top
    WorldState const initial = makeInitialWorld();
    int const ticks = 300;
    std::vector<WorldInput> const inputs = makeInputScript(ticks, initial.agents.size());

    std::vector<std::vector<std::int64_t>> trajectory_a;
    trajectory_a.reserve(ticks);
    WorldState a = initial;
    for (int t = 0; t < ticks; ++t) {
        a = stepWorld(a, inputs[t], map);
        trajectory_a.push_back(signature(a));
    }

    WorldState b = initial;
    for (int t = 0; t < ticks; ++t) {
        b = stepWorld(b, inputs[t], map);
        ASSERT_EQ(signature(b), trajectory_a[t]) << "multi-layer replay diverged at tick " << t;
    }

    // Not vacuous: the extra layers must actually have changed the trajectory
    // (the jetting ego meets the ceiling the terrain-only map does not have).
    GameMap const terrain_only = makeFlatMap();
    WorldState flat = initial;
    bool differed = false;
    for (int t = 0; t < ticks && !differed; ++t) {
        flat = stepWorld(flat, inputs[t], terrain_only);
        differed = signature(flat) != trajectory_a[t];
    }
    EXPECT_TRUE(differed);
}

// Terrain-only behavior is preserved byte-for-byte: layers no body ever reaches
// must not perturb the trajectory at all -- the same guard the distant-structure
// test makes for structures.
TEST(ReplayTest, UnreachableLayersLeaveTrajectoryByteIdentical) {
    GameMap const terrain_only = makeFlatMap();
    GameMap with_distant = makeFlatMap();
    with_distant.layers.push_back(flatLayer(500.0F));
    with_distant.layers.push_back(flatLayer(520.0F));
    WorldState const initial = makeInitialWorld();
    int const ticks = 200;
    std::vector<WorldInput> const inputs = makeInputScript(ticks, initial.agents.size());

    WorldState plain = initial;
    WorldState layered = initial;
    for (int t = 0; t < ticks; ++t) {
        plain = stepWorld(plain, inputs[t], terrain_only);
        layered = stepWorld(layered, inputs[t], with_distant);
        ASSERT_EQ(signature(layered), signature(plain))
            << "an unreachable layer perturbed the terrain-only sim at tick " << t;
    }
}

// A slab pierced by one round shaft, over makeFlatMap's terrain: a 5x5 grid of
// 8 m cells centred on world (0, 0), with a circular void region carving the
// whole [ceiling, top] slab away inside a 4 m radius. The slab is deep so the
// shaft's derived boundary spans a z range worth riding.
GameMap makeShaftMap() {
    GameMap map;
    std::uint32_t const grid = 5;
    std::size_t const cells = grid * grid;
    map.cell_size_m = 8.0;
    map.width_m = (grid - 1) * map.cell_size_m;
    map.depth_m = map.width_m;

    auto layer_at = [&](float height_m) {
        MapLayer layer;
        layer.grid_width = grid;
        layer.grid_height = grid;
        layer.heights_m.assign(cells, height_m);
        layer.normals_xyz_m.assign(cells * 3, 0.0F);
        for (std::size_t i = 0; i < cells; ++i) layer.normals_xyz_m[i * 3 + 2] = 1.0F;
        return layer;
    };
    map.layers = {layer_at(0.0F), layer_at(3.0F), layer_at(30.0F)};

    Region shaft;
    shaft.shape = RegionShape::k_circle;
    shaft.sign = RegionSign::k_void;
    shaft.extent = RegionExtent::k_layer_gap;
    shaft.base_layer = 1;
    shaft.radius_mm = 4000.0;
    map.regions.push_back(shaft);
    buildRegionIndex(&map);
    return map;
}

// A wall-riding trajectory re-simulates identically: agents launched up a shaft
// on free heading, holding ski against its walls, exercise the wall sweep and the
// ski field on a steep face -- all of which must stay pure and boundary-rounded
// like the rest of the layer query.
TEST(ReplayTest, WallRideWorldReSimulatesIdentically) {
    GameMap const map = makeShaftMap();
    WorldState initial = makeInitialWorld();
    initial.rules.constraint = freeHeading();
    for (PlayerState& agent : initial.agents) {
        agent.live.body.position.z = exactLengthFromMm(8000);
        agent.live.body.prev_position = agent.live.body.position;
        agent.live.body.velocity = Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 12'000 * (mm / s)};
    }
    // Starting the ego partway out toward the 4000mm-radius wall (rather than dead-centre) keeps
    // this test's own "it must actually touch a wall" premise true: the script's dashes alone do
    // not carry a centred start to the wall.
    initial.agents[0].live.body.position.x =
        initial.agents[0].live.body.position.x + exactLengthFromMm(3400);
    initial.agents[0].live.body.prev_position = initial.agents[0].live.body.position;
    initial.projectiles.clear();
    int const ticks = 300;
    std::vector<WorldInput> const inputs = makeUnclampedInputScript(ticks, initial.agents.size());

    std::vector<std::vector<std::int64_t>> trajectory_a;
    trajectory_a.reserve(ticks);
    WorldState a = initial;
    bool rode_a_wall = false;
    for (int t = 0; t < ticks; ++t) {
        a = stepWorld(a, inputs[t], map);
        for (PlayerState const& agent : a.agents)
            rode_a_wall = rode_a_wall || (agent.live.body.skiing &&
                                          isSkiLockFace(agent.live.body.ski_normal, skiUp(agent)));
        trajectory_a.push_back(signature(a));
    }
    EXPECT_TRUE(rode_a_wall) << "the script never actually skied a shaft wall";

    WorldState b = initial;
    for (int t = 0; t < ticks; ++t) {
        b = stepWorld(b, inputs[t], map);
        ASSERT_EQ(signature(b), trajectory_a[t]) << "wall-ride replay diverged at tick " << t;
    }
}

TEST(ReplayTest, EventsOutDoesNotPerturbTheSim) {
    GameMap const map = makeFlatMap();
    WorldState const initial = makeInitialWorld();
    int const ticks = 150;
    std::vector<WorldInput> const inputs = makeInputScript(ticks, initial.agents.size());

    WorldState with_events = initial;
    WorldState without_events = initial;
    for (int t = 0; t < ticks; ++t) {
        WorldStepEvents events;
        with_events = stepWorld(with_events, inputs[t], map, nullptr, &events);
        without_events = stepWorld(without_events, inputs[t], map, nullptr, nullptr);
        ASSERT_EQ(signature(with_events), signature(without_events))
            << "events_out perturbed the sim at tick " << t;
    }
}

// DespawnEvent is emitted for every impact/proximity/fuse despawn -- both
// exploding kinds (grenade) and non-exploding kinds (chaingun). An exploding
// kind produces BOTH a despawn and an explosion with the same projectile_id;
// a non-exploding kind produces only the despawn.
TEST(ReplayTest, StepWorldEmitsDespawnEvents) {
    GameMap const map = makeFlatMap();
    WorldState world = makeInitialWorld();
    int const ticks = 300;
    std::vector<WorldInput> const inputs = makeInputScript(ticks, world.agents.size());

    int despawn_count = 0;
    bool chaingun_despawn_without_explosion = false;
    bool grenade_despawn_with_explosion = false;
    for (int t = 0; t < ticks; ++t) {
        WorldStepEvents events;
        world = stepWorld(world, inputs[t], map, /*timing_out=*/nullptr, &events);
        for (DespawnEvent const& d : events.despawns) {
            ++despawn_count;
            EXPECT_EQ(toNanos(d.tick), toNanos(world.tick));

            // Check if this despawn has a matching explosion (same projectile_id).
            bool has_matching_explosion = false;
            for (ExplosionEvent const& e : events.explosions) {
                if (e.projectile_id == d.projectile_id) {
                    has_matching_explosion = true;
                    EXPECT_EQ(e.owner, d.owner);
                    EXPECT_EQ(e.weapon, d.weapon);
                    EXPECT_EQ(toNanos(e.tick), toNanos(d.tick));
                }
            }

            if (weapon::projectile(d.weapon) == weapon::ProjectileType::k_bullet_light &&
                !has_matching_explosion) {
                chaingun_despawn_without_explosion = true;
            }
            if (weapon::projectile(d.weapon) == weapon::ProjectileType::k_grenade &&
                has_matching_explosion) {
                grenade_despawn_with_explosion = true;
            }
        }
    }
    EXPECT_GT(despawn_count, 0);
    EXPECT_TRUE(chaingun_despawn_without_explosion)
        << "a non-exploding kind (chaingun) should despawn without an explosion";
    EXPECT_TRUE(grenade_despawn_with_explosion)
        << "an exploding kind (grenade) should produce both a despawn and an explosion";
}

// The arm's own fields (arm.charge_ns/arm.cooldown_remaining/
// arm_item) and the thrown rounds are as pure a function of (prev, input,
// map) as the rest of step(), so a recorded throw_held duty cycle re-simulates
// bit-identically too.
std::vector<std::int64_t> armSignature(WorldState const& w) {
    std::vector<std::int64_t> sig;
    for (PlayerState const& a : w.agents) {
        sig.push_back(toNanos(a.live.arm.charge_ns));
        sig.push_back(toNanos(a.live.arm.cooldown_remaining));
        sig.push_back(static_cast<std::int64_t>(a.live.arm.item));
    }
    return sig;
}

TEST(ReplayTest, ArmFieldsReplayIdentically) {
    GameMap const map = makeFlatMap();
    WorldState const initial = makeInitialWorld();
    int const ticks = 300;
    std::vector<WorldInput> inputs = makeInputScript(ticks, initial.agents.size());
    // A duty cycle of its own (independent of the existing fire/jet/ski
    // cycles already in makeInputScript), long enough to commit, hold well
    // past spin-up, and release -- so the script actually exercises a launch.
    for (int t = 0; t < ticks; ++t) {
        if (!inputs[t].agent_inputs.empty())
            std::get<PlayerIntents>(inputs[t].agent_inputs[0].decisions).throw_held = (t % 70) < 55;
    }

    std::vector<std::vector<std::int64_t>> trajectory_a;
    trajectory_a.reserve(ticks);
    WorldState a = initial;
    bool ever_launched = false;
    for (int t = 0; t < ticks; ++t) {
        WorldStepEvents events;
        a = stepWorld(a, inputs[t], map, nullptr, &events);
        trajectory_a.push_back(armSignature(a));
        for (FireEvent const& fire : events.fires) {
            ever_launched = ever_launched || weapon::isArmThrowable(fire.weapon);
        }
    }
    EXPECT_TRUE(ever_launched) << "the script never actually exercised a throw";

    WorldState b = initial;
    for (int t = 0; t < ticks; ++t) {
        b = stepWorld(b, inputs[t], map);
        ASSERT_EQ(armSignature(b), trajectory_a[t]) << "arm-field replay diverged at tick " << t;
    }
}

// Melee swings latched at a varying (yaw, pitch) replay bit-for-bit --
// the new swing-plane trig (meleeSwingDirection/meleeSwingNormal, the tilted arc/thickness tests
// and the 3D knockback) is exactly the kind of new floating-point surface this file exists to
// guard. The target sits exactly on tick 0's own aim ray (melee_pressed is already true and the
// cooldown starts at 0, so the very first tick commits and lands), guaranteeing at least one hit
// without depending on any LATER tick's own pitch value.
TEST(ReplayTest, MeleeSwingsWithVaryingPitchReSimulateIdentically) {
    GameMap const map = makeFlatMap();
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_melee);

    auto const first_pitch = static_cast<std::int16_t>(((0 * 137) % 12000) - 6000);
    Vec3<double> const first_aim = aimDirFromYawPitch(0.0, pitchFromQuantum(first_pitch));
    double const distance_mm = spec.range.numerical_value_in(mm) * 0.6;

    WorldState initial;
    initial.rules.slice = Slice{};
    PlayerState const attacker = makeAgent(0, 0.0, 0.0, 5000.0, suit::SuitType::k_light);
    PlayerState const target =
        makeAgent(1, first_aim.x * distance_mm, first_aim.y * distance_mm,
                  5000.0 + first_aim.z * distance_mm, suit::SuitType::k_light);
    initial.agents = {attacker, target};

    int const ticks = 300;
    std::vector<WorldInput> inputs;
    inputs.reserve(ticks);
    for (int t = 0; t < ticks; ++t) {
        PlayerInputState attacker_in;
        attacker_in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * 10'000'000);
        attacker_in.intents.melee_pressed =
            (t % 90) < 3;  // presses well past the reload each cycle
        attacker_in.controls.view_pitch =
            static_cast<std::int16_t>(((t * 137) % 12000) - 6000);  // sweeps a varied pitch
        WorldInput wi;
        wi.agent_inputs = {attacker_in, PlayerInputState{}};
        inputs.push_back(std::move(wi));
    }

    auto const melee_signature = [](WorldState const& w) {
        std::vector<std::int64_t> sig = signature(w);
        for (PlayerState const& a : w.agents) {
            sig.push_back(static_cast<std::int64_t>(a.live.melee.swing_yaw));
            sig.push_back(static_cast<std::int64_t>(a.live.melee.swing_pitch));
            sig.push_back(toNanos(a.live.melee.swing_remaining_ns));
        }
        return sig;
    };

    std::vector<std::vector<std::int64_t>> trajectory_a;
    trajectory_a.reserve(ticks);
    WorldState a = initial;
    for (int t = 0; t < ticks; ++t) {
        a = stepWorld(a, inputs[t], map);
        trajectory_a.push_back(melee_signature(a));
    }
    ASSERT_GT(a.agents.size(), 1u);
    EXPECT_LT(a.agents[1].live.vitals.armor, 500)
        << "test setup: the first swing (t=0) never actually landed";

    WorldState b = initial;
    for (int t = 0; t < ticks; ++t) {
        b = stepWorld(b, inputs[t], map);
        ASSERT_EQ(melee_signature(b), trajectory_a[t])
            << "pitched-melee replay diverged at tick " << t;
    }
}

// A shotgun volley's multi-pellet spawn (world_step.cpp's
// own fire loop, one call per weapon::describe(...).firing.pellets) must be exactly as
// reproducible as a single-projectile weapon -- replaying the identical
// (initial, input) pair twice must yield byte-identical pellet ids and
// positions, not just the same COUNT of pellets.
TEST(ReplayTest, ShotgunVolleyReplaysWithIdenticalProjectileIdsAndPositions) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.rules.slice = Slice{};
    PlayerState agent = makeAgent(0, 0.0, 0.0, 5000.0, suit::SuitType::k_light);
    agent.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_shotgun;
    agent.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    initial.agents.push_back(agent);

    PlayerInputState fire;
    fire.intents.select_slot = agent.live.slots.current;
    fire.controls.fire_held = true;
    fire.intents.fire_pressed = true;
    fire.controls.aim_target = Vec3Point<ExactLength>{500'000 * mm, 0 * mm, 5000 * mm};
    WorldInput input_msg;
    input_msg.agent_inputs.push_back(fire);

    WorldState const a = stepWorld(initial, input_msg, map);
    WorldState const b = stepWorld(initial, input_msg, map);

    ASSERT_EQ(a.projectiles.size(), b.projectiles.size());
    ASSERT_FALSE(a.projectiles.empty()) << "test setup: the shotgun never actually fired";
    for (std::size_t i = 0; i < a.projectiles.size(); ++i) {
        EXPECT_EQ(a.projectiles[i].spawn.id, b.projectiles[i].spawn.id) << "pellet " << i;
        EXPECT_EQ(toMillimeters(a.projectiles[i].live.position.x),
                  toMillimeters(b.projectiles[i].live.position.x))
            << "pellet " << i;
        EXPECT_EQ(toMillimeters(a.projectiles[i].live.position.y),
                  toMillimeters(b.projectiles[i].live.position.y))
            << "pellet " << i;
        EXPECT_EQ(toMillimeters(a.projectiles[i].live.position.z),
                  toMillimeters(b.projectiles[i].live.position.z))
            << "pellet " << i;
    }
}

// A world with a protector-placing heavy, a ground_mine-placing light, a
// pre-existing settled mine near a third agent's path, and a projectile the eventual turret may
// track -- the whole new tick order (placement, protector pass, mine conversion, mine pass,
// bounds, mine chain explosions) must replay bit-for-bit exactly like every other stepWorld path.
TEST(ReplayTest, ProtectorAndMinePlacementWorldReSimulatesIdentically) {
    GameMap const map = makeFlatMap();

    WorldState initial;
    initial.rules.slice = Slice{};
    initial.tick = tickFromNanos(0);

    PlayerState protector_placer = makeAgent(0, 0.0, 0.0, 5000.0, suit::SuitType::k_heavy);
    protector_placer.live.arm.item = ArmItem::k_protector_turret;
    protector_placer.live.arm.items_ready =
        armCapacity(suit::SuitType::k_heavy, ArmItem::k_protector_turret);
    initial.agents.push_back(protector_placer);

    PlayerState mine_placer = makeAgent(1, 3000.0, 0.0, 5000.0, suit::SuitType::k_light);
    mine_placer.spawn.arm_weapon =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_placed, weapon::PayloadType::k_explosive);
    mine_placer.live.arm.items_ready = suit::describe(suit::SuitType::k_light).grenades;
    initial.agents.push_back(mine_placer);

    PlayerState walker = makeAgent(2, -4000.0, 0.0, 5000.0, suit::SuitType::k_light);
    initial.agents.push_back(walker);

    DeployableState existing_mine;
    existing_mine.spawn.id = 500;
    existing_mine.spawn.owner = 0;
    existing_mine.spawn.kind = DeployableKind::k_mine;
    existing_mine.spawn.center = Vec3Point<ExactLength>{-2000 * mm, 0 * mm, 5050 * mm};
    existing_mine.spawn.half_extents = deployableHalfExtents(DeployableKind::k_mine);
    existing_mine.live.hitpoints = k_mine_hitpoints;
    existing_mine.spawn.hitpoints_max = k_mine_hitpoints;
    initial.deployables.push_back(existing_mine);
    initial.next_deployable_id = 501;

    ProjectileState disc = makeProjectile(weapon::ProjectileType::k_disc, 1'000'003, 6000.0, 0.0,
                                          5000.0, 0.0, 0.0, 0.0);
    disc.spawn.owner_team = 3;  // hostile to any team-0 turret
    disc.live.motion = ProjectileMotion::k_free;
    initial.projectiles.push_back(disc);

    int const ticks = 130;
    std::vector<WorldInput> out;
    out.reserve(static_cast<std::size_t>(ticks));
    for (int t = 0; t < ticks; ++t) {
        // Both placers hold the arm for 70 ticks (well past the 50-tick spinup), then release --
        // both placements land on the same tick, exercising the protector cap-replacement scan
        // (a no-op here, first placement) and deployPlacement side by side.
        bool const holding = t < 70;
        PlayerInputState protector_input;
        protector_input.intents.throw_held = holding;
        protector_input.controls.aim_target = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 5900 * mm};
        PlayerInputState mine_input;
        mine_input.intents.throw_held = holding;
        mine_input.controls.aim_target = Vec3Point<ExactLength>{8000 * mm, 0 * mm, 5900 * mm};
        PlayerInputState walker_input;
        walker_input.controls.move_right = true;  // walks toward the pre-existing mine

        WorldInput wi;
        wi.agent_inputs = {protector_input, mine_input, walker_input};
        out.push_back(std::move(wi));
    }
    std::vector<WorldInput> const inputs = out;

    std::vector<std::vector<std::int64_t>> trajectory_a;
    trajectory_a.reserve(static_cast<std::size_t>(ticks));
    WorldState a = initial;
    for (int t = 0; t < ticks; ++t) {
        a = stepWorld(a, inputs[static_cast<std::size_t>(t)], map);
        trajectory_a.push_back(signature(a));
    }

    WorldState b = initial;
    for (int t = 0; t < ticks; ++t) {
        b = stepWorld(b, inputs[static_cast<std::size_t>(t)], map);
        ASSERT_EQ(signature(b), trajectory_a[static_cast<std::size_t>(t)])
            << "deployables replay diverged at tick " << t;
    }

    // Guard against a vacuously-true test: both placements must actually have happened.
    bool saw_protector = false;
    bool saw_placed_mine = false;
    for (DeployableState const& d : a.deployables) {
        if (d.spawn.kind == DeployableKind::k_protector_turret) saw_protector = true;
        if (d.spawn.kind == DeployableKind::k_mine && d.spawn.id != existing_mine.spawn.id)
            saw_placed_mine = true;
    }
    EXPECT_TRUE(saw_protector) << "test setup: the protector was never placed";
    EXPECT_TRUE(saw_placed_mine) << "test setup: the ground_mine was never placed";
}

// A thrown impact rubber grenade bursts on the floor, its patch bounces a falling agent and a
// bouncy round, and the whole run -- patches included -- re-simulates bit-for-bit.
TEST(ReplayTest, RubberThrowAndBounceWorldReSimulatesIdentically) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.rules.slice = Slice{};
    weapon::WeaponType const grenade = weapon::WeaponType::k_grenade_impact_rubber;
    PlayerState thrower = makeAgent(0, 0.0, 0.0, 0.0, suit::SuitType::k_medium);
    thrower.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = grenade;
    thrower.spawn.arm_weapon = grenade;
    thrower.live.arm.item = armItemForWeapon(grenade);
    thrower.live.arm.items_ready = armCapacity(thrower.spawn.suit_type, thrower.live.arm.item);
    // Falls onto the spot the grenade is aimed at, late enough for the patch to be there.
    PlayerState faller = makeAgent(1, 3000.0, 0.0, 30'000.0, suit::SuitType::k_light);
    initial.agents = {thrower, faller};
    initial.projectiles.push_back(makeProjectile(weapon::ProjectileType::k_grenade, 1'000'003,
                                                 3000.0, 1500.0, 20'000.0, 0.0, 0.0, 0.0));
    initial.projectiles.back().spawn.weapon = weapon::WeaponType::k_grenade_bouncy_explosive;

    int const ticks = 400;
    std::vector<WorldInput> inputs;
    for (int t = 0; t < ticks; ++t) {
        PlayerInputState in;
        in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t + 1) * 10'000'000);
        in.controls.aim_target = Vec3Point<ExactLength>{3000 * mm, 0 * mm, 0 * mm};
        in.intents.throw_held = t < 20;
        WorldInput wi;
        wi.agent_inputs = {in, PlayerInputState{}};
        inputs.push_back(std::move(wi));
    }

    auto const rubber_signature = [](WorldState const& w) {
        std::vector<std::int64_t> sig = signature(w);
        sig.push_back(static_cast<std::int64_t>(w.rubber_patches.size()));
        for (RubberPatch const& p : w.rubber_patches) {
            sig.push_back(toMillimeters(p.center.x));
            sig.push_back(toMillimeters(p.center.y));
            sig.push_back(toMillimeters(p.center.z));
            sig.push_back(static_cast<std::int64_t>(p.source_weapon));
            sig.push_back(toNanos(p.spawn_tick));
        }
        return sig;
    };

    std::vector<std::vector<std::int64_t>> trajectory_a;
    WorldState a = initial;
    bool saw_patch = false;
    bool faller_rose = false;
    for (int t = 0; t < ticks; ++t) {
        a = stepWorld(a, inputs[static_cast<std::size_t>(t)], map);
        trajectory_a.push_back(rubber_signature(a));
        if (!a.rubber_patches.empty()) saw_patch = true;
        for (PlayerState const& p : a.agents) {
            if (saw_patch && p.spawn.agent_id == 1 && p.live.body.velocity.z > 0 * mm / s) {
                faller_rose = true;
            }
        }
    }

    WorldState b = initial;
    for (int t = 0; t < ticks; ++t) {
        b = stepWorld(b, inputs[static_cast<std::size_t>(t)], map);
        ASSERT_EQ(rubber_signature(b), trajectory_a[static_cast<std::size_t>(t)])
            << "rubber replay diverged at tick " << t;
    }
    EXPECT_TRUE(saw_patch) << "test setup: the rubber grenade never burst";
    EXPECT_TRUE(faller_rose) << "test setup: the faller never bounced on the patch";
}

}  // namespace
}  // namespace unbound
