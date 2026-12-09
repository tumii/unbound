/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/game_server.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/impact_damage.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/rules/match.hpp"
#include "src/unbound/rules/shootout.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/score_rules.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/suit_cap.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/flag.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/match_stats.hpp"
#include "unbound/state/stats.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The headless GameServer must (a) run the same deterministic kernel -- two
// servers fed identical inputs produce byte-identical snapshots every tick;
// (b) assign stable ids and route each agent's buffered input to it; and
// (c) emit snapshots that decode back to the authoritative state.
namespace unbound {
namespace {

// Fixtures (flat map, agents) come from testing/net_test_util.hpp, shared
// across the netcode suites.
constexpr std::int64_t k_tick_ns = k_test_tick_ns;
constexpr std::int64_t k_second_ns = 1'000'000'000;

// A firing, moving input for the shooter aimed down the slice toward the target.
PlayerInputState shooterInput(int t) {
    PlayerInputState in;
    in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * k_tick_ns);
    in.controls.move_right = (t / 10) % 2 == 0;
    in.controls.jet_held = (t % 3) != 0;
    in.controls.fire_held = (t % 50) < 40;
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    in.controls.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 1500 * mm};
    return in;
}

TEST(GameServerTest, TwoServersWithIdenticalInputsProduceIdenticalSnapshots) {
    GameServer a(makeFlatMap(), Slice{}, 512);
    GameServer b(makeFlatMap(), Slice{}, 512);
    // Same join order -> same ids on both.
    std::uint64_t const shooter_a = a.addAgent(makeAgent(0.0, 5000.0));
    a.addAgent(makeAgent(6000.0, 5000.0));
    std::uint64_t const shooter_b = b.addAgent(makeAgent(0.0, 5000.0));
    b.addAgent(makeAgent(6000.0, 5000.0));
    ASSERT_EQ(shooter_a, shooter_b);

    for (int t = 1; t <= 200; ++t) {
        a.setInput(shooter_a, shooterInput(t));
        b.setInput(shooter_b, shooterInput(t));
        a.tick();
        b.tick();
        ASSERT_EQ(a.snapshot(), b.snapshot()) << "server snapshots diverged at tick " << t;
    }
}

TEST(GameServerTest, AssignsStableIdsFromOneAndRoutesInputByAgent) {
    GameServer server(makeFlatMap(), Slice{}, 128);
    std::uint64_t const shooter = server.addAgent(makeAgent(0.0, 3000.0));
    std::uint64_t const bystander = server.addAgent(makeAgent(6000.0, 3000.0));
    EXPECT_EQ(shooter, 1u);  // server ids start at 1 (0 is the client-local ego)
    EXPECT_EQ(bystander, 2u);

    // Only the shooter fires; run past the owner self-collision grace so its
    // rounds exist as real projectiles owned by its id.
    std::size_t rounds_seen = 0;
    for (int t = 1; t <= 40; ++t) {
        server.setInput(shooter, shooterInput(t));
        server.tick();
        for (ProjectileState const& p : server.state().projectiles) {
            EXPECT_EQ(p.spawn.owner, shooter);  // every shot is owned by the firer's stable id
            ++rounds_seen;
        }
    }
    EXPECT_GT(rounds_seen, 0u);
}

// The tick-tag contract: a queued input applies at EXACTLY the tick its
// timestamp names -- not on arrival, not in arrival order -- and a tag
// at/before the current tick is dropped as late, never misapplied.
TEST(GameServerTest, TickTaggedInputAppliesExactlyAtItsTaggedTick) {
    GameMap const map = makeFlatMap();
    GameServer server(map, Slice{}, 128);
    std::uint64_t const shooter = server.addAgent(makeAgent(0.0, 3000.0));
    server.setAuthored(shooter);

    auto tagged = [](int t, bool fire) {
        PlayerInputState in;
        in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * k_tick_ns);
        in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        in.controls.fire_held = fire;
        in.controls.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 1500 * mm};
        return in;
    };
    // The whole burst is queued up-front (the client leads the server), with fire held from the
    // switch at tick 1 through the first tick the new slot may fire (the switch gate,
    // `slot_switch_duration` after the switch, and the chaingun's spin-up counted from the switch
    // tick): each tick's controls, and the actions a client deciding from
    // these intents performs (the switch at tick 1, the shot at `fire_tick`), each list tagged by
    // its tick.
    PlayerState const& shooter_state = server.state().agents.front();
    int const switch_ready_tick =
        1 + static_cast<int>(
                toNanos(suit::describe(shooter_state.spawn.suit_type).slot_switch_duration) /
                k_tick_ns);
    int const spun_up_tick = static_cast<int>(
        toNanos(weaponSpinup(shooter_state.spawn.loadout
                                 .weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)])) /
        k_tick_ns);
    int const fire_tick = std::max(switch_ready_tick, spun_up_tick);
    WorldState predicted = server.state();
    std::uint64_t seq = 1;
    for (int t = 1; t <= fire_tick + 1; ++t) {
        PlayerInputState const in = tagged(t, t <= fire_tick);
        WorldInput world_input;
        world_input.agent_inputs.push_back(in);
        WorldStepEvents events;
        predicted = stepWorld(predicted, world_input, map, nullptr, &events);
        std::vector<AgentAction> actions;
        for (AgentActionRecord const& record : events.actions) {
            actions.push_back(record.action);
            actions.back().seq = seq++;
        }
        server.queueControls(shooter, in.controls);
        if (!actions.empty()) server.queueActions(shooter, actions);
    }

    for (int t = 1; t < fire_tick; ++t) {
        server.tick();  // -> tick t (the weapon switch is requested at tick 1)
        EXPECT_TRUE(server.state().projectiles.empty()) << t;
    }
    server.tick();  // -> fire_tick: the tagged fire lands here and only here
    EXPECT_EQ(server.state().projectiles.size(), 1u);
    EXPECT_EQ(server.lateControlsDropped(), 0);

    // A tag for an already-produced tick is dropped; the tick it named was not a coast.
    server.queueControls(shooter, tagged(2, true).controls);
    EXPECT_EQ(server.lateControlsDropped(), 0);
    server.tick();  // -> fire_tick + 1: the held-false tag applies; no second shot
    EXPECT_EQ(server.state().projectiles.size(), 1u);
    EXPECT_EQ(server.lateControlsDropped(), 0);

    // A produced tick without controls tagged for it is a coast and counts.
    server.tick();
    EXPECT_EQ(server.lateControlsDropped(), 1);
}

// Finds the agent with `id` in `world.agents`, or nullptr.
PlayerState const* findAgent(WorldState const& world, std::uint64_t id) {
    for (PlayerState const& a : world.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

// tick()'s "no input on record" fallback: a fresh agent's very first tick, with no setInput/
// queueControls ever made for it, steps on a default input whose select_slot is empty -- it must
// never read as an unwanted switch to melee.
TEST(GameServerTest, FreshAgentWithNoBufferedInputKeepsItsSpawnedSlotOnItsFirstTick) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    PlayerState spawned = makeAgent(0.0, 1000.0);
    spawned.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);  // not melee
    std::uint64_t const id = server.addAgent(spawned);

    server.tick();  // no input ever queued for this id

    PlayerState const* agent = findAgent(server.state(), id);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->live.slots.current, static_cast<std::uint8_t>(InventorySlot::k_weapon_2))
        << "a fresh agent's first tick must not force it back to melee";
}

// resetAgent's own contract: the tick right after it erases the OLD life's buffered input. A
// respawn granted a non-melee slot (e.g. a weapon grant) must not be switched away by a stale
// input still on record from the previous life.
TEST(GameServerTest, ResetAgentErasesTheOldInputSoTheRespawnedSlotSurvivesTheNextTick) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));  // spawns on melee (slot 0)

    // The old life's buffered input explicitly asks for melee, and one tick puts it "on record".
    PlayerInputState melee_input;
    melee_input.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_melee);
    server.setInput(id, melee_input);
    server.tick();

    // Respawn with a fresh body already equipped with a non-melee slot; no input is queued for
    // this new life.
    PlayerState respawned = makeAgent(0.0, 1000.0, id);
    respawned.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    server.resetAgent(id, respawned);
    server.tick();

    PlayerState const* agent = findAgent(server.state(), id);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->live.slots.current, static_cast<std::uint8_t>(InventorySlot::k_weapon_2))
        << "resetAgent must erase the old life's input, not coast it into the new one";
}

// setInput's latest-wins coasting: once a real input has requested a non-melee slot, every
// subsequent tick that never calls setInput again reapplies that SAME buffered input (see
// setInput's own doc) -- the switch it requested must survive coasting, not revert.
TEST(GameServerTest, ACoastedTickAfterOneRealSlotSwitchInputStillHoldsTheRequestedSlot) {
    GameServer server(makeFlatMap(), Slice{}, 32);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));  // spawns on melee

    PlayerInputState switch_input;
    switch_input.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    server.setInput(id, switch_input);
    server.tick();  // one real input requesting the switch

    // Coast: no further setInput calls, so the server keeps reapplying switch_input.
    for (int t = 0; t < 10; ++t) server.tick();

    PlayerState const* agent = findAgent(server.state(), id);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->live.slots.current, static_cast<std::uint8_t>(InventorySlot::k_weapon_2));
}

// Regression guard for "the host's dead ego lingers as a corpse": stepWorld does not retain
// the k_ego_agent_id agent through death. Death is signaled by absence, so the ego
// is pruned like everyone else -- and respawn re-adds it under the same id.
TEST(GameServerTest, DeadEgoIsPrunedAndRespawnsById) {
    WorldState initial;
    PlayerState ego = makeAgent(0.0, 5000.0, k_ego_agent_id);
    ego.live.vitals.armor = 0;  // already dead: the next tick's prune must remove it
    initial.agents = {ego};
    GameServer server(makeFlatMap(), initial, 64);

    server.tick();
    EXPECT_TRUE(server.state().agents.empty()) << "dead ego was retained as a corpse";

    server.resetAgent(k_ego_agent_id, makeAgent(1000.0, 5000.0, k_ego_agent_id));
    ASSERT_EQ(server.state().agents.size(), 1u);
    EXPECT_EQ(server.state().agents.front().spawn.agent_id, k_ego_agent_id);
}

// A body held until release.
PlayerState heldUntilRelease(double x_mm) {
    PlayerState body = makeAgent(x_mm, 1000.0);
    body.live.vitals.spawn_hold_remaining_ns = 30'000'000 * ns;
    body.spawn.hold_until_release = true;
    return body;
}

TEST(GameServerReleaseSpawnHoldTest, ClearsTheFlagAndTheBodyGoesLiveTwoTicksLater) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const id = server.addAgent(heldUntilRelease(0.0));
    for (int t = 0; t < 20; ++t) server.tick();
    PlayerState const* held = findAgent(server.state(), id);
    ASSERT_NE(held, nullptr);
    EXPECT_GT(held->live.vitals.spawn_hold_remaining_ns, 0 * ns) << "still held long past its hold";

    EXPECT_TRUE(server.releaseSpawnHold(id));
    PlayerState const* released = findAgent(server.state(), id);
    ASSERT_NE(released, nullptr);
    EXPECT_FALSE(released->spawn.hold_until_release);

    server.tick();
    ASSERT_NE(findAgent(server.state(), id), nullptr);
    EXPECT_EQ(findAgent(server.state(), id)->live.vitals.spawn_hold_remaining_ns, 0 * ns)
        << "the first tick after the release is the last held one";
}

TEST(GameServerReleaseSpawnHoldTest, AnUnreleasedTwinStaysHeld) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const a = server.addAgent(heldUntilRelease(0.0));
    std::uint64_t const b = server.addAgent(heldUntilRelease(3000.0));
    for (int t = 0; t < 10; ++t) server.tick();
    ASSERT_TRUE(server.releaseSpawnHold(a));
    for (int t = 0; t < 5; ++t) server.tick();
    ASSERT_NE(findAgent(server.state(), b), nullptr);
    EXPECT_TRUE(findAgent(server.state(), b)->spawn.hold_until_release);
    EXPECT_GT(findAgent(server.state(), b)->live.vitals.spawn_hold_remaining_ns, 0 * ns);
    ASSERT_NE(findAgent(server.state(), a), nullptr);
    EXPECT_EQ(findAgent(server.state(), a)->live.vitals.spawn_hold_remaining_ns, 0 * ns);
}

TEST(GameServerReleaseSpawnHoldTest, FalseForAnUnknownAgent) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    (void)server.addAgent(heldUntilRelease(0.0));
    EXPECT_FALSE(server.releaseSpawnHold(999));
}

TEST(GameServerReleaseSpawnHoldTest, FalseAndNothingChangesForABodyWithoutTheFlag) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    PlayerState plain_held = makeAgent(0.0, 1000.0);
    plain_held.live.vitals.spawn_hold_remaining_ns = 500'000'000 * ns;
    std::uint64_t const id = server.addAgent(plain_held);
    std::vector<std::byte> const before = serializeWorldState(server.state());
    EXPECT_FALSE(server.releaseSpawnHold(id));
    EXPECT_EQ(serializeWorldState(server.state()), before);
}

TEST(GameServerReleaseSpawnHoldTest, ASecondReleaseIsFalse) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const id = server.addAgent(heldUntilRelease(0.0));
    EXPECT_TRUE(server.releaseSpawnHold(id));
    EXPECT_FALSE(server.releaseSpawnHold(id));
}

TEST(GameServerReleaseSpawnHoldTest, ABodyReleasedBeforeItsHoldRanCountsDownNormally) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const id = server.addAgent(heldUntilRelease(0.0));  // a 3-tick hold
    ASSERT_TRUE(server.releaseSpawnHold(id));
    for (int t = 0; t < 3; ++t) server.tick();
    ASSERT_NE(findAgent(server.state(), id), nullptr);
    EXPECT_EQ(findAgent(server.state(), id)->live.vitals.spawn_hold_remaining_ns, 0 * ns);
}

TEST(GameServerTest, SnapshotDecodesToAuthoritativeState) {
    GameServer server(makeFlatMap(), Slice{}, 128);
    std::uint64_t const shooter = server.addAgent(makeAgent(0.0, 4000.0));
    server.addAgent(makeAgent(6000.0, 4000.0));
    for (int t = 1; t <= 60; ++t) {
        server.setInput(shooter, shooterInput(t));
        server.tick();
    }

    WorldState const decoded = deserializeWorldState(server.snapshot());
    WorldState const& authoritative = server.state();
    EXPECT_EQ(toNanos(decoded.tick), toNanos(authoritative.tick));
    ASSERT_EQ(decoded.agents.size(), authoritative.agents.size());
    for (std::size_t i = 0; i < decoded.agents.size(); ++i) {
        EXPECT_EQ(decoded.agents[i].spawn.agent_id, authoritative.agents[i].spawn.agent_id);
        EXPECT_EQ(toMillimeters(decoded.agents[i].live.body.position.x),
                  toMillimeters(authoritative.agents[i].live.body.position.x));
        EXPECT_EQ(toMillimeters(decoded.agents[i].live.body.position.z),
                  toMillimeters(authoritative.agents[i].live.body.position.z));
        EXPECT_EQ(decoded.agents[i].live.vitals.armor, authoritative.agents[i].live.vitals.armor);
    }
    EXPECT_EQ(decoded.projectiles.size(), authoritative.projectiles.size());
}

// The event stream -> stats chain end to end: a projectile owned by 7 kills
// agent 2, and the server's authoritative stats attribute the damage and kill
// to 7, the death to 2, and sample a moving agent's top speed. Attacker (7)
// differs from victim (2), so no owner grace applies to the hit.
TEST(GameServerTest, EventStreamAccumulatesKillDamageAndTopSpeedStats) {
    WorldState initial;
    initial.rules.slice = Slice{};
    PlayerState victim = makeAgent(0.0, 0.0);  // origin
    victim.spawn.agent_id = 2;
    victim.live.vitals.armor = 1;  // one hit kills it
    victim.live.vitals.shield = 0;
    PlayerState attacker = makeAgent(50000.0, 0.0);  // far away, just moving
    attacker.spawn.agent_id = 7;
    attacker.live.body.velocity = Vec3<ExactSpeed>{3000 * mm / s, 0 * mm / s, 0 * mm / s};
    initial.agents = {victim, attacker};
    ProjectileState round;  // owned by 7, overlapping the victim at the origin
    round.spawn.owner = 7;
    round.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    round.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 100 * mm};
    round.live.prev_position = round.live.position;
    round.live.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    initial.projectiles = {round};

    GameServer server(makeFlatMap(), initial, 64);
    for (int t = 0; t < 5; ++t) server.tick();

    auto const& stats = server.stats();
    ASSERT_EQ(stats.count(7), 1u);
    ASSERT_EQ(stats.count(2), 1u);
    EXPECT_GE(stats.at(7).kills, 1);
    EXPECT_GT(stats.at(7).damage_dealt, 0);
    EXPECT_EQ(stats.at(7).damage_taken, 0);
    EXPECT_GT(stats.at(7).top_speed_mm_s, 0);  // the attacker was moving
    EXPECT_GE(stats.at(2).deaths, 1);
    EXPECT_GT(stats.at(2).damage_taken, 0);
    EXPECT_EQ(stats.at(2).kills, 0);

    bool victim_present = false;
    for (PlayerState const& a : server.state().agents) {
        if (a.spawn.agent_id == 2) victim_present = true;
    }
    EXPECT_FALSE(victim_present) << "victim should be pruned after death";
}

// The same kill also produces exactly one k_kill match event, naming
// the victim as subject, the killer as other, the killer's OWN team as winner_team, and the
// killing projectile's kind as detail.
TEST(GameServerTest, KillEmitsExactlyOneKillEventNamingVictimKillerTeamAndWeapon) {
    WorldState initial;
    initial.rules.slice = Slice{};
    PlayerState victim = makeAgent(0.0, 0.0);
    victim.spawn.agent_id = 2;
    victim.live.vitals.armor = 1;
    victim.live.vitals.shield = 0;
    PlayerState attacker = makeAgent(50000.0, 0.0);
    attacker.spawn.agent_id = 7;
    initial.agents = {victim, attacker};
    ProjectileState round;
    round.spawn.owner = 7;
    round.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    round.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 100 * mm};
    round.live.prev_position = round.live.position;
    round.live.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    initial.projectiles = {round};

    GameServer server(makeFlatMap(), initial, 64);
    server.setModeRules(rulesFor(ModeKind::k_tdm));
    ASSERT_TRUE(server.assignTeam(7, 1));  // the killer's own team -- a first assignment, so the
                                           // attacker's seeded body survives it

    std::vector<MatchEventData> kills;
    for (int t = 0; t < 5; ++t) {
        server.tick();
        for (MatchEventData const& e : server.matchEvents()) {
            if (e.kind == MatchEventKind::k_kill) kills.push_back(e);
        }
    }
    ASSERT_EQ(kills.size(), 1u);
    EXPECT_EQ(kills[0].subject_agent, 2u);
    EXPECT_EQ(kills[0].other_agent, 7u);
    EXPECT_EQ(kills[0].winner_team, 1u);
    // the killing weapon (the round below is a bullet no weapon fired: its reference weapon)
    EXPECT_EQ(kills[0].detail,
              static_cast<std::uint8_t>(referenceWeapon(weapon::ProjectileType::k_bullet_light)));
}

// Stable per-player uid (config/game_config.hpp `player_uid`, carried as
// AgentIdentity::uid): a departing agent's stats are archived under its uid,
// and the NEXT agent to announce that same uid resumes them at a fresh agent
// id instead of starting at zero -- how a reconnect keeps its scoreboard row.
// A different uid (or no uid at all) must never see someone else's totals.
// -- setAgentUid/removeAgent's fold rules ---
//
// Appends a fresh victim + attacker pair (a chaingun round spawned already overlapping the
// victim's capsule, so it lands a hit with no velocity needed -- the same trick the old archive
// test used) to `world`, so a subsequent `tick()` credits `attacker_id` with nonzero
// `damage_dealt`. `lane_offset_mm` keeps multiple pairs in the same WorldState from ever
// overlapping each other.
void addDamagingHit(WorldState& world, std::uint64_t attacker_id, double lane_offset_mm) {
    PlayerState victim = makeAgent(lane_offset_mm, 0.0, 90000 + attacker_id);
    victim.live.vitals.armor = 100;
    victim.live.vitals.shield = 0;
    PlayerState attacker = makeAgent(lane_offset_mm + 50000.0, 0.0, attacker_id);
    world.agents.push_back(victim);
    world.agents.push_back(attacker);
    ProjectileState round;
    round.spawn.owner = attacker_id;
    round.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    round.live.position =
        Vec3Point<ExactLength>{exactLengthFromMm(std::llround(lane_offset_mm)), 0 * mm, 100 * mm};
    round.live.prev_position = round.live.position;
    round.live.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    world.projectiles.push_back(round);
}

TEST(GameServerTest, SetAgentUidRemoveThenReAddSameUidFoldsIntoOneRow) {
    WorldState world;
    addDamagingHit(world, 7, 0.0);
    GameServer server(makeFlatMap(), world, 64);
    server.setAgentUid(7, 555);  // the attacker's identity, learned at join
    for (int t = 0; t < 5; ++t) server.tick();
    ASSERT_GT(server.stats().at(7).damage_dealt, 0);
    std::int64_t const damage_before = server.stats().at(7).damage_dealt;

    server.removeAgent(7);  // disconnect: no live twin, so a departed row waits

    // Reconnect with the SAME uid: a fresh connection gets a fresh agent id (7 stays retired),
    // but its stats resume from the departed row -- exactly one row for the player.
    std::uint64_t const returning_id = server.addAgent(makeAgent(50000.0, 0.0), 555);
    EXPECT_NE(returning_id, 7u);
    ASSERT_EQ(server.stats().count(returning_id), 1u);
    EXPECT_EQ(server.stats().at(returning_id).damage_dealt, damage_before);
    EXPECT_EQ(server.stats().count(7), 0u);
}

TEST(GameServerTest, SetAgentUidBothPresentThenRemovingTheOldFoldsIntoTheSurvivor) {
    WorldState world;
    addDamagingHit(world, 7, 0.0);
    addDamagingHit(world, 20, 200000.0);
    GameServer server(makeFlatMap(), world, 64);
    for (int t = 0; t < 5; ++t) server.tick();
    std::int64_t const old_damage = server.stats().at(7).damage_dealt;
    std::int64_t const new_damage = server.stats().at(20).damage_dealt;
    ASSERT_GT(old_damage, 0);
    ASSERT_GT(new_damage, 0);

    server.setAgentUid(7, 555);   // first claimant
    server.setAgentUid(20, 555);  // a second live claimant while 7 is still present: nothing
                                  // moves yet
    EXPECT_EQ(server.stats().at(7).damage_dealt, old_damage);
    EXPECT_EQ(server.stats().at(20).damage_dealt, new_damage);

    server.removeAgent(7);  // the OLD claimant leaves: its row folds into the PRESENT survivor
    EXPECT_EQ(server.stats().count(7), 0u);
    ASSERT_EQ(server.stats().count(20), 1u);
    EXPECT_EQ(server.stats().at(20).damage_dealt, old_damage + new_damage);
    EXPECT_TRUE(server.isPresent(20));
    EXPECT_TRUE(server.isPresent(7))
        << "the folded-away id is gone from stats(), so isPresent falls back to its documented "
           "unknown-id default (true), not a departed reading";
}

// Mirror of the above: removing the NEW claimant instead folds it into the OLD one.
TEST(GameServerTest, SetAgentUidBothPresentThenRemovingTheNewOneFoldsIntoTheOld) {
    WorldState world;
    addDamagingHit(world, 7, 0.0);
    addDamagingHit(world, 20, 200000.0);
    GameServer server(makeFlatMap(), world, 64);
    for (int t = 0; t < 5; ++t) server.tick();
    std::int64_t const old_damage = server.stats().at(7).damage_dealt;
    std::int64_t const new_damage = server.stats().at(20).damage_dealt;
    ASSERT_GT(old_damage, 0);
    ASSERT_GT(new_damage, 0);

    server.setAgentUid(7, 555);
    server.setAgentUid(20, 555);

    server.removeAgent(20);
    EXPECT_EQ(server.stats().count(20), 0u);
    ASSERT_EQ(server.stats().count(7), 1u);
    EXPECT_EQ(server.stats().at(7).damage_dealt, old_damage + new_damage);
    EXPECT_TRUE(server.isPresent(7));
    EXPECT_TRUE(server.isPresent(20))
        << "the folded-away id is gone from stats(), so isPresent falls back to its documented "
           "unknown-id default (true), not a departed reading";
}

TEST(GameServerTest, ZeroUidRemoveLeavesADepartedRowThatALaterZeroUidAgentNeverInherits) {
    WorldState world;
    addDamagingHit(world, 7, 0.0);
    GameServer server(makeFlatMap(), world, 64);
    for (int t = 0; t < 5; ++t) server.tick();
    std::int64_t const damage_before = server.stats().at(7).damage_dealt;
    ASSERT_GT(damage_before, 0);

    server.removeAgent(7);  // uid 0 (never announced): a plain departed row
    EXPECT_FALSE(server.isPresent(7));
    ASSERT_EQ(server.stats().count(7), 1u) << "the row stays for the rest of the match";
    EXPECT_EQ(server.stats().at(7).damage_dealt, damage_before);

    std::uint64_t const later_id = server.addAgent(makeAgent(0.0, 0.0));  // also uid 0 (default)
    EXPECT_NE(later_id, 7u);
    EXPECT_EQ(server.stats().count(later_id), 0u)
        << "a fresh uid-less agent never inherits a departed row";
}

TEST(GameServerTest, SetAgentUidDifferentUidNeverInherits) {
    WorldState world;
    addDamagingHit(world, 7, 0.0);
    GameServer server(makeFlatMap(), world, 64);
    server.setAgentUid(7, 555);
    for (int t = 0; t < 5; ++t) server.tick();
    ASSERT_GT(server.stats().at(7).damage_dealt, 0);

    server.removeAgent(7);
    std::uint64_t const stranger_id = server.addAgent(makeAgent(0.0, 0.0), 909);
    EXPECT_EQ(server.stats().count(stranger_id), 0u);
    EXPECT_TRUE(server.isPresent(stranger_id));
}

TEST(GameServerTest, SetAgentUidCalledTwiceWithTheSameArgumentsDoesNotDoubleFold) {
    WorldState world;
    addDamagingHit(world, 7, 0.0);
    GameServer server(makeFlatMap(), world, 64);
    server.setAgentUid(7, 555);
    for (int t = 0; t < 5; ++t) server.tick();
    server.removeAgent(7);
    std::int64_t const damage_before = server.stats().at(7).damage_dealt;

    std::uint64_t const returning_id = server.addAgent(makeAgent(0.0, 0.0), 555);
    ASSERT_EQ(server.stats().at(returning_id).damage_dealt, damage_before);
    ASSERT_EQ(server.stats().count(7), 0u);

    server.setAgentUid(returning_id, 555);  // repeat call, same arguments
    EXPECT_EQ(server.stats().at(returning_id).damage_dealt, damage_before)
        << "a repeat call must not fold the already-erased old row a second time";
}

TEST(GameServerTest, LateSetAgentUidOnAnAgentThatAlreadyEarnedStatsSumsRatherThanOverwrites) {
    WorldState world;
    addDamagingHit(world, 7, 0.0);        // will become the departed uid owner
    addDamagingHit(world, 20, 200000.0);  // earns its own stats before ever announcing a uid
    GameServer server(makeFlatMap(), world, 64);
    server.setAgentUid(7, 555);
    for (int t = 0; t < 5; ++t) server.tick();
    std::int64_t const old_damage = server.stats().at(7).damage_dealt;
    std::int64_t const already_earned = server.stats().at(20).damage_dealt;
    ASSERT_GT(old_damage, 0);
    ASSERT_GT(already_earned, 0);

    server.removeAgent(7);  // 7 departs; no live twin with uid 555 yet, so its row waits

    server.setAgentUid(20, 555);  // late: 20 already has its own stats
    ASSERT_EQ(server.stats().count(7), 0u);
    EXPECT_EQ(server.stats().at(20).damage_dealt, old_damage + already_earned)
        << "the result is the sum, not an overwrite of 20's own earned stats";
}

TEST(GameServerTest, TeamOfADepartedRowIsUnchanged) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    server.setModeRules(rulesFor(ModeKind::k_tdm));
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 0.0));
    ASSERT_TRUE(server.assignTeam(id, 1));
    server.removeAgent(id);
    EXPECT_FALSE(server.isPresent(id));
    EXPECT_EQ(server.teamOf(id), 1u);
}

// -- A folded-away id's own uid association is
// dropped, so it can never resurface as a later fold's wrong survivor (removeAgent's and
// setAgentUid's own doc). --------------------------------------------------------------------

// Chain of departed folds: uid U owned by 7 (departs, no live twin) -> 20 claims U (fold: 20 =
// 7's stats, 7 erased) -> 20 departs (no live twin -- 7's stale uid record must NOT be mistaken
// for a live claimant) -> a fresh agent claims U (fold: gets the FULL 7+20 sum). Exactly one row
// survives; 7 and 20 are both gone from stats().
TEST(GameServerTest, FoldedAwayIdsUidAssociationNeverResurfacesInAChainOfDepartedFolds) {
    WorldState world;
    addDamagingHit(world, 7, 0.0);
    addDamagingHit(world, 20, 200000.0);
    GameServer server(makeFlatMap(), world, 64);
    for (int t = 0; t < 5; ++t) server.tick();
    std::int64_t const damage_7 = server.stats().at(7).damage_dealt;
    std::int64_t const damage_20 = server.stats().at(20).damage_dealt;
    ASSERT_GT(damage_7, 0);
    ASSERT_GT(damage_20, 0);

    server.setAgentUid(7, 555);
    server.removeAgent(7);  // 7 departs, no live twin yet: a plain departed row

    server.setAgentUid(20, 555);  // 20 claims U: 7's departed row folds into 20
    ASSERT_EQ(server.stats().count(7), 0u);
    ASSERT_EQ(server.stats().at(20).damage_dealt, damage_7 + damage_20);

    server.removeAgent(20);  // 20 departs -- 7's uid record is long gone: must not resurrect it
    EXPECT_EQ(server.stats().count(7), 0u) << "7 must never resurface as a phantom row";
    ASSERT_EQ(server.stats().count(20), 1u) << "20's own row stays, departed, holding the sum";
    EXPECT_FALSE(server.isPresent(20));
    EXPECT_EQ(server.stats().at(20).damage_dealt, damage_7 + damage_20);

    std::uint64_t const survivor_id = server.addAgent(makeAgent(0.0, 0.0), 555);
    EXPECT_NE(survivor_id, 7u);
    EXPECT_NE(survivor_id, 20u);
    ASSERT_EQ(server.stats().count(survivor_id), 1u);
    EXPECT_EQ(server.stats().at(survivor_id).damage_dealt, damage_7 + damage_20)
        << "the new claimant must hold the FULL chain's sum";
    EXPECT_EQ(server.stats().count(7), 0u);
    EXPECT_EQ(server.stats().count(20), 0u);
}

// Live-twin variant: two PRESENT agents share a uid; removing the OLD one folds it into the
// survivor -- then removing the SURVIVOR too must not resurrect the already-folded-away OLD id
// as a phantom live twin. The survivor becomes a departed row holding the combined sum.
TEST(GameServerTest, RemovingTheSurvivorOfALiveTwinFoldNeverResurrectsTheFoldedAwayTwin) {
    WorldState world;
    addDamagingHit(world, 7, 0.0);
    addDamagingHit(world, 20, 200000.0);
    GameServer server(makeFlatMap(), world, 64);
    for (int t = 0; t < 5; ++t) server.tick();
    std::int64_t const damage_7 = server.stats().at(7).damage_dealt;
    std::int64_t const damage_20 = server.stats().at(20).damage_dealt;
    ASSERT_GT(damage_7, 0);
    ASSERT_GT(damage_20, 0);

    server.setAgentUid(7, 555);
    server.setAgentUid(20, 555);  // both present: nothing moves yet

    server.removeAgent(7);  // folds into the survivor, 20
    ASSERT_EQ(server.stats().count(7), 0u);
    ASSERT_EQ(server.stats().at(20).damage_dealt, damage_7 + damage_20);

    server.removeAgent(20);  // the survivor itself now departs -- 7 must not resurface
    EXPECT_EQ(server.stats().count(7), 0u) << "the already-folded-away twin must never resurface";
    ASSERT_EQ(server.stats().count(20), 1u) << "20's own row stays, departed, holding the sum";
    EXPECT_FALSE(server.isPresent(20));
    EXPECT_EQ(server.stats().at(20).damage_dealt, damage_7 + damage_20);
}

// Several PRESENT agents can share a uid at once; removing one folds it into the PRESENT
// claimant with the LOWEST agent id among those remaining (deterministic survivor pick).
TEST(GameServerTest, RemoveAgentWithMultiplePresentTwinsFoldsIntoTheLowestAgentId) {
    WorldState world;
    addDamagingHit(world, 7, 0.0);
    addDamagingHit(world, 20, 200000.0);
    addDamagingHit(world, 30, 400000.0);
    GameServer server(makeFlatMap(), world, 64);
    for (int t = 0; t < 5; ++t) server.tick();
    std::int64_t const damage_7 = server.stats().at(7).damage_dealt;
    std::int64_t const damage_20 = server.stats().at(20).damage_dealt;
    std::int64_t const damage_30 = server.stats().at(30).damage_dealt;
    ASSERT_GT(damage_7, 0);
    ASSERT_GT(damage_20, 0);
    ASSERT_GT(damage_30, 0);

    server.setAgentUid(7, 555);
    server.setAgentUid(20, 555);
    server.setAgentUid(30, 555);  // three PRESENT claimants of the same uid

    server.removeAgent(30);  // among the two remaining present claimants {7, 20}, 7 is lowest
    EXPECT_EQ(server.stats().count(30), 0u);
    ASSERT_EQ(server.stats().count(7), 1u) << "the LOWEST remaining present claimant survives";
    EXPECT_EQ(server.stats().at(7).damage_dealt, damage_7 + damage_30);
    ASSERT_EQ(server.stats().count(20), 1u) << "20 is untouched -- not the lowest id";
    EXPECT_EQ(server.stats().at(20).damage_dealt, damage_20);
}

// -- The pre-composed-world constructor seeds
// nameOf/isPresent for every initial agent immediately, with no tick() needed. ------------------
TEST(GameServerTest, PreComposedWorldConstructorSeedsNameOfAndIsPresentForEveryInitialAgentAtOnce) {
    WorldState initial;
    initial.agents = {makeAgent(0.0, 0.0, 5, suit::SuitType::k_light),
                      makeAgent(1000.0, 0.0, 6, suit::SuitType::k_medium)};
    GameServer server(makeFlatMap(), initial, 64);  // no tick() at all

    EXPECT_EQ(server.nameOf(5), std::string(botDisplayName(suit::SuitType::k_light)));
    EXPECT_EQ(server.nameOf(6), std::string(botDisplayName(suit::SuitType::k_medium)));
    EXPECT_TRUE(server.isPresent(5));
    EXPECT_TRUE(server.isPresent(6));
}

// -- foldStats -------------------------------

TEST(FoldStatsTest, CountersAddAndTopSpeedTakesTheMax) {
    PlayerStats into;
    into.kills = 3;
    into.deaths = 1;
    into.damage_dealt = 100;
    into.damage_taken = 50;
    into.top_speed_mm_s = 4000;
    into.captures = 1;
    into.returns = 0;
    PlayerStats from;
    from.kills = 2;
    from.deaths = 4;
    from.damage_dealt = 30;
    from.damage_taken = 70;
    from.top_speed_mm_s = 9000;
    from.captures = 0;
    from.returns = 2;

    foldStats(into, from);
    EXPECT_EQ(into.kills, 5);
    EXPECT_EQ(into.deaths, 5);
    EXPECT_EQ(into.damage_dealt, 130);
    EXPECT_EQ(into.damage_taken, 120);
    EXPECT_EQ(into.captures, 1);
    EXPECT_EQ(into.returns, 2);
    EXPECT_EQ(into.top_speed_mm_s, 9000) << "the larger of the two";
}

TEST(FoldStatsTest, FoldingIntoAZeroRowYieldsExactlyFrom) {
    PlayerStats into;
    PlayerStats from;
    from.kills = 7;
    from.damage_dealt = 42;
    from.top_speed_mm_s = 1234;
    foldStats(into, from);
    EXPECT_EQ(into.kills, 7);
    EXPECT_EQ(into.damage_dealt, 42);
    EXPECT_EQ(into.top_speed_mm_s, 1234);
}

TEST(FoldStatsTest, FoldingAZeroRowFromLeavesIntoUnchanged) {
    PlayerStats into;
    into.kills = 3;
    into.top_speed_mm_s = 5000;
    PlayerStats const from;
    foldStats(into, from);
    EXPECT_EQ(into.kills, 3);
    EXPECT_EQ(into.top_speed_mm_s, 5000);
}

TEST(FoldStatsTest, TopSpeedMaxHoldsInBothOrders) {
    PlayerStats a;
    a.top_speed_mm_s = 2000;
    PlayerStats b;
    b.top_speed_mm_s = 8000;

    PlayerStats into_a = a;
    foldStats(into_a, b);
    EXPECT_EQ(into_a.top_speed_mm_s, 8000);

    PlayerStats into_b = b;
    foldStats(into_b, a);
    EXPECT_EQ(into_b.top_speed_mm_s, 8000);
}

// -- server-owned name and presence ---------

TEST(GameServerTest, DefaultAgentNameIsBotDisplayNameOfItsSuit) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const light = server.addAgent(makeAgent(0.0, 0.0, 0, suit::SuitType::k_light));
    std::uint64_t const heavy = server.addAgent(makeAgent(1000.0, 0.0, 0, suit::SuitType::k_heavy));
    EXPECT_EQ(server.nameOf(light), std::string(botDisplayName(suit::SuitType::k_light)));
    EXPECT_EQ(server.nameOf(heavy), std::string(botDisplayName(suit::SuitType::k_heavy)));
}

TEST(GameServerTest, SetAgentNameOverridesTheDefaultAndIgnoresAnEmptyName) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 0.0));
    server.setAgentName(id, "Alice");
    EXPECT_EQ(server.nameOf(id), "Alice");
    server.setAgentName(id, "");
    EXPECT_EQ(server.nameOf(id), "Alice") << "an empty name must be ignored";
}

TEST(GameServerTest, SetAgentNameOnAnUnknownIdIsAcceptedAndNameOfReturnsIt) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    server.setAgentName(999, "Ghost");
    EXPECT_EQ(server.nameOf(999), "Ghost");
    EXPECT_EQ(server.nameOf(1000), "") << "an id nobody named or added returns empty";
}

TEST(GameServerTest, IsPresentTracksAddRemoveDeathAndUnknownIds) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 0.0));
    EXPECT_TRUE(server.isPresent(id));

    // Dead and pruned from the world (killAgent + one tick), but never removeAgent'd: still
    // present.
    ASSERT_TRUE(server.killAgent(id));
    server.tick();
    ASSERT_FALSE(hasAgent(server.state(), id));
    EXPECT_TRUE(server.isPresent(id));

    std::string const name_before_remove = server.nameOf(id);
    server.removeAgent(id);
    EXPECT_FALSE(server.isPresent(id));
    EXPECT_EQ(server.nameOf(id), name_before_remove) << "the name must survive removeAgent";

    EXPECT_TRUE(server.isPresent(424242)) << "an unknown id reads present";
}

TEST(GameServerTest, ResetWorldDropsADepartedIdsNameAndRowButKeepsAPresentIdsName) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const departed_id = server.addAgent(makeAgent(0.0, 0.0));
    std::uint64_t const present_id = server.addAgent(makeAgent(1000.0, 0.0));
    server.setAgentName(present_id, "Bob");
    server.removeAgent(departed_id);
    ASSERT_FALSE(server.isPresent(departed_id));

    WorldState fresh;
    fresh.agents = {makeAgent(0.0, 0.0, present_id)};
    server.resetWorld(makeFlatMap(), fresh);

    EXPECT_EQ(server.nameOf(departed_id), "") << "a departed id's name must not survive resetWorld";
    EXPECT_TRUE(server.isPresent(departed_id))
        << "resetWorld drops the departed mark along with the row";
    EXPECT_EQ(server.nameOf(present_id), "Bob") << "a present id keeps its name across resetWorld";
}

// resetWorld's team bookkeeping. A body in `initial` takes its own team_id;
// an id with no body keeps the team it had; a team-0 body holds no assignment, so assigning it a
// team afterwards is a first assignment and keeps the body.
TEST(GameServerTest, ResetWorldTakesEachBodysTeamAndKeepsABodilessIdsTeam) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    server.setModeRules(rulesFor(ModeKind::k_tdm));
    std::uint64_t const bodied = server.addAgent(makeAgent(0.0, 0.0));
    std::uint64_t const bodiless = server.addAgent(makeAgent(1000.0, 0.0));
    ASSERT_TRUE(server.assignTeam(bodied, 1));
    ASSERT_TRUE(server.assignTeam(bodiless, 1));

    WorldState fresh;
    PlayerState body = makeAgent(0.0, 0.0, bodied);
    body.spawn.team_id = 2;
    fresh.agents = {body};
    server.resetWorld(makeFlatMap(), fresh);

    EXPECT_EQ(server.teamOf(bodied), 2);
    EXPECT_EQ(server.teamOf(bodiless), 1);
}

TEST(GameServerTest, ResetWorldTeamZeroBodyThenAssignTeamIsNotASwitch) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    server.setModeRules(rulesFor(ModeKind::k_tdm));
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 0.0));
    ASSERT_TRUE(server.assignTeam(id, 2));

    WorldState fresh;
    fresh.agents = {makeAgent(0.0, 0.0, id)};  // team_id 0
    server.resetWorld(makeFlatMap(), fresh);
    ASSERT_TRUE(hasAgent(server.state(), id));

    ASSERT_TRUE(server.assignTeam(id, 1));
    EXPECT_TRUE(hasAgent(server.state(), id)) << "a first assignment must not remove the body";
    EXPECT_EQ(server.teamOf(id), 1);
}

// The single most important acceptance property of the match clock: a
// GameServer that never calls setModeRules -- exactly every
// existing call site -- must reproduce today's free play exactly: phase
// pinned live, no scoring, no round, no clock, even though a kill happens.
TEST(GameServerTest, RoamIsUnchangedByTheMatchClock) {
    WorldState initial;
    initial.rules.slice = Slice{};
    PlayerState victim = makeAgent(0.0, 0.0);
    victim.spawn.agent_id = 2;
    victim.live.vitals.armor = 1;
    victim.live.vitals.shield = 0;
    PlayerState attacker = makeAgent(50000.0, 0.0);
    attacker.spawn.agent_id = 7;
    initial.agents = {victim, attacker};
    ProjectileState round;
    round.spawn.owner = 7;
    round.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    round.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 100 * mm};
    round.live.prev_position = round.live.position;
    round.live.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    initial.projectiles = {round};

    GameServer server(makeFlatMap(), initial, 64);
    EXPECT_EQ(server.modeRules().kind, ModeKind::k_roam);
    for (int t = 0; t < 30; ++t) {
        server.tick();
        EXPECT_EQ(server.match().phase, MatchPhase::k_live);
    }
    for (std::int64_t score : server.teamScores()) EXPECT_EQ(score, 0);
    EXPECT_EQ(server.roundIndex(), 0u);
    EXPECT_EQ(server.phaseEndsNs(), 0);
    EXPECT_FALSE(server.state().rules.friendly_fire);
}

// warmup -> live -> intermission, driven by a kill reaching score_limit.
TEST(GameServerTest, PhaseTransitionsOnScoreLimit) {
    WorldState initial;
    initial.rules.slice = Slice{};
    PlayerState victim = makeAgent(0.0, 0.0);
    victim.spawn.agent_id = 2;
    victim.live.vitals.armor = 1;
    victim.live.vitals.shield = 0;
    PlayerState attacker = makeAgent(50000.0, 0.0);
    attacker.spawn.agent_id = 7;
    initial.agents = {attacker};
    ProjectileState round;
    round.spawn.owner = 7;
    round.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    round.live.position = Vec3Point<ExactLength>{-600 * mm, 0 * mm, 100 * mm};
    round.live.prev_position = round.live.position;
    round.live.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    initial.projectiles = {round};

    GameServer server(makeFlatMap(), initial, 64);
    ModeRules rules;
    rules.kind = ModeKind::k_ffa;  // FFA kill scoring, team_count == 0
    rules.scoring = ScoringKind::k_kills;
    rules.life = LifeKind::k_continuous;
    rules.score_limit = 1;
    rules.time_limit_s = 0;
    rules.warmup_s = 0;
    rules.intermission_s = 5;
    server.setModeRules(rules);
    EXPECT_EQ(server.match().phase, MatchPhase::k_warmup);
    server.tick();  // goes live; the victim steps into the round afterwards
    ASSERT_EQ(server.match().phase, MatchPhase::k_live);
    server.resetAgent(2, victim);

    bool reached_intermission = false;
    for (int t = 0; t < 30 && !reached_intermission; ++t) {
        server.tick();
        reached_intermission = server.match().phase == MatchPhase::k_intermission;
    }
    EXPECT_TRUE(reached_intermission);
    EXPECT_GE(server.teamScores()[0], 1);
    EXPECT_EQ(server.roundIndex(), 1u);
}

// The PhaseTransitionsOnScoreLimit world: agent 7's round flies toward the origin; one tick
// later (live once warmup_s is 0) one-armor victim 2 is spawned in its path, so the kill lands on
// the next tick.
GameServer killOnFirstTicks(std::int32_t warmup_s) {
    WorldState initial;
    initial.rules.slice = Slice{};
    PlayerState victim = makeAgent(0.0, 0.0);
    victim.spawn.agent_id = 2;
    victim.live.vitals.armor = 1;
    victim.live.vitals.shield = 0;
    PlayerState attacker = makeAgent(50000.0, 0.0);
    attacker.spawn.agent_id = 7;
    initial.agents = {attacker};
    ProjectileState round;
    round.spawn.owner = 7;
    round.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    round.live.position = Vec3Point<ExactLength>{-600 * mm, 0 * mm, 100 * mm};
    round.live.prev_position = round.live.position;
    round.live.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    initial.projectiles = {round};
    GameServer server(makeFlatMap(), initial, 64);
    ModeRules rules;
    rules.kind = ModeKind::k_ffa;
    rules.scoring = ScoringKind::k_kills;
    rules.life = LifeKind::k_continuous;
    rules.score_limit = 1;
    rules.time_limit_s = 0;
    rules.warmup_s = warmup_s;
    rules.intermission_s = 5;
    server.setModeRules(rules);
    server.tick();
    server.resetAgent(2, victim);
    return server;
}

TEST(GameServerMatchStatsTest, AWarmupKillIsInNeitherTable) {
    GameServer server = killOnFirstTicks(1000);
    for (int t = 0; t < 30; ++t) server.tick();
    ASSERT_EQ(server.match().phase, MatchPhase::k_warmup);
    for (MatchStatsTable const* table : {&server.matchStats().match, &server.matchStats().map}) {
        for (auto const& [id, row] : table->base) EXPECT_EQ(row.kills, 0) << id;
    }
}

TEST(GameServerMatchStatsTest, AContinuousMatchEndBuildsOneMapSummaryAndEmptiesTheMapTable) {
    GameServer server = killOnFirstTicks(0);
    std::vector<MatchSummary> summaries;
    for (int t = 0; t < 30 && summaries.empty(); ++t) {
        server.tick();
        summaries = server.matchSummaries();
    }
    ASSERT_EQ(summaries.size(), 1u);
    MatchSummary const& s = summaries[0];
    EXPECT_EQ(s.kind, MatchSummaryKind::k_map);
    EXPECT_EQ(s.mode, ModeKind::k_ffa);
    EXPECT_EQ(s.round_index, server.roundIndex());
    EXPECT_EQ(s.tick, server.state().tick);
    EXPECT_LE(s.rows.size(), k_max_summary_rows);
    auto const killer = std::find_if(s.rows.begin(), s.rows.end(),
                                     [](SummaryRow const& r) { return r.agent_id == 7; });
    ASSERT_NE(killer, s.rows.end());
    EXPECT_EQ(killer->name, server.nameOf(7));
    EXPECT_TRUE(server.matchStats().map.base.empty());
    EXPECT_TRUE(server.matchStats().map.rows.empty());
    server.tick();
    EXPECT_TRUE(server.matchSummaries().empty()) << "only the tick of the match end has one";
}

TEST(GameServerMatchStatsTest, SetModeRulesEmptiesTheMapTable) {
    GameServer server = killOnFirstTicks(0);
    server.tick();
    ModeRules rules = server.modeRules();
    rules.score_limit = 0;
    server.setModeRules(rules);
    EXPECT_TRUE(server.matchStats().map.base.empty());
    EXPECT_TRUE(server.matchStats().map.rows.empty());
}

// live -> intermission driven purely by time_limit_s elapsing, in ticks (no
// wall-clock).
TEST(GameServerTest, PhaseTransitionsOnTimeLimit) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    server.addAgent(makeAgent(0.0, 5000.0));
    ModeRules rules;
    rules.kind = ModeKind::k_ffa;
    rules.scoring = ScoringKind::k_none;
    rules.score_limit = 0;
    rules.time_limit_s = 1;  // 100 ticks at 100 Hz
    rules.warmup_s = 0;
    rules.intermission_s = 1;
    server.setModeRules(rules);

    bool reached_intermission = false;
    for (int t = 0; t < 200 && !reached_intermission; ++t) {
        server.tick();
        reached_intermission = server.match().phase == MatchPhase::k_intermission;
    }
    EXPECT_TRUE(reached_intermission);
    EXPECT_EQ(server.roundIndex(), 1u);
}

// warmup -> live requires BOTH warmup_s elapsed AND at least one player
// present -- a match must never go live against an empty server.
TEST(GameServerTest, PhaseTransitionsOnPlayerCount) {
    GameServer server(makeFlatMap(), Slice{}, 64);  // no agents yet
    ModeRules rules;
    rules.kind = ModeKind::k_ffa;
    rules.scoring = ScoringKind::k_none;
    rules.warmup_s = 0;
    rules.time_limit_s = 0;
    rules.intermission_s = 1;
    server.setModeRules(rules);

    for (int t = 0; t < 10; ++t) server.tick();
    EXPECT_EQ(server.match().phase, MatchPhase::k_warmup)
        << "must not go live with no players present";

    server.addAgent(makeAgent(0.0, 5000.0));
    server.tick();
    EXPECT_EQ(server.match().phase, MatchPhase::k_live);
}

// --- Team assignment ----------------------------------------------------
// The server owns team ids: it validates every request against the mode's own
// team_count, keeps the assignment per stable id (so it survives death), and
// only ever reaches k_spectator_team through the separate spectate entry point.
TEST(GameServerTest, TeamAssignmentIsValidatedAgainstTheModesTeamCount) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));
    server.setModeRules(rulesFor(ModeKind::k_duel));  // team_count == 2

    EXPECT_TRUE(server.assignTeam(id, 1));
    EXPECT_EQ(server.teamOf(id), 1);

    // Out of range for this mode -- rejected, and nothing moves.
    EXPECT_TRUE(server.assignTeam(id, 2));
    EXPECT_FALSE(server.assignTeam(id, 3));
    EXPECT_FALSE(server.assignTeam(id, k_max_teams));
    EXPECT_FALSE(server.assignTeam(id, k_spectator_team));
    EXPECT_EQ(server.teamOf(id), 2);
}

// Only removeAgent departs. A team switch and spectating take
// the body alone; presence, the stats row, the name and the uid association stay.
TEST(GameServerTest, TeamSwitchTakesTheBodyButKeepsPresenceRowNameAndUid) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    server.setModeRules(rulesFor(ModeKind::k_tdm));
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));
    server.setAgentName(id, "Alice");
    server.setAgentUid(id, 77);
    std::uint8_t const last_team = rulesFor(ModeKind::k_tdm).team_count;
    ASSERT_GE(last_team, 2) << "test setup: tdm must have a second team to switch to";
    ASSERT_TRUE(server.assignTeam(id, 1));
    server.tick();  // stats rows are filled by tick()
    std::size_t const rows_before = server.stats().size();
    ASSERT_TRUE(server.stats().contains(id)) << "test setup: one tick must give the agent a row";

    ASSERT_TRUE(server.assignTeam(id, last_team));  // a CHANGE: the body goes

    EXPECT_FALSE(hasAgent(server.state(), id)) << "no body survives a team switch";
    EXPECT_TRUE(server.isPresent(id));
    EXPECT_EQ(server.nameOf(id), "Alice");
    EXPECT_EQ(server.teamOf(id), last_team);
    EXPECT_EQ(server.stats().size(), rows_before);
    EXPECT_TRUE(server.stats().contains(id));

    // The uid association survived: once the agent really leaves, a rejoin with the same uid
    // folds the departed row away into the new id.
    server.removeAgent(id);
    ASSERT_FALSE(server.isPresent(id));
    std::uint64_t const rejoin = server.addAgent(makeAgent(0.0, 1000.0));
    server.setAgentUid(rejoin, 77);
    EXPECT_FALSE(server.stats().contains(id)) << "the uid association was lost by the team switch";
    EXPECT_EQ(server.nameOf(id), "");
}

TEST(GameServerTest, SpectatingTakesTheBodyButKeepsPresenceRowNameAndUid) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    server.setModeRules(rulesFor(ModeKind::k_tdm));
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));
    server.setAgentName(id, "Bob");
    server.setAgentUid(id, 88);
    server.tick();  // stats rows are filled by tick()
    std::size_t const rows_before = server.stats().size();
    ASSERT_TRUE(server.stats().contains(id)) << "test setup: one tick must give the agent a row";

    server.assignSpectator(id);

    EXPECT_FALSE(hasAgent(server.state(), id)) << "a spectator has no body";
    EXPECT_TRUE(server.isPresent(id));
    EXPECT_EQ(server.nameOf(id), "Bob");
    EXPECT_EQ(server.stats().size(), rows_before);
    EXPECT_TRUE(server.stats().contains(id));

    // Back on a real team: still present, still named.
    ASSERT_TRUE(server.assignTeam(id, 1));
    EXPECT_TRUE(server.isPresent(id));
    EXPECT_EQ(server.nameOf(id), "Bob");

    server.removeAgent(id);
    ASSERT_FALSE(server.isPresent(id));
    std::uint64_t const rejoin = server.addAgent(makeAgent(0.0, 1000.0));
    server.setAgentUid(rejoin, 88);
    EXPECT_FALSE(server.stats().contains(id)) << "the uid association was lost by spectating";
    EXPECT_EQ(server.nameOf(id), "");
}

TEST(GameServerTest, RemoveAgentAfterATeamSwitchStillDeparts) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    server.setModeRules(rulesFor(ModeKind::k_tdm));
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));
    ASSERT_TRUE(server.assignTeam(id, 1));
    ASSERT_TRUE(server.assignTeam(id, rulesFor(ModeKind::k_tdm).team_count));
    server.assignSpectator(id);
    ASSERT_TRUE(server.isPresent(id));

    server.removeAgent(id);
    EXPECT_FALSE(server.isPresent(id)) << "removeAgent is the one path that departs";
}

// A successful assignTeam is drained into a k_team_joined match event
// on the very next tick() (assignTeam itself runs between ticks and cannot announce anything on
// its own) -- exactly one, naming the agent and the team it landed on.
TEST(GameServerTest, AssignTeamSuccessEmitsOneTeamJoinedEventOnTheNextTick) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    server.setModeRules(rulesFor(ModeKind::k_tdm));  // team_count == 2
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));
    ASSERT_TRUE(server.assignTeam(id, 2));

    server.tick();
    std::vector<MatchEventData> team_joins;
    for (MatchEventData const& e : server.matchEvents()) {
        if (e.kind == MatchEventKind::k_team_joined) team_joins.push_back(e);
    }
    ASSERT_EQ(team_joins.size(), 1u);
    EXPECT_EQ(team_joins[0].subject_agent, id);
    EXPECT_EQ(team_joins[0].winner_team, 2u);

    // Not announced again on a later tick with no further team change.
    server.tick();
    for (MatchEventData const& e : server.matchEvents()) {
        EXPECT_NE(e.kind, MatchEventKind::k_team_joined);
    }
}

// A mode WITH teams has no "no team" slot to sit in; a mode WITHOUT them has
// team 0 as its only legal value. Both directions are the server's call.
TEST(GameServerTest, TeamZeroIsLegalExactlyWhenTheModeHasNoTeams) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));

    server.setModeRules(rulesFor(ModeKind::k_duel));  // team_count == 2
    ASSERT_TRUE(server.assignTeam(id, 1));
    EXPECT_FALSE(server.assignTeam(id, 0)) << "a mode with teams has no 'no team' option";
    EXPECT_EQ(server.teamOf(id), 1);

    server.setModeRules(rulesFor(ModeKind::k_roam));  // team_count == 0
    EXPECT_TRUE(server.assignTeam(id, 0));
    EXPECT_EQ(server.teamOf(id), 0);
    EXPECT_FALSE(server.assignTeam(id, 1)) << "a teamless mode has no numbered team either";
}

TEST(GameServerTest, AssignedTeamReachesTheAgentAndSurvivesRespawn) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));
    server.setModeRules(rulesFor(ModeKind::k_tdm));
    ASSERT_TRUE(server.assignTeam(id, 2));

    ASSERT_EQ(server.state().agents.size(), 1u);
    EXPECT_EQ(server.state().agents[0].spawn.team_id, 2);

    // A fresh body for the same id (respawn) keeps the team, like the id.
    server.resetAgent(id, makeAgent(500.0, 1000.0));
    ASSERT_EQ(server.state().agents.size(), 1u);
    EXPECT_EQ(server.state().agents[0].spawn.team_id, 2);
}

// A team SWITCH destroys the body, server-side: the client is never asked, so
// one that keeps predicting its old body simply gets corrected away. A first
// assignment (no previous team on record) destroys nothing.
TEST(GameServerTest, SwitchingTeamDestroysTheBody) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));
    server.setModeRules(rulesFor(ModeKind::k_tdm));

    ASSERT_TRUE(server.assignTeam(id, 1));
    ASSERT_EQ(server.state().agents.size(), 1u) << "the first assignment keeps the body";

    ASSERT_TRUE(server.assignTeam(id, 2));
    EXPECT_TRUE(server.state().agents.empty()) << "no body survives a team change";
    EXPECT_EQ(server.teamOf(id), 2) << "the assignment itself stands";
    server.tick();
    EXPECT_TRUE(server.state().agents.empty()) << "and no tick conjures one back";

    // The funnel's spawn step is what builds a new one, on the new team.
    server.resetAgent(id, makeAgent(500.0, 1000.0));
    ASSERT_EQ(server.state().agents.size(), 1u);
    EXPECT_EQ(server.state().agents[0].spawn.team_id, 2);

    // Re-picking the SAME team is not a switch: the body stays put.
    ASSERT_TRUE(server.assignTeam(id, 2));
    EXPECT_EQ(server.state().agents.size(), 1u);
}

// Spectating is its own request: it must never be reachable by asking for a
// numbered team, and it never yields one.
TEST(GameServerTest, SpectateNeverYieldsANumberedTeam) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));
    server.setModeRules(rulesFor(ModeKind::k_duel));

    server.assignSpectator(id);
    EXPECT_EQ(server.teamOf(id), k_spectator_team);
    EXPECT_GT(server.teamOf(id), k_max_teams);
}

// A spectator has NO body in the world at all: assignSpectator removes it, no
// respawn can build one back, and picking a real team makes it spawnable again.
TEST(GameServerTest, SpectatingRemovesTheBodyAndLeavingItRestoresOne) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));
    server.setModeRules(rulesFor(ModeKind::k_duel));
    ASSERT_EQ(server.state().agents.size(), 1u);

    server.assignSpectator(id);
    EXPECT_TRUE(server.state().agents.empty());

    server.resetAgent(id, makeAgent(500.0, 1000.0));
    EXPECT_TRUE(server.state().agents.empty()) << "a spectator is never spawned";
    server.tick();
    EXPECT_TRUE(server.state().agents.empty()) << "and no tick conjures one";

    ASSERT_TRUE(server.assignTeam(id, 1));
    server.resetAgent(id, makeAgent(500.0, 1000.0, 0, suit::SuitType::k_medium));
    ASSERT_EQ(server.state().agents.size(), 1u);
    EXPECT_EQ(server.state().agents[0].spawn.agent_id, id);
    EXPECT_EQ(server.state().agents[0].spawn.team_id, 1);
}

// --- Auto-join ------------------------------------------------------

// teamPopulation is the raw ingredient chooseAutoTeam ranks teams by: bodies
// present, a dead-but-queued human still counted, a disconnected id (whose
// stale team record never gets erased) not counted, and a spectator on
// neither team.
TEST(GameServerTest, TeamPopulationCountsPresentBodiesAndQueuedHumansOnly) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    server.setModeRules(rulesFor(ModeKind::k_tdm));  // team_count == 2
    EXPECT_EQ(server.teamPopulation(1), 0u);
    EXPECT_EQ(server.teamPopulation(2), 0u);

    std::uint64_t const a = server.addAgent(makeAgent(0.0, 1000.0));
    std::uint64_t const b = server.addAgent(makeAgent(2000.0, 1000.0));
    std::uint64_t const bot = server.addAgent(makeAgent(4000.0, 1000.0));  // a bot: just a body
    ASSERT_TRUE(server.assignTeam(a, 1));
    ASSERT_TRUE(server.assignTeam(b, 1));
    ASSERT_TRUE(server.assignTeam(bot, 2));
    EXPECT_EQ(server.teamPopulation(1), 2u);
    EXPECT_EQ(server.teamPopulation(2), 1u);

    // A human on the ladder (round-based bookkeeping, but tdm treats it as a
    // pure no-op record) whose body is killed and pruned still counts -- the
    // ladder id substitutes for the missing body.
    server.joinQueue(a);
    ASSERT_TRUE(server.killAgent(a));
    server.tick();
    EXPECT_FALSE(hasAgent(server.state(), a));
    EXPECT_EQ(server.teamPopulation(1), 2u) << "dead but still on the ladder";

    // Disconnected (dropped from the ladder AND removed): absent, even though
    // the match still remembers its team.
    server.leaveQueue(a);
    server.removeAgent(a);
    EXPECT_EQ(server.teamPopulation(1), 1u);

    // A spectator sits on no numbered team at all.
    server.assignSpectator(b);
    EXPECT_EQ(server.teamPopulation(1), 0u);
    EXPECT_EQ(server.teamPopulation(2), 1u);
}

TEST(GameServerTest, ChooseAutoTeamReturnsZeroInATeamlessMode) {
    GameServer server(makeFlatMap(), Slice{}, 16);  // default rules: roam, team_count == 0
    EXPECT_EQ(server.modeRules().team_count, 0);
    EXPECT_EQ(server.chooseAutoTeam({}), 0);
}

// The first-order rule: fewer present players wins, regardless of score.
TEST(GameServerTest, ChooseAutoTeamPrefersTheTeamWithFewerPresentPlayers) {
    {
        GameServer server(makeFlatMap(), Slice{}, 16);
        server.setModeRules(rulesFor(ModeKind::k_tdm));
        std::uint64_t const a = server.addAgent(makeAgent(0.0, 1000.0));
        std::uint64_t const b = server.addAgent(makeAgent(2000.0, 1000.0));
        std::uint64_t const c = server.addAgent(makeAgent(4000.0, 1000.0));
        EXPECT_TRUE(server.assignTeam(a, 1));
        ASSERT_TRUE(server.assignTeam(b, 1));
        EXPECT_TRUE(server.assignTeam(c, 2));
        EXPECT_EQ(server.chooseAutoTeam({}), 2) << "team 1 has two, team 2 has one";
    }
    {
        GameServer server(makeFlatMap(), Slice{}, 16);
        server.setModeRules(rulesFor(ModeKind::k_tdm));
        std::uint64_t const a = server.addAgent(makeAgent(0.0, 1000.0));
        std::uint64_t const b = server.addAgent(makeAgent(2000.0, 1000.0));
        std::uint64_t const c = server.addAgent(makeAgent(4000.0, 1000.0));
        EXPECT_TRUE(server.assignTeam(a, 1));
        EXPECT_TRUE(server.assignTeam(b, 2));
        EXPECT_TRUE(server.assignTeam(c, 2));
        EXPECT_EQ(server.chooseAutoTeam({}), 1) << "team 1 has one, team 2 has two";
    }
}

// A pending reservation counts as if the reserved team already had that extra
// player present -- the mechanism that keeps two id-less joiners' back-to-back
// auto-requests off the same team (see GameHostTest's version of this).
TEST(GameServerTest, ChooseAutoTeamCountsReservedTeamsAsPresent) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    server.setModeRules(rulesFor(ModeKind::k_tdm));
    EXPECT_EQ(server.chooseAutoTeam({1}), 2) << "team 1 is promised to another pending joiner";

    // Reserving both equally is back to an ordinary tie: the parity counter
    // (untouched by the non-tied call above) starts at 0 and alternates.
    EXPECT_EQ(server.chooseAutoTeam({1, 2}), 1);
    EXPECT_EQ(server.chooseAutoTeam({1, 2}), 2);
}

// Deterministic, no RNG: a full tie (population AND score) alternates in
// ascending team-id order, starting from the lowest tied id.
TEST(GameServerTest, ChooseAutoTeamAlternatesOnAFullTie) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    server.setModeRules(rulesFor(ModeKind::k_tdm));  // both teams start at 0 population, 0 score
    EXPECT_EQ(server.chooseAutoTeam({}), 1);
    EXPECT_EQ(server.chooseAutoTeam({}), 2);
    EXPECT_EQ(server.chooseAutoTeam({}), 1);
}

// Builds a tdm server whose sole team-1 body has scored `team1_kills` real
// kills and whose sole team-2 body has scored `team2_kills`, leaving both
// teams' PRESENT population at exactly one body each once every kill has
// resolved -- isolating the score tie-break from the population rule. A kill
// must be genuine (owner != victim): a suicide is never credited towards a
// kill count (see SuicideDiesThroughTheOrdinaryDeathPath below).
std::unique_ptr<GameServer> serverWithTeamKillCounts(int team1_kills, int team2_kills) {
    static constexpr double k_victim_x_mm[] = {40000.0, 60000.0, 80000.0, 100000.0};
    WorldState initial;
    initial.rules.slice = Slice{};
    PlayerState k1 = makeAgent(0.0, 0.0, 1);
    k1.spawn.team_id = 1;
    PlayerState k2 = makeAgent(20000.0, 0.0, 2);
    k2.spawn.team_id = 2;
    initial.agents = {k1, k2};

    std::uint64_t next_id = 3;
    int slot = 0;
    auto add_victim = [&](std::uint64_t killer_id) {
        double const x_mm = k_victim_x_mm[slot++];
        PlayerState victim = makeAgent(x_mm, 0.0, next_id++);
        victim.live.vitals.armor = 1;
        victim.live.vitals.shield = 0;
        initial.agents.push_back(victim);
        ProjectileState round;
        round.spawn.owner = killer_id;
        round.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
        round.live.position =
            Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)), 0 * mm, 100 * mm};
        round.live.prev_position = round.live.position;
        round.live.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
        initial.projectiles.push_back(round);
    };
    for (int i = 0; i < team1_kills; ++i) add_victim(1);
    for (int i = 0; i < team2_kills; ++i) add_victim(2);

    auto server = std::make_unique<GameServer>(makeFlatMap(), initial, 128);
    server->setModeRules(rulesFor(ModeKind::k_control));
    for (int t = 0; t < 10; ++t) server->tick();
    return server;
}

// The second-order rule, reached only on a population tie: the LOWER-scoring
// team wins the auto-join, in both directions.
TEST(GameServerTest, ChooseAutoTeamPicksTheLowerScoringTeamOnAPopulationTie) {
    {
        std::unique_ptr<GameServer> const server = serverWithTeamKillCounts(2, 1);
        ASSERT_EQ(server->teamPopulation(1), 1u);
        ASSERT_EQ(server->teamPopulation(2), 1u);
        ASSERT_EQ(server->teamScores()[1], 2);
        ASSERT_EQ(server->teamScores()[2], 1);
        EXPECT_EQ(server->chooseAutoTeam({}), 2) << "equal population, team 2 has fewer kills";
    }
    {
        std::unique_ptr<GameServer> const server = serverWithTeamKillCounts(1, 2);
        ASSERT_EQ(server->teamPopulation(1), 1u);
        ASSERT_EQ(server->teamPopulation(2), 1u);
        ASSERT_EQ(server->teamScores()[1], 1);
        ASSERT_EQ(server->teamScores()[2], 2);
        EXPECT_EQ(server->chooseAutoTeam({}), 1) << "equal population, team 1 has fewer kills";
    }
}

// assignAutoTeam = assignTeam(id, chooseAutoTeam({})): a switch away from the
// current team destroys the body exactly like a manual assignTeam switch, and
// landing on the team already held keeps it.
TEST(GameServerTest, AssignAutoTeamSwitchesAndDestroysTheBodyLikeAssignTeam) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    server.setModeRules(rulesFor(ModeKind::k_tdm));
    std::uint64_t const a = server.addAgent(makeAgent(0.0, 1000.0));
    std::uint64_t const b = server.addAgent(makeAgent(2000.0, 1000.0));
    std::uint64_t const c = server.addAgent(makeAgent(4000.0, 1000.0));
    ASSERT_TRUE(server.assignTeam(a, 1));
    ASSERT_TRUE(server.assignTeam(b, 1));
    ASSERT_TRUE(server.assignTeam(c, 1));  // c starts on team 1, the fuller team

    EXPECT_EQ(server.assignAutoTeam(c), 2) << "team 1 has three, team 2 has none";
    EXPECT_EQ(server.teamOf(c), 2);
    EXPECT_FALSE(hasAgent(server.state(), c)) << "a team switch destroys the body";

    server.resetAgent(c, makeAgent(4000.0, 1000.0));
    ASSERT_TRUE(hasAgent(server.state(), c));
    EXPECT_EQ(server.assignAutoTeam(c), 2) << "team 2 (c alone) is still the fewer-populated team";
    EXPECT_TRUE(hasAgent(server.state(), c)) << "re-picking the same team keeps the body";
}

// Chat scope routing is the server's call: an all-line reaches everyone; a
// player's team line reaches only that team. A SPECTATOR is a deliberate
// exception (reversing the routing chat originally landed with) -- it is a
// permitted recipient of EVERY team's chat, while a player still only ever
// reads its own.
TEST(GameServerTest, ChatScopeRoutesTeamLinesToThatTeamOnlyExceptForSpectators) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const red = server.addAgent(makeAgent(0.0, 1000.0));
    std::uint64_t const red_mate = server.addAgent(makeAgent(0.0, 2000.0));
    std::uint64_t const blue = server.addAgent(makeAgent(0.0, 3000.0));
    std::uint64_t const watcher = server.addAgent(makeAgent(0.0, 4000.0));
    server.setModeRules(rulesFor(ModeKind::k_duel));  // team_count == 2
    ASSERT_TRUE(server.assignTeam(red, 1));
    ASSERT_TRUE(server.assignTeam(red_mate, 1));
    ASSERT_TRUE(server.assignTeam(blue, 2));
    server.assignSpectator(watcher);

    ChatLine const all_line = server.postChat(red, ChatScope::k_all, "hello everyone").value();
    EXPECT_TRUE(server.chatVisibleTo(all_line, red));
    EXPECT_TRUE(server.chatVisibleTo(all_line, red_mate));
    EXPECT_TRUE(server.chatVisibleTo(all_line, blue));
    EXPECT_TRUE(server.chatVisibleTo(all_line, watcher)) << "a spectator must see all-chat";

    ChatLine const red_line = server.postChat(red, ChatScope::k_team, "push left").value();
    EXPECT_TRUE(server.chatVisibleTo(red_line, red));
    EXPECT_TRUE(server.chatVisibleTo(red_line, red_mate));
    EXPECT_FALSE(server.chatVisibleTo(red_line, blue)) << "team chat must never cross teams";
    EXPECT_TRUE(server.chatVisibleTo(red_line, watcher))
        << "a spectator reads every team's chat, unlike a player";

    ChatLine const blue_line = server.postChat(blue, ChatScope::k_team, "rotate right").value();
    EXPECT_FALSE(server.chatVisibleTo(blue_line, red)) << "red reads only its own team's chat";
    EXPECT_TRUE(server.chatVisibleTo(blue_line, blue));
    EXPECT_TRUE(server.chatVisibleTo(blue_line, watcher)) << "the spectator reads blue's chat too";

    // A spectator's own team chat (its "team" is k_spectator_team) still
    // reaches only other spectators -- the asymmetric rule only widens what a
    // SPECTATOR reads, it never widens who reads a spectator.
    ChatLine const watcher_line = server.postChat(watcher, ChatScope::k_team, "nice shot").value();
    EXPECT_TRUE(server.chatVisibleTo(watcher_line, watcher));
    EXPECT_FALSE(server.chatVisibleTo(watcher_line, red));
    EXPECT_FALSE(server.chatVisibleTo(watcher_line, blue));
}

// The recent-line ring: sanitized text, bounded length, oldest lines dropped.
TEST(GameServerTest, ChatRingSanitizesAndKeepsOnlyTheRecentLines) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));

    EXPECT_EQ(server.postChat(id, ChatScope::k_all, "hi\nthere").value().text, "hithere");
    EXPECT_EQ(server.postChat(id, ChatScope::k_all, std::string(k_max_chat_text_bytes + 10, 'x'))
                  .value()
                  .text.size(),
              k_max_chat_text_bytes);

    for (std::size_t i = 0; i < k_max_chat_backlog + 5; ++i) {
        (void)server.postChat(id, ChatScope::k_all, "line " + std::to_string(i));
    }
    ASSERT_EQ(server.recentChat().size(), k_max_chat_backlog);
    EXPECT_EQ(server.recentChat().back().text, "line " + std::to_string(k_max_chat_backlog + 4))
        << "newest line kept";
    EXPECT_EQ(server.recentChat().front().text, "line 5") << "oldest lines fall off";
}

// A line with nothing to say -- empty, or sanitized down to only spaces --
// is refused outright: nullopt, and the backlog never sees it. An ordinary
// line alongside it is still accepted and still sanitized/truncated as
// above.
TEST(GameServerTest, ChatRefusesEmptyAndWhitespaceOnlyLines) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));

    EXPECT_EQ(server.postChat(id, ChatScope::k_all, ""), std::nullopt);
    EXPECT_EQ(server.postChat(id, ChatScope::k_all, "   "), std::nullopt);
    EXPECT_TRUE(server.recentChat().empty()) << "a refused line must never enter the backlog";

    EXPECT_EQ(server.postChat(id, ChatScope::k_all, "hi").value().text, "hi");
    ASSERT_EQ(server.recentChat().size(), 1U);
    EXPECT_EQ(server.recentChat().front().text, "hi");
}

// --- The match queue and round-based life -------------------------------
// A round-based mode runs a ladder: joiners land in spectators, warmup
// promotes the front of the queue into the duelist slots, a round ends on the
// first kill, and the beaten duelist rotates to the back when the match ends.
// None of it may engage for a mode that is not round-based.

// A spawnable duelist body: one point of armor, so a single burst decides it.
PlayerState makeDuelist(double x_mm) {
    PlayerState p = makeAgent(x_mm, 0.0, 0, suit::SuitType::k_medium);
    p.live.vitals.armor = 1;
    p.live.vitals.shield = 0;
    return p;
}

// Duel rules with the clocks wound to zero, so the phase machine advances on
// events rather than on hundreds of filler ticks.
ModeRules instantDuelRules(std::uint32_t score_limit) {
    ModeRules rules = rulesFor(ModeKind::k_duel);
    rules.warmup_s = 0;
    rules.intermission_s = 0;
    rules.score_limit = score_limit;
    return rules;
}

// Fires `shooter`'s chaingun at `victim` until the victim's body is gone, then
// stops firing -- buffered input coasts, and a burst left running would carry
// on down the line into whoever stands behind the victim. Deterministic (fixed
// positions, fixed input); returns false if the budget runs out.
bool tickUntilKilled(GameServer& server, std::uint64_t shooter, std::uint64_t victim,
                     int max_ticks) {
    PlayerInputState in;
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    in.controls.fire_held = true;
    // z=1500, not the victim's mid-torso -- level with the shooter's own hand muzzle height
    // rather than steeply below it, so the muzzle-relative launch direction (see
    // spawnFiredProjectile's own doc comment) stays a shallow, near-level shot instead of
    // pitching down through the ground within the chaingun's single (~8m) physics-tick step.
    in.controls.aim_target = Vec3Point<ExactLength>{3000 * mm, 0 * mm, 1500 * mm};
    for (int t = 0; t < max_ticks; ++t) {
        in.controls.tick = server.state().tick;
        server.setInput(shooter, in);
        server.tick();
        if (!hasAgent(server.state(), victim)) {
            server.setInput(shooter, PlayerInputState{});
            return true;
        }
    }
    server.setInput(shooter, PlayerInputState{});
    return false;
}

// Ticks until the phase is `want`, so a test never pins an exact tick count. Waiting for live
// forces the warmup ready before every warmup tick and adds the ready countdown to the budget.
bool tickUntilPhase(GameServer& server, MatchPhase want, int max_ticks) {
    if (want == MatchPhase::k_live) {
        max_ticks += static_cast<int>(std::int64_t{k_ready_countdown_s} * k_second_ns / k_tick_ns);
    }
    for (int t = 0; t < max_ticks; ++t) {
        if (want == MatchPhase::k_live && server.match().phase == MatchPhase::k_warmup) {
            (void)server.forceReady();
        }
        server.tick();
        if (server.match().phase == want) return true;
    }
    return false;
}

// Three entrants, one ladder: two duel, one waits; the loser rotates out at
// the end of the match and the waiting challenger takes its slot.
TEST(GameServerTest, DuelQueuePromotesTwoAndRotatesTheLoserOut) {
    GameServer server(makeFlatMap(), Slice{}, 512);
    server.setModeRules(instantDuelRules(1));  // one round decides this match
    std::uint64_t const a = server.addAgent(makeDuelist(0.0));
    std::uint64_t const b = server.addAgent(makeDuelist(3000.0));
    std::uint64_t const c = server.addAgent(makeDuelist(6000.0));
    server.joinQueue(a);
    server.joinQueue(b);
    server.joinQueue(c);

    // Entering the ladder is entering the spectators: no bodies, no teams.
    EXPECT_TRUE(server.state().agents.empty());
    EXPECT_EQ(server.queue().size(), 3u);
    EXPECT_EQ(server.teamOf(c), k_spectator_team);

    // Warmup promotes the front two and leaves the third watching.
    server.tick();
    EXPECT_EQ(server.teamOf(a), 1);
    EXPECT_EQ(server.teamOf(b), 2);
    EXPECT_EQ(server.teamOf(c), k_spectator_team);
    EXPECT_EQ(server.match().phase, MatchPhase::k_warmup) << "no duelist has spawned yet";

    // Both duelists spawn -> the round goes live.
    server.resetAgent(a, makeDuelist(0.0));
    server.resetAgent(b, makeDuelist(3000.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 4));
    EXPECT_EQ(server.roundIndex(), 0u);

    // The first kill decides the round -- and, at score_limit 1, the match.
    ASSERT_TRUE(tickUntilKilled(server, a, b, 400));
    EXPECT_EQ(server.match().phase, MatchPhase::k_intermission);
    EXPECT_EQ(server.teamScores()[1], 1) << "rounds won, not kills";
    EXPECT_EQ(server.roundIndex(), 1u);

    // The match-end intermission rotates: the winner stays on, the loser goes
    // to the back, and the waiting challenger is promoted at the next warmup.
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_warmup, 8));
    EXPECT_EQ(server.queue().front(), a);
    EXPECT_EQ(server.queue().back(), b);
    server.tick();
    EXPECT_EQ(server.teamOf(a), 1);
    EXPECT_EQ(server.teamOf(c), 2) << "the next challenger is up";
    EXPECT_EQ(server.teamOf(b), k_spectator_team) << "the loser watches";
    for (std::int64_t score : server.teamScores()) EXPECT_EQ(score, 0) << "fresh match";
}

// A duelist released between rounds shifts the ladder: the entrant behind it takes the vacated
// slot during the intermission, can spawn, and the next round goes live.
TEST(GameServerTest, AnIntermissionPromotesTheQueueHeadWhenADuelistLeaves) {
    GameServer server(makeFlatMap(), Slice{}, 1024);
    server.setModeRules(instantDuelRules(2));
    std::uint64_t const a = server.addAgent(makeDuelist(0.0));
    std::uint64_t const b = server.addAgent(makeDuelist(3000.0));
    std::uint64_t const c = server.addAgent(makeDuelist(6000.0));
    server.joinQueue(a);
    server.joinQueue(b);
    server.joinQueue(c);
    server.tick();
    server.resetAgent(a, makeDuelist(0.0));
    server.resetAgent(b, makeDuelist(3000.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 8));
    ASSERT_TRUE(tickUntilKilled(server, a, b, 400));
    ASSERT_EQ(server.match().phase, MatchPhase::k_intermission);
    ASSERT_EQ(server.teamOf(c), k_spectator_team);

    server.leaveQueue(b);
    server.removeAgent(b);
    for (int t = 0; t < 4; ++t) server.tick();
    EXPECT_EQ(server.teamOf(c), 2) << "the head of the queue takes the vacated slot";
    server.resetAgent(c, makeDuelist(6000.0));
    EXPECT_TRUE(hasAgent(server.state(), c));
    EXPECT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 8));
}

// With fewer entrants than duelist slots left after the intermission, the match does not wait
// for a body that can never come: it returns to warmup.
TEST(GameServerTest, AnIntermissionWithTooFewEntrantsReturnsToWarmup) {
    GameServer server(makeFlatMap(), Slice{}, 1024);
    server.setModeRules(instantDuelRules(2));
    std::uint64_t const a = server.addAgent(makeDuelist(0.0));
    std::uint64_t const b = server.addAgent(makeDuelist(3000.0));
    server.joinQueue(a);
    server.joinQueue(b);
    server.tick();
    server.resetAgent(a, makeDuelist(0.0));
    server.resetAgent(b, makeDuelist(3000.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 8));
    ASSERT_TRUE(tickUntilKilled(server, a, b, 400));
    ASSERT_EQ(server.match().phase, MatchPhase::k_intermission);

    server.leaveQueue(b);
    server.removeAgent(b);
    EXPECT_TRUE(tickUntilPhase(server, MatchPhase::k_warmup, 8));
    for (std::int64_t score : server.teamScores()) EXPECT_EQ(score, 0);
}

// score_limit counts ROUNDS won, so the match runs until one duelist has that
// many -- an intermission between rounds, not a new match.
TEST(GameServerTest, MatchEndsWhenADuelistReachesTheRoundScoreLimit) {
    GameServer server(makeFlatMap(), Slice{}, 1024);
    server.setModeRules(instantDuelRules(2));
    std::uint64_t const a = server.addAgent(makeDuelist(0.0));
    std::uint64_t const b = server.addAgent(makeDuelist(3000.0));
    server.joinQueue(a);
    server.joinQueue(b);
    server.tick();  // warmup promotes both into the duelist slots
    ASSERT_EQ(server.teamOf(a), 1);
    ASSERT_EQ(server.teamOf(b), 2);

    for (int round = 1; round <= 2; ++round) {
        server.resetAgent(a, makeDuelist(0.0));
        server.resetAgent(b, makeDuelist(3000.0));
        ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 8)) << "round " << round;
        ASSERT_TRUE(tickUntilKilled(server, a, b, 400)) << "round " << round;
        EXPECT_EQ(server.teamScores()[1], round);
        EXPECT_EQ(server.roundIndex(), static_cast<std::uint32_t>(round));
    }
    // Two rounds banked = the score limit: this intermission ends the MATCH.
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_warmup, 8));
    EXPECT_EQ(server.roundIndex(), 0u);
    for (std::int64_t score : server.teamScores()) EXPECT_EQ(score, 0);
}

// LifeKind::k_round_based is orthogonal to team count: a three-team round-based
// mode is expressible, and an eliminated player stays out of the CURRENT round
// only -- refused a respawn until the round it lost has ended.
TEST(GameServerTest, EliminatedPlayerCannotRespawnUntilTheRoundEnds) {
    GameServer server(makeFlatMap(), Slice{}, 1024);
    ModeRules rules = rulesFor(ModeKind::k_tdm);
    rules.life = LifeKind::k_round_based;  // a round-based tdm, not a duel
    rules.scoring = ScoringKind::k_rounds;
    rules.team_count = 3;  // three slots, so one kill does not end the round
    rules.score_limit = 5;
    rules.warmup_s = 0;
    rules.intermission_s = 0;
    rules.time_limit_s = 1;  // 100 ticks: the round ends on the clock, no kill
    server.setModeRules(rules);

    std::uint64_t const a = server.addAgent(makeDuelist(0.0));
    std::uint64_t const b = server.addAgent(makeDuelist(3000.0));
    std::uint64_t const c = server.addAgent(makeDuelist(6000.0));
    server.joinQueue(a);
    server.joinQueue(b);
    server.joinQueue(c);
    server.tick();  // warmup promotes all three
    ASSERT_EQ(server.teamOf(c), 3);
    server.resetAgent(a, makeDuelist(0.0));
    server.resetAgent(b, makeDuelist(3000.0));
    server.resetAgent(c, makeDuelist(6000.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 8));

    ASSERT_TRUE(tickUntilKilled(server, a, b, 90));
    EXPECT_TRUE(server.isEliminated(b));
    EXPECT_EQ(server.match().phase, MatchPhase::k_live) << "two are still in it";

    server.resetAgent(b, makeDuelist(3000.0));
    EXPECT_FALSE(hasAgent(server.state(), b)) << "eliminated: no respawn inside the round";

    // Nobody else dies, so the round ends on its time limit -- a draw between
    // the survivors, scoring nothing -- and b is spawnable again.
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_intermission, 200));
    for (std::int64_t score : server.teamScores())
        EXPECT_EQ(score, 0) << "a timed-out round is a draw";
    EXPECT_FALSE(server.isEliminated(b));
    server.resetAgent(b, makeDuelist(3000.0));
    EXPECT_TRUE(hasAgent(server.state(), b));
}

// The announcements a ladder makes about itself: a promotion, a round start,
// an elimination naming its killer, a round end and a match end.
TEST(GameServerTest, MatchEventsAnnounceThePromotionRoundAndElimination) {
    GameServer server(makeFlatMap(), Slice{}, 512);
    server.setModeRules(instantDuelRules(1));
    std::uint64_t const a = server.addAgent(makeDuelist(0.0));
    std::uint64_t const b = server.addAgent(makeDuelist(3000.0));
    server.joinQueue(a);
    server.joinQueue(b);

    std::vector<MatchEventData> seen;
    auto const drain = [&] {
        for (MatchEventData const& e : server.matchEvents()) seen.push_back(e);
    };
    auto const first = [&](MatchEventKind kind) -> MatchEventData const* {
        for (MatchEventData const& e : seen) {
            if (e.kind == kind) return &e;
        }
        return nullptr;
    };

    server.tick();  // promotion
    drain();
    server.resetAgent(a, makeDuelist(0.0));
    server.resetAgent(b, makeDuelist(3000.0));
    ASSERT_TRUE(server.forceReady());
    int const countdown_ticks =
        static_cast<int>(std::int64_t{k_ready_countdown_s} * k_second_ns / k_tick_ns);
    for (int t = 0; t < 4 + countdown_ticks && server.match().phase != MatchPhase::k_live; ++t) {
        server.tick();
        drain();
    }
    ASSERT_EQ(server.match().phase, MatchPhase::k_live);
    PlayerInputState in;
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    in.controls.fire_held = true;
    // z=1500, not the victim's mid-torso -- level with the shooter's own hand muzzle height
    // rather than steeply below it, so the muzzle-relative launch direction (see
    // spawnFiredProjectile's own doc comment) stays a shallow, near-level shot instead of
    // pitching down through the ground within the chaingun's single (~8m) physics-tick step.
    in.controls.aim_target = Vec3Point<ExactLength>{3000 * mm, 0 * mm, 1500 * mm};
    for (int t = 0; t < 400 && server.match().phase == MatchPhase::k_live; ++t) {
        in.controls.tick = server.state().tick;
        server.setInput(a, in);
        server.tick();
        drain();
    }
    ASSERT_EQ(server.match().phase, MatchPhase::k_intermission);

    ASSERT_NE(first(MatchEventKind::k_up_next), nullptr);
    EXPECT_EQ(first(MatchEventKind::k_up_next)->subject_agent, a);
    EXPECT_EQ(first(MatchEventKind::k_up_next)->winner_team, 1);

    ASSERT_NE(first(MatchEventKind::k_round_start), nullptr);
    EXPECT_EQ(first(MatchEventKind::k_round_start)->subject_agent, a);
    EXPECT_EQ(first(MatchEventKind::k_round_start)->other_agent, b);

    ASSERT_NE(first(MatchEventKind::k_elimination), nullptr);
    EXPECT_EQ(first(MatchEventKind::k_elimination)->subject_agent, b);
    EXPECT_EQ(first(MatchEventKind::k_elimination)->other_agent, a) << "named its killer";

    ASSERT_NE(first(MatchEventKind::k_round_end), nullptr);
    EXPECT_EQ(first(MatchEventKind::k_round_end)->subject_agent, a);
    EXPECT_EQ(first(MatchEventKind::k_round_end)->winner_team, 1);
    EXPECT_EQ(first(MatchEventKind::k_round_end)->round_index, 1u);

    ASSERT_NE(first(MatchEventKind::k_match_end), nullptr) << "score_limit 1: one round decides it";
    EXPECT_EQ(first(MatchEventKind::k_match_end)->subject_agent, a);
}

// The load-bearing regression: the ladder must be completely inert for a mode
// that is not round-based. Registering every player still leaves roam's free
// play and tdm's continuous respawn exactly as they were.
TEST(GameServerTest, QueueIsInertForModesThatAreNotRoundBased) {
    for (ModeKind kind : {ModeKind::k_roam, ModeKind::k_tdm}) {
        GameServer server(makeFlatMap(), Slice{}, 256);
        ModeRules rules = rulesFor(kind);
        rules.warmup_s = 0;  // so tdm reaches live inside this test's tick budget
        server.setModeRules(rules);
        std::uint64_t const a = server.addAgent(makeAgent(0.0, 1000.0));
        std::uint64_t const b = server.addAgent(makeAgent(3000.0, 1000.0));
        std::uint64_t const c = server.addAgent(makeAgent(6000.0, 1000.0));
        if (kind == ModeKind::k_tdm) {
            EXPECT_TRUE(server.assignTeam(a, 1));
            EXPECT_TRUE(server.assignTeam(b, 2));
            ASSERT_TRUE(server.assignTeam(c, 1));
        }
        server.joinQueue(a);
        server.joinQueue(b);
        server.joinQueue(c);
        // Nobody was moved to the spectators and nobody lost a body.
        EXPECT_EQ(server.state().agents.size(), 3u);
        EXPECT_EQ(server.teamOf(c), kind == ModeKind::k_tdm ? 1 : 0);
        if (kind == ModeKind::k_tdm) ASSERT_TRUE(server.forceReady());

        int const ticks =
            40 + static_cast<int>(std::int64_t{k_ready_countdown_s} * k_second_ns / k_tick_ns);
        for (int t = 0; t < ticks; ++t) {
            server.tick();
            // k_team_joined (from the assignTeam calls above), k_kill and tdm's ready countdown
            // fire in every mode now -- what stays inert here is the round taxonomy.
            for (MatchEventData const& event : server.matchEvents()) {
                EXPECT_TRUE(event.kind == MatchEventKind::k_kill ||
                            event.kind == MatchEventKind::k_team_joined ||
                            event.kind == MatchEventKind::k_countdown)
                    << "no round announcements outside a ladder";
            }
            EXPECT_FALSE(server.isEliminated(a));
            EXPECT_EQ(server.state().agents.size(), 3u);
        }
        // roam stays pinned live; tdm still runs its own warmup -> live clock.
        EXPECT_EQ(server.match().phase, MatchPhase::k_live);
        // A dead player is respawnable at once -- continuous life, unchanged.
        server.resetAgent(a, makeAgent(500.0, 1000.0));
        EXPECT_TRUE(hasAgent(server.state(), a));
    }
}

// A suicide (bind_respawn's "die and re-pick") is a death like any other: one
// DeathEvent on the ordinary stream, attributed to the victim itself, counted
// as a death and never as a kill, and the body pruned by the same tick.
TEST(GameServerTest, SuicideDiesThroughTheOrdinaryDeathPath) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 0.0));

    EXPECT_FALSE(server.killAgent(id + 100)) << "no such body";
    ASSERT_TRUE(server.killAgent(id));
    EXPECT_FALSE(server.killAgent(id)) << "already dying: not a second death";

    server.tick();
    ASSERT_EQ(server.events().deaths.size(), 1u);
    EXPECT_EQ(server.events().deaths.front().victim, id);
    EXPECT_EQ(server.events().deaths.front().killer, id) << "a suicide kills itself";
    EXPECT_FALSE(hasAgent(server.state(), id)) << "the body must be pruned";
    ASSERT_EQ(server.stats().count(id), 1u);
    EXPECT_EQ(server.stats().at(id).deaths, 1);
    EXPECT_EQ(server.stats().at(id).kills, 0);
}

// killAgent's own doc says it "drains this agent's armor" directly -- bypassing
// applyDamage/applyArmorDamage entirely, unlike every real hit, so a suicide must leave
// last_damage untouched even though it zeroes the agent's armor outright -- checked before the
// next tick() prunes the body, per killAgent's own "NEXT tick's stepWorld kills it" doc.
TEST(GameServerTest, SuicideDrainsArmorWithoutTouchingLastDamage) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 0.0));

    ASSERT_TRUE(server.killAgent(id));
    ASSERT_TRUE(hasAgent(server.state(), id)) << "pruned only on the next tick";

    bool checked = false;
    for (PlayerState const& agent : server.state().agents) {
        if (agent.spawn.agent_id != id) continue;
        checked = true;
        EXPECT_LE(agent.live.vitals.armor, 0);
        EXPECT_FALSE(agent.live.vitals.last_damage.has_value());
    }
    EXPECT_TRUE(checked);
}

// The same suicide's k_kill match event names itself as both subject
// and other, with the environment detail sentinel -- a self-kill reads "k'ed out", never naming
// a weapon.
TEST(GameServerTest, SuicideKillEventNamesItselfWithEnvironmentDetail) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));
    ASSERT_TRUE(server.killAgent(id));

    std::vector<MatchEventData> kills;
    for (int t = 0; t < 5; ++t) {
        server.tick();
        for (MatchEventData const& e : server.matchEvents()) {
            if (e.kind == MatchEventKind::k_kill) kills.push_back(e);
        }
    }
    ASSERT_EQ(kills.size(), 1u);
    EXPECT_EQ(kills[0].subject_agent, id);
    EXPECT_EQ(kills[0].other_agent, id);
    EXPECT_EQ(kills[0].detail, k_kill_detail_environment);
}

// ...and it costs the same as any other death inside a live round: the duelist
// that kills itself is eliminated, so the round ends exactly as a shot would
// have ended it.
TEST(GameServerTest, SuicideEliminatesTheDuelistFromTheRound) {
    GameServer server(makeFlatMap(), Slice{}, 512);
    server.setModeRules(instantDuelRules(1));
    std::uint64_t const a = server.addAgent(makeDuelist(0.0));
    std::uint64_t const b = server.addAgent(makeDuelist(3000.0));
    server.joinQueue(a);
    server.joinQueue(b);
    server.tick();
    server.resetAgent(a, makeDuelist(0.0));
    server.resetAgent(b, makeDuelist(3000.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 4));

    ASSERT_TRUE(server.killAgent(b));
    server.tick();
    bool eliminated_b = false;
    for (MatchEventData const& e : server.matchEvents()) {
        if (e.kind == MatchEventKind::k_elimination && e.subject_agent == b) eliminated_b = true;
    }
    EXPECT_TRUE(eliminated_b) << "a suicide is an elimination like any other death";
    EXPECT_NE(server.match().phase, MatchPhase::k_live) << "the round ended on it";
    EXPECT_EQ(server.stats().at(a).kills, 0) << "nobody is credited with a suicide";
}

// ---------------------------------------------------------------------------
// GameServer::addDeployable/removeDeployable, and tick()'s
// own deployable pruning/events/stats-exclusion.
// ---------------------------------------------------------------------------

namespace {

DeployableState validDeployable() {
    DeployableState d;
    d.spawn.half_extents = Vec3<ExactLength>{300 * mm, 300 * mm, 300 * mm};
    d.live.hitpoints = 100;
    d.spawn.hitpoints_max = 100;
    d.live.shield = 0;
    d.spawn.shield_max = 0;
    d.spawn.team_id = 0;
    return d;
}

}  // namespace

TEST(GameServerTest, AddDeployableMintsSequentialIdsStartingAtOne) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    EXPECT_EQ(server.addDeployable(validDeployable()), 1u);
    EXPECT_EQ(server.addDeployable(validDeployable()), 2u);
    EXPECT_EQ(server.addDeployable(validDeployable()), 3u);
    EXPECT_EQ(server.state().deployables.size(), 3u);
}

// A pre-composed world with ids {5, 9} already present mints 10 next --
// future ids continue past the highest one already there, same convention
// as m_next_agent_id.
TEST(GameServerTest, PreComposedWorldDeployableIdsContinuePastTheHighestExisting) {
    WorldState initial;
    initial.rules.slice = Slice{};
    DeployableState a = validDeployable();
    a.spawn.id = 5;
    DeployableState b = validDeployable();
    b.spawn.id = 9;
    initial.deployables = {a, b};

    GameServer server(makeFlatMap(), initial, 64);
    EXPECT_EQ(server.addDeployable(validDeployable()), 10u);
}

// A nonzero id is kept as given, and replaces an existing deployable with
// that id IN PLACE (same vector position) rather than appending a duplicate.
TEST(GameServerTest, NonzeroIdReplacesAnExistingDeployableInPlace) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    ASSERT_EQ(server.addDeployable(validDeployable()), 1u);
    DeployableState const second = validDeployable();
    ASSERT_EQ(server.addDeployable(second), 2u);

    DeployableState replacement = validDeployable();
    replacement.spawn.id = 2;
    replacement.live.hitpoints = 42;
    EXPECT_EQ(server.addDeployable(replacement), 2u);

    ASSERT_EQ(server.state().deployables.size(), 2u);
    EXPECT_EQ(server.state().deployables[1].spawn.id, 2u);
    EXPECT_EQ(server.state().deployables[1].live.hitpoints, 42);
}

// Every documented precondition violation returns 0 and adds nothing --
// one violated field per case, everything else left valid.
TEST(GameServerTest, AddDeployablePreconditionViolationsReturnZeroAndAddNothing) {
    auto const expect_rejected = [](DeployableState const& d) {
        GameServer server(makeFlatMap(), Slice{}, 64);
        EXPECT_EQ(server.addDeployable(d), 0u);
        EXPECT_TRUE(server.state().deployables.empty());
    };

    DeployableState zero_half_x = validDeployable();
    zero_half_x.spawn.half_extents.x = 0 * mm;
    expect_rejected(zero_half_x);

    DeployableState zero_half_y = validDeployable();
    zero_half_y.spawn.half_extents.y = 0 * mm;
    expect_rejected(zero_half_y);

    DeployableState zero_half_z = validDeployable();
    zero_half_z.spawn.half_extents.z = 0 * mm;
    expect_rejected(zero_half_z);

    DeployableState zero_hitpoints = validDeployable();
    zero_hitpoints.live.hitpoints = 0;
    expect_rejected(zero_hitpoints);

    DeployableState negative_shield = validDeployable();
    negative_shield.live.shield = -1;
    expect_rejected(negative_shield);

    DeployableState shield_over_max = validDeployable();
    shield_over_max.spawn.shield_max = 50;
    shield_over_max.live.shield = 51;
    expect_rejected(shield_over_max);

    DeployableState hitpoints_over_max = validDeployable();
    hitpoints_over_max.spawn.hitpoints_max = 50;
    hitpoints_over_max.live.hitpoints = 51;
    expect_rejected(hitpoints_over_max);

    DeployableState spectator_team = validDeployable();
    spectator_team.spawn.team_id = k_spectator_team;
    expect_rejected(spectator_team);

    DeployableState team_past_max = validDeployable();
    team_past_max.spawn.team_id = static_cast<std::uint8_t>(k_max_teams + 1);
    expect_rejected(team_past_max);

    DeployableState bad_kind = validDeployable();
    bad_kind.spawn.kind = static_cast<DeployableKind>(k_deployable_kind_count);
    expect_rejected(bad_kind);
}

TEST(GameServerTest, RemoveDeployableReturnsFalseForAnUnknownIdAndTrueOnRemoval) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const id = server.addDeployable(validDeployable());

    EXPECT_FALSE(server.removeDeployable(id + 100));
    EXPECT_TRUE(server.removeDeployable(id));
    EXPECT_TRUE(server.state().deployables.empty());
    EXPECT_FALSE(server.removeDeployable(id)) << "already removed";
}

// tick() prunes a deployable that reached 0 hitpoints and names it in
// events().deployable_destroyed -- the same event stream deaths/damage use.
TEST(GameServerTest, TickPrunesADestroyedDeployableAndNamesItInEvents) {
    WorldState initial;
    initial.rules.slice = Slice{};
    DeployableState d = validDeployable();
    d.spawn.id = 5;
    d.live.hitpoints = 1;
    d.spawn.hitpoints_max = 1;
    d.live.center = Vec3Point<ExactLength>{2900 * mm, 0 * mm, 1000 * mm};
    d.spawn.half_extents = Vec3<ExactLength>{500 * mm, 2000 * mm, 2000 * mm};
    initial.deployables = {d};

    ProjectileState round;
    round.spawn.weapon = weapon::WeaponType::k_chaingun_s;
    round.spawn.owner = 99;
    round.live.position = Vec3Point<ExactLength>{2300 * mm, 0 * mm, 1000 * mm};
    round.live.prev_position = round.live.position;
    round.live.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    initial.projectiles = {round};

    GameServer server(makeFlatMap(), initial, 64);
    server.tick();

    EXPECT_TRUE(server.state().deployables.empty());
    ASSERT_EQ(server.events().deployable_destroyed.size(), 1u);
    EXPECT_EQ(server.events().deployable_destroyed.front().deployable_id, 5u);
    ASSERT_EQ(server.events().deployable_damage.size(), 1u);
    EXPECT_EQ(server.events().deployable_damage.front().deployable_id, 5u);
}

// A deployable is not a player: damaging/destroying one must never touch any
// agent's stats row (damage_dealt is player-only, per WorldStepEvents' own
// doc comment on the deployable event types).
TEST(GameServerTest, StatsAreUnaffectedByDeployableDamage) {
    WorldState initial;
    initial.rules.slice = Slice{};
    PlayerState shooter = makeAgent(50'000.0, 0.0);  // far away, uninvolved otherwise
    shooter.spawn.agent_id = 7;
    initial.agents = {shooter};

    DeployableState d = validDeployable();
    d.spawn.id = 5;
    d.live.hitpoints = 1;
    d.spawn.hitpoints_max = 1;
    d.live.center = Vec3Point<ExactLength>{2900 * mm, 0 * mm, 1000 * mm};
    d.spawn.half_extents = Vec3<ExactLength>{500 * mm, 2000 * mm, 2000 * mm};
    initial.deployables = {d};

    ProjectileState round;
    round.spawn.weapon = weapon::WeaponType::k_chaingun_s;
    round.spawn.owner = shooter.spawn.agent_id;
    round.live.position = Vec3Point<ExactLength>{2300 * mm, 0 * mm, 1000 * mm};
    round.live.prev_position = round.live.position;
    round.live.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    initial.projectiles = {round};

    GameServer server(makeFlatMap(), initial, 64);
    server.tick();
    ASSERT_TRUE(server.state().deployables.empty()) << "test setup: the deployable must be hit";

    auto const& stats = server.stats();
    if (stats.count(7) != 0) {
        EXPECT_EQ(stats.at(7).damage_dealt, 0);
        EXPECT_EQ(stats.at(7).kills, 0);
    }
}

// ---------------------------------------------------------------------------
// resetAgent's own mine-detonation clause: switching to a non-mine loadout on respawn
// detonates only the respawning agent's own live mines.
// ---------------------------------------------------------------------------

namespace {

// Far from every agent placed in these tests, so stepMine's own arm/contact rules never fire on
// their own -- the only thing that can destroy this mine here is resetAgent's own
// detonate-on-switch clause.
DeployableState farAwayOwnedMine(std::uint64_t owner, double x_mm) {
    DeployableState mine;
    mine.spawn.kind = DeployableKind::k_mine;
    mine.spawn.owner = owner;
    mine.spawn.half_extents = deployableHalfExtents(DeployableKind::k_mine);
    mine.live.hitpoints = k_mine_hitpoints;
    mine.spawn.hitpoints_max = k_mine_hitpoints;
    mine.live.center =
        Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)), 0 * mm, 900 * mm};
    return mine;
}

}  // namespace

TEST(GameServerTest, ResetAgentToANonMineLoadoutDetonatesOnlyThatAgentsOwnLiveMines) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const owner_id = server.addAgent(makeAgent(0.0, 0.0));
    std::uint64_t const other_id = server.addAgent(makeAgent(2000.0, 0.0));

    std::uint64_t const owner_mine_id = server.addDeployable(farAwayOwnedMine(owner_id, 80'000.0));
    std::uint64_t const other_mine_id = server.addDeployable(farAwayOwnedMine(other_id, 90'000.0));

    PlayerState respawned = makeAgent(0.0, 0.0, owner_id);
    respawned.live.arm.item = ArmItem::k_grenade;
    respawned.spawn.arm_weapon = weapon::armThrowWeapon(
        weapon::ImpactBehavior::k_bouncy, weapon::PayloadType::k_explosive);  // not a mine loadout
    server.resetAgent(owner_id, respawned);

    // resetAgent's own doc: "every one of agent_id's own live DeployableKind::k_mine deployables
    // is zeroed (hitpoints = 0) here" -- immediately, before the next tick prunes it.
    bool found_owner_mine_zeroed = false;
    for (DeployableState const& d : server.state().deployables) {
        if (d.spawn.id == owner_mine_id) found_owner_mine_zeroed = (d.live.hitpoints == 0);
        if (d.spawn.id == other_mine_id)
            EXPECT_GT(d.live.hitpoints, 0) << "another agent's mine must be safe";
    }
    EXPECT_TRUE(found_owner_mine_zeroed);

    server.tick();  // the ordinary mine-chain pass prunes the zeroed mine like any other

    bool owner_mine_still_present = false;
    bool other_mine_still_present = false;
    for (DeployableState const& d : server.state().deployables) {
        if (d.spawn.id == owner_mine_id) owner_mine_still_present = true;
        if (d.spawn.id == other_mine_id) other_mine_still_present = true;
    }
    EXPECT_FALSE(owner_mine_still_present);
    EXPECT_TRUE(other_mine_still_present);
}

TEST(GameServerTest, ResetAgentToAnotherMineLoadoutLeavesLiveMinesUntouched) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const owner_id = server.addAgent(makeAgent(0.0, 0.0));
    std::uint64_t const mine_id = server.addDeployable(farAwayOwnedMine(owner_id, 80'000.0));

    PlayerState respawned = makeAgent(0.0, 0.0, owner_id);
    respawned.live.arm.item = ArmItem::k_grenade;
    respawned.spawn.arm_weapon =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_placed,
                               weapon::PayloadType::k_explosive);  // still a mine loadout
    server.resetAgent(owner_id, respawned);

    bool found = false;
    for (DeployableState const& d : server.state().deployables) {
        if (d.spawn.id == mine_id) {
            found = true;
            EXPECT_GT(d.live.hitpoints, 0);
        }
    }
    EXPECT_TRUE(found);
}

// --- resetAgent's pouch: capacity minus the owner's live placed items ---

namespace {

DeployableState farAwayOwnedMarker(std::uint64_t owner, double x_mm) {
    DeployableState marker;
    marker.spawn.kind = DeployableKind::k_marker_turret;
    marker.spawn.owner = owner;
    marker.spawn.half_extents = deployableHalfExtents(DeployableKind::k_marker_turret);
    marker.live.hitpoints = 100;
    marker.spawn.hitpoints_max = 100;
    marker.live.center =
        Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)), 0 * mm, 900 * mm};
    return marker;
}

PlayerState const* agentById(GameServer const& server, std::uint64_t id) {
    for (PlayerState const& a : server.state().agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

PlayerState withMarkerArm(PlayerState p) {
    p.spawn.arm_weapon = weapon::WeaponType::k_marker;
    p.live.arm.item = ArmItem::k_marker_turret;
    return p;
}

PlayerState withMineArm(PlayerState p) {
    p.live.arm.item = ArmItem::k_grenade;
    p.spawn.arm_weapon =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_placed, weapon::PayloadType::k_explosive);
    return p;
}

}  // namespace

TEST(GameServerTest, ResetAgentStartsAMarkerPouchShortByTheOwnersLiveMarkersOnly) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const owner_id = server.addAgent(makeAgent(0.0, 0.0));
    std::uint64_t const other_id = server.addAgent(makeAgent(2000.0, 0.0));
    PlayerState respawned = withMarkerArm(makeAgent(0.0, 0.0, owner_id));
    int const capacity = armCapacity(respawned.spawn.suit_type, respawned.live.arm.item);
    ASSERT_GE(capacity, 1) << "test setup: the suit must carry a marker";
    server.addDeployable(farAwayOwnedMarker(owner_id, 80'000.0));
    server.addDeployable(farAwayOwnedMarker(other_id, 85'000.0));
    server.addDeployable(farAwayOwnedMine(owner_id, 90'000.0));
    respawned.live.arm.items_ready = 0;

    server.resetAgent(owner_id, respawned);
    PlayerState const* agent = agentById(server, owner_id);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(static_cast<int>(agent->live.arm.items_ready), capacity - 1);
}

TEST(GameServerTest, ResetAgentStartsAMinePouchShortByTheOwnersLiveMines) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const owner_id = server.addAgent(makeAgent(0.0, 0.0));
    PlayerState respawned = withMineArm(makeAgent(0.0, 0.0, owner_id));
    int const capacity = armCapacity(respawned.spawn.suit_type, respawned.live.arm.item);
    ASSERT_GE(capacity, 2) << "test setup: the suit must carry two mines";
    server.addDeployable(farAwayOwnedMine(owner_id, 80'000.0));
    server.addDeployable(farAwayOwnedMine(owner_id, 90'000.0));
    server.addDeployable(farAwayOwnedMarker(owner_id, 70'000.0));

    server.resetAgent(owner_id, respawned);
    PlayerState const* agent = agentById(server, owner_id);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(static_cast<int>(agent->live.arm.items_ready), capacity - 2);
}

TEST(GameServerTest, ResetAgentWithNoLivePlacedItemsStartsAFullPouchWhateverItHeld) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const owner_id = server.addAgent(makeAgent(0.0, 0.0));
    PlayerState respawned = withMarkerArm(makeAgent(0.0, 0.0, owner_id));
    respawned.live.arm.items_ready = 0;
    server.resetAgent(owner_id, respawned);
    PlayerState const* agent = agentById(server, owner_id);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(static_cast<int>(agent->live.arm.items_ready),
              armCapacity(respawned.spawn.suit_type, respawned.live.arm.item));
}

TEST(GameServerTest, ResetAgentFloorsThePouchAtZeroWithMoreLiveMarkersThanCapacity) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const owner_id = server.addAgent(makeAgent(0.0, 0.0));
    PlayerState const respawned = withMarkerArm(makeAgent(0.0, 0.0, owner_id));
    int const capacity = armCapacity(respawned.spawn.suit_type, respawned.live.arm.item);
    for (int i = 0; i <= capacity; ++i) {
        server.addDeployable(farAwayOwnedMarker(owner_id, 60'000.0 + 3000.0 * i));
    }
    server.resetAgent(owner_id, respawned);
    PlayerState const* agent = agentById(server, owner_id);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->live.arm.items_ready, 0);
}

// --- setAgentWeapons (the tutorial's weapon grants) -----------------

std::array<weapon::WeaponType, k_inventory_slot_count> const k_valid_light_loadout = {
    weapon::WeaponType::k_sword,      weapon::WeaponType::k_ball_launcher,
    weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_none,
    weapon::WeaponType::k_none,       weapon::WeaponType::k_none};

TEST(SetAgentWeaponsTest, ReplacesWeaponsAndCurrentSlotZerosCooldownsLeavesEverythingElse) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    PlayerState initial = makeAgent(1234.0, 5678.0);
    initial.live.body.velocity = Vec3<ExactSpeed>{100 * mm / s, 0 * mm / s, -50 * mm / s};
    initial.live.vitals.energy = 777;
    initial.live.vitals.armor = 321;
    initial.live.vitals.shield = 111;
    initial.live.slots.cooldown_remaining[0] = 500'000'000 * ns;
    initial.live.slots.cooldown_remaining[2] = 250'000'000 * ns;
    std::uint64_t const id = server.addAgent(initial);

    EXPECT_TRUE(server.setAgentWeapons(id, k_valid_light_loadout, /*current_slot=*/1));

    PlayerState const* agent = nullptr;
    for (PlayerState const& a : server.state().agents) {
        if (a.spawn.agent_id == id) agent = &a;
    }
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->spawn.loadout.weapons, k_valid_light_loadout);
    EXPECT_EQ(agent->live.slots.current, 1);
    for (NanosecondI64 const remaining : agent->live.slots.cooldown_remaining) {
        EXPECT_EQ(remaining, 0 * ns);
    }
    // Untouched: position, velocity, energy, armor, shield.
    EXPECT_EQ(toMillimeters(agent->live.body.position.x),
              toMillimeters(initial.live.body.position.x));
    EXPECT_EQ(toMillimeters(agent->live.body.position.z),
              toMillimeters(initial.live.body.position.z));
    EXPECT_EQ(agent->live.body.velocity.x.numerical_value_in(mm / s),
              initial.live.body.velocity.x.numerical_value_in(mm / s));
    EXPECT_EQ(agent->live.vitals.energy, 777);
    EXPECT_EQ(agent->live.vitals.armor, 321);
    EXPECT_EQ(agent->live.vitals.shield, 111);
}

// setAgentWeapons' own doc contract -- every magazine_rounds/magazine_reload_
// remaining entry is re-stamped from the NEW weapons, the same rule a fresh spawn applies.
TEST(SetAgentWeaponsTest, RestampsMagazineFieldsFromTheNewWeapons) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    PlayerState initial = makeAgent(0.0, 0.0);
    initial.live.slots.magazine_rounds[2] =
        1;  // stale, from a previous (different) magazine weapon
    initial.live.slots.magazine_reload_remaining[2] = 500'000'000 * ns;
    std::uint64_t const id = server.addAgent(initial);

    std::array<weapon::WeaponType, k_inventory_slot_count> const impaler_loadout = {
        weapon::WeaponType::k_sword, weapon::WeaponType::k_pistol, weapon::WeaponType::k_impaler_s,
        weapon::WeaponType::k_none,  weapon::WeaponType::k_none,   weapon::WeaponType::k_none};
    EXPECT_TRUE(server.setAgentWeapons(id, impaler_loadout, /*current_slot=*/1));

    PlayerState const* agent = nullptr;
    for (PlayerState const& a : server.state().agents) {
        if (a.spawn.agent_id == id) agent = &a;
    }
    ASSERT_NE(agent, nullptr);
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        EXPECT_EQ(agent->live.slots.magazine_rounds[i], magazineRounds(impaler_loadout[i]))
            << "slot " << i;
        EXPECT_EQ(agent->live.slots.magazine_reload_remaining[i], 0 * ns) << "slot " << i;
    }
}

// A granted loadout starts at rest, even onto the same chaingun slot.
TEST(SetAgentWeaponsTest, ResetsTheSpinToRest) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    PlayerState initial = makeAgent(0.0, 0.0);
    initial.spawn.loadout.weapons = k_valid_light_loadout;
    initial.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    initial.live.slots.spin_ns = weaponSpinup(weapon::WeaponType::k_chaingun_s);
    std::uint64_t const id = server.addAgent(initial);

    EXPECT_TRUE(server.setAgentWeapons(id, k_valid_light_loadout, /*current_slot=*/2));

    PlayerState const* agent = nullptr;
    for (PlayerState const& a : server.state().agents) {
        if (a.spawn.agent_id == id) agent = &a;
    }
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->live.slots.spin_ns, 0 * ns);
}

TEST(SetAgentWeaponsTest, CurrentSlotNamingAnEmptySlotIsRejectedAndChangesNothing) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    PlayerState const initial = makeAgent(0.0, 0.0);
    std::uint64_t const id = server.addAgent(initial);

    // Slot 3 (medium) is k_none in this otherwise-valid loadout.
    EXPECT_FALSE(server.setAgentWeapons(id, k_valid_light_loadout, /*current_slot=*/3));

    PlayerState const* agent = nullptr;
    for (PlayerState const& a : server.state().agents) {
        if (a.spawn.agent_id == id) agent = &a;
    }
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->spawn.loadout.weapons, initial.spawn.loadout.weapons);
    EXPECT_EQ(agent->live.slots.current, initial.live.slots.current);
}

TEST(SetAgentWeaponsTest, ALoadoutThatFailsValidateLoadoutIsRejectedAndChangesNothing) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    PlayerState const initial = makeAgent(0.0, 0.0);  // suit::SuitType::k_light
    std::uint64_t const id = server.addAgent(initial);

    // A medium-category weapon does not fit the light suit's small slot.
    std::array<weapon::WeaponType, k_inventory_slot_count> const invalid_for_light = {
        weapon::WeaponType::k_sword, weapon::WeaponType::k_none,
        weapon::WeaponType::k_disc_launcher_m, weapon::WeaponType::k_none,
        weapon::WeaponType::k_none};
    EXPECT_FALSE(server.setAgentWeapons(id, invalid_for_light, /*current_slot=*/0));

    PlayerState const* agent = nullptr;
    for (PlayerState const& a : server.state().agents) {
        if (a.spawn.agent_id == id) agent = &a;
    }
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->spawn.loadout.weapons, initial.spawn.loadout.weapons);
}

TEST(SetAgentWeaponsTest, NoBodyReturnsFalse) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    EXPECT_FALSE(server.setAgentWeapons(999, k_valid_light_loadout, 1));
}

TEST(SetAgentWeaponsTest, SpectatorHasNoBodySoItReturnsFalse) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 0.0));
    server.assignSpectator(id);
    EXPECT_FALSE(server.setAgentWeapons(id, k_valid_light_loadout, 1));
}

// -- setAgentWeapons (its own \detail): no input carries a slot level, so the agent's ordinary
// next inputs -- which select nothing -- can never undo a grant.
TEST(SetAgentWeaponsTest, GrantedSlotHoldsAcrossTheAgentsNextInputs) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    PlayerState initial = makeAgent(0.0, 0.0);
    initial.spawn.loadout.weapons =
        k_valid_light_loadout;  // melee(0) / ball_launcher(1) / chaingun_s(2)
    initial.live.slots.current = 0;
    std::uint64_t const id = server.addAgent(initial);

    // Buffered before the grant: ordinary controls, no slot selection.
    PlayerInputState input;
    input.controls.move_right = true;
    server.setInput(id, input);

    ASSERT_TRUE(server.setAgentWeapons(id, k_valid_light_loadout, /*current_slot=*/1));

    for (int tick = 0; tick < 3; ++tick) {
        server.tick();
        PlayerState const* agent = findAgent(server.state(), id);
        ASSERT_NE(agent, nullptr);
        EXPECT_EQ(agent->live.slots.current, 1) << "tick " << tick;
    }
}

// setAgentWeapons' pending override must not outlive the agent it was armed for: a resetAgent
// between the grant and its consuming tick must not let the stale target slot leak into the
// fresh spawn's own slot.
TEST(SetAgentWeaponsTest, AResetBeforeTheGrantsTickDoesNotLeakTheStaleSlotIntoTheRespawn) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    PlayerState initial = makeAgent(0.0, 0.0);
    initial.spawn.loadout.weapons = k_valid_light_loadout;
    initial.live.slots.current = 0;
    std::uint64_t const id = server.addAgent(initial);

    ASSERT_TRUE(server.setAgentWeapons(id, k_valid_light_loadout, /*current_slot=*/1));
    // No tick() here: the grant is armed but never consumed before the respawn below.

    PlayerState respawned = makeAgent(0.0, 0.0, id);
    respawned.spawn.loadout.weapons = k_valid_light_loadout;
    respawned.live.slots.current = 0;  // the fresh spawn's own slot, not the stale grant's target
    server.resetAgent(id, respawned);

    server.tick();  // no input on record for the new life -> a default input selects nothing

    PlayerState const* agent = findAgent(server.state(), id);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->live.slots.current, 0)
        << "a pending grant from before resetAgent must not force the fresh spawn off its own slot";
}

// Same guarantee across an actual death: a grant armed just before killAgent must not survive as
// an orphaned override that resurfaces on the agent's later respawn under the same id.
TEST(SetAgentWeaponsTest, APendingGrantDoesNotSurviveIntoTheAgentsRespawnAfterDeath) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    PlayerState initial = makeAgent(0.0, 0.0);
    initial.spawn.loadout.weapons = k_valid_light_loadout;
    initial.live.slots.current = 0;
    std::uint64_t const id = server.addAgent(initial);

    ASSERT_TRUE(server.setAgentWeapons(id, k_valid_light_loadout, /*current_slot=*/1));
    ASSERT_TRUE(server.killAgent(id));
    server.tick();  // drained armor kills it; any pending grant must not linger past this
    ASSERT_FALSE(hasAgent(server.state(), id)) << "test setup: the agent must actually be dead";

    PlayerState respawned = makeAgent(0.0, 0.0, id);
    respawned.spawn.loadout.weapons = k_valid_light_loadout;
    respawned.live.slots.current = 0;
    server.resetAgent(id, respawned);

    server.tick();  // no input on record for the new life -> a default input selects nothing

    PlayerState const* agent = findAgent(server.state(), id);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->live.slots.current, 0)
        << "an orphaned grant from the agent's earlier death must "
           "not force the respawn off its own slot";
}

// -- setAgentWeapons / setAgentArm: the documented split ---------------------------------------

constexpr std::size_t k_arm_index = static_cast<std::size_t>(InventorySlot::k_arm);

TEST(SetAgentWeaponsTest, ADifferentArmEntryIsWrittenButTheLiveArmIsNotRederived) {
    GameServer server(flatFloor(), Slice{}, 16);
    PlayerState initial = makeAgent(0.0, 0.0);
    initial.spawn.loadout.weapons = k_valid_light_loadout;
    std::uint64_t const id = server.addAgent(initial);
    ArmItem const item_before = agentById(server, id)->live.arm.item;

    std::array<weapon::WeaponType, k_inventory_slot_count> with_grapple = k_valid_light_loadout;
    with_grapple[k_arm_index] = weapon::WeaponType::k_grapple;
    ASSERT_TRUE(server.setAgentWeapons(id, with_grapple, /*current_slot=*/1));

    PlayerState const* agent = agentById(server, id);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->spawn.loadout.weapons, with_grapple);
    EXPECT_EQ(agent->live.arm.item, item_before);
}

// --- setAgentArm (the tutor's arm grants and respawn refill) ------------------------------------

// A light agent holding k_valid_light_loadout with slot 1 current and the default arm, moving
// and with half its energy so "untouched" is observable.
PlayerState armAgent() {
    PlayerState p = makeAgent(1000.0, 0.0);
    p.spawn.loadout.weapons = k_valid_light_loadout;
    p.live.slots.current = 1;
    p.live.body.velocity = Vec3<ExactSpeed>{300 * mm / s, 0 * mm / s, 0 * mm / s};
    p.live.vitals.energy = suit::describe(p.spawn.suit_type).energy / 2;
    return p;
}

TEST(SetAgentArmTest, GrantsTheGrappleWithAFullPouchAndLeavesBodyEnergyAndSlotUntouched) {
    GameServer server(flatFloor(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(armAgent());
    PlayerState const before = *agentById(server, id);

    EXPECT_TRUE(server.setAgentArm(id, weapon::WeaponType::k_grapple));

    PlayerState const* agent = agentById(server, id);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->spawn.loadout.weapons[k_arm_index], weapon::WeaponType::k_none)
        << "a grapple arm leaves the arm slot empty (fresh-spawn rule)";
    EXPECT_EQ(agent->spawn.arm_weapon, weapon::WeaponType::k_grapple);
    EXPECT_EQ(agent->live.arm.item, ArmItem::k_grapple);
    EXPECT_EQ(agent->live.arm.items_ready,
              armCapacity(suit::SuitType::k_light, ArmItem::k_grapple));
    EXPECT_EQ(agent->live.arm.charge_ns, 0 * ns);
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        if (i == k_arm_index) continue;
        EXPECT_EQ(agent->spawn.loadout.weapons[i], before.spawn.loadout.weapons[i]) << i;
    }
    EXPECT_EQ(toMillimeters(agent->live.body.position.x),
              toMillimeters(before.live.body.position.x));
    EXPECT_EQ(toMillimeters(agent->live.body.position.z),
              toMillimeters(before.live.body.position.z));
    EXPECT_EQ(agent->live.body.velocity.x.numerical_value_in(mm / s),
              before.live.body.velocity.x.numerical_value_in(mm / s));
    EXPECT_EQ(agent->live.vitals.energy, before.live.vitals.energy);
    EXPECT_EQ(agent->live.slots.current, before.live.slots.current);
}

TEST(SetAgentArmTest, TheNextTickReportsTheLoadoutChange) {
    GameServer server(flatFloor(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(armAgent());
    server.tick();
    server.tick();
    ASSERT_TRUE(server.setAgentArm(id, weapon::WeaponType::k_grapple));
    server.tick();
    auto const& changes = server.loadoutChanges();
    auto const row = std::ranges::find_if(
        changes, [id](AgentLoadoutEntryData const& e) { return e.agent_id == id; });
    ASSERT_NE(row, changes.end());
    EXPECT_EQ(row->loadout.weapons, agentById(server, id)->spawn.loadout.weapons);
}

TEST(SetAgentArmTest, AGrappleOrGrenadeArmLeavesTheArmSlotUnselectable) {
    for (weapon::WeaponType const arm :
         {weapon::WeaponType::k_grapple, weapon::WeaponType::k_grenade_impact_rubber}) {
        GameServer server(flatFloor(), Slice{}, 16);
        std::uint64_t const id = server.addAgent(armAgent());
        ASSERT_TRUE(server.setAgentArm(id, arm));
        EXPECT_EQ(agentById(server, id)->spawn.loadout.weapons[k_arm_index],
                  weapon::WeaponType::k_none);
        PlayerInputState in;
        in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_arm);
        server.setInput(id, in);
        server.tick();
        EXPECT_EQ(agentById(server, id)->live.slots.current, 1) << static_cast<int>(arm);
    }
}

TEST(SetAgentArmTest, RubberGrenadesAreAThrownGrenadeArm) {
    GameServer server(flatFloor(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(armAgent());
    EXPECT_TRUE(server.setAgentArm(id, weapon::WeaponType::k_grenade_impact_rubber));
    PlayerState const* agent = agentById(server, id);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->live.arm.item, ArmItem::k_grenade);
    EXPECT_EQ(agent->spawn.arm_weapon, weapon::WeaponType::k_grenade_impact_rubber);
}

TEST(SetAgentArmTest, AnEmptyEntryRestoresTheDefaultThrow) {
    GameServer server(flatFloor(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(armAgent());
    ASSERT_TRUE(server.setAgentArm(id, weapon::WeaponType::k_grapple));
    EXPECT_TRUE(server.setAgentArm(id, weapon::WeaponType::k_none));
    PlayerState const* agent = agentById(server, id);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->spawn.arm_weapon, weapon::k_default_arm_throw);
    EXPECT_EQ(agent->live.arm.item, armItemForWeapon(weapon::k_default_arm_throw));
}

// Holds the arm key 60 ticks and releases it for 60, aimed at `aim`.
void throwOnce(GameServer& server, std::uint64_t id, Vec3Point<ExactLength> const& aim) {
    PlayerInputState in;
    in.controls.aim_target = aim;
    in.intents.throw_held = true;
    server.setInput(id, in);
    for (int t = 0; t < 60; ++t) server.tick();
    in.intents.throw_held = false;
    server.setInput(id, in);
    for (int t = 0; t < 60; ++t) server.tick();
}

TEST(SetAgentArmTest, TheSameArmOnASpentPouchRefillsIt) {
    GameServer server(flatFloor(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(armAgent());
    ASSERT_TRUE(server.setAgentArm(id, weapon::WeaponType::k_grenade_impact_rubber));
    std::uint8_t const full = agentById(server, id)->live.arm.items_ready;
    Vec3Point<ExactLength> const ahead{exactLengthFromMm(5000), 0 * mm, 0 * mm};
    for (int i = 0; i < 5 && agentById(server, id)->live.arm.items_ready == full; ++i) {
        throwOnce(server, id, ahead);
    }
    ASSERT_LT(agentById(server, id)->live.arm.items_ready, full)
        << "test setup: a throw must spend the pouch";

    EXPECT_TRUE(server.setAgentArm(id, weapon::WeaponType::k_grenade_impact_rubber));
    EXPECT_EQ(agentById(server, id)->live.arm.items_ready, full);
}

TEST(SetAgentArmTest, AGrappleOutWhenTheArmChangesBecomesIdle) {
    GameMap map = flatFloor();
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_x_mm = 6000.0;
    box.center_z_mm = 1500.0;
    box.half_x_mm = 1000.0;
    box.half_y_mm = 3000.0;
    box.half_z_mm = 1500.0;
    map.structures.push_back(box);
    buildRegionIndex(&map);
    GameServer server(map, Slice{}, 16);
    std::uint64_t const id = server.addAgent(armAgent());
    ASSERT_TRUE(server.setAgentArm(id, weapon::WeaponType::k_grapple));

    PlayerInputState in;
    in.controls.aim_target =
        Vec3Point<ExactLength>{exactLengthFromMm(5000), 0 * mm, exactLengthFromMm(1500)};
    in.intents.throw_held = true;
    server.setInput(id, in);
    for (int t = 0; t < 60; ++t) server.tick();
    in.intents.throw_held = false;
    server.setInput(id, in);
    for (int t = 0; t < 100 && agentById(server, id)->live.grapple.phase == GrapplePhase::k_idle;
         ++t) {
        server.tick();
    }
    ASSERT_NE(agentById(server, id)->live.grapple.phase, GrapplePhase::k_idle)
        << "test setup: the grapple must be out";

    EXPECT_TRUE(server.setAgentArm(id, weapon::WeaponType::k_grenade_impact_rubber));
    EXPECT_EQ(agentById(server, id)->live.grapple.phase, GrapplePhase::k_idle);
}

// The agent's spawn loadout and live arm, the parts setAgentArm would write.
void expectArmUnchanged(GameServer const& server, std::uint64_t id, PlayerState const& before) {
    PlayerState const* agent = agentById(server, id);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->spawn.loadout.weapons, before.spawn.loadout.weapons);
    EXPECT_EQ(agent->spawn.arm_weapon, before.spawn.arm_weapon);
    EXPECT_EQ(agent->live.arm.item, before.live.arm.item);
    EXPECT_EQ(agent->live.arm.items_ready, before.live.arm.items_ready);
}

TEST(SetAgentArmTest, NoBodyIsRejected) {
    GameServer server(flatFloor(), Slice{}, 16);
    EXPECT_FALSE(server.setAgentArm(999, weapon::WeaponType::k_grapple));
}

TEST(SetAgentArmTest, AnArmHoldingTheFlagIsRejected) {
    GameServer server(flatFloor(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(armAgent());
    PlayerState carrier = armAgent();
    carrier.spawn.agent_id = id;
    carrier.live.arm.item = ArmItem::k_flag;
    server.resetAgent(id, carrier);
    ASSERT_EQ(agentById(server, id)->live.arm.item, ArmItem::k_flag) << "test setup";
    PlayerState const before = *agentById(server, id);
    EXPECT_FALSE(server.setAgentArm(id, weapon::WeaponType::k_grapple));
    expectArmUnchanged(server, id, before);
}

TEST(SetAgentArmTest, TheArmSlotSelectedIsRejected) {
    GameServer server(flatFloor(), Slice{}, 16);
    PlayerState p = armAgent();
    p.spawn.loadout.weapons[k_arm_index] = weapon::WeaponType::k_railgun;
    p.spawn.arm_weapon = weapon::WeaponType::k_railgun;
    p.live.arm.item = ArmItem::k_weapon;
    p.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    std::uint64_t const id = server.addAgent(p);
    ASSERT_EQ(agentById(server, id)->live.slots.current,
              static_cast<std::uint8_t>(InventorySlot::k_arm))
        << "test setup";
    PlayerState const before = *agentById(server, id);
    EXPECT_FALSE(server.setAgentArm(id, weapon::WeaponType::k_grapple));
    expectArmUnchanged(server, id, before);
}

TEST(SetAgentArmTest, AnEntryTheArmSlotDoesNotTakeIsRejected) {
    for (weapon::WeaponType const entry :
         {weapon::WeaponType::k_flag_throw, weapon::WeaponType::k_disc_launcher_m}) {
        ASSERT_FALSE(fitsArmSlot(entry)) << "test premise";
        GameServer server(flatFloor(), Slice{}, 16);
        std::uint64_t const id = server.addAgent(armAgent());
        PlayerState const before = *agentById(server, id);
        EXPECT_FALSE(server.setAgentArm(id, entry)) << static_cast<int>(entry);
        expectArmUnchanged(server, id, before);
    }
}

TEST(SetAgentArmTest, AnEntryTheSuitsLoadoutRejectsIsRejected) {
    std::array<weapon::WeaponType, k_inventory_slot_count> with_protector = k_valid_light_loadout;
    with_protector[k_arm_index] = weapon::WeaponType::k_protector;
    ASSERT_TRUE(fitsArmSlot(weapon::WeaponType::k_protector)) << "test premise";
    ASSERT_FALSE(validateLoadout(Loadout{suit::SuitType::k_light, with_protector}))
        << "test premise";
    GameServer server(flatFloor(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(armAgent());
    PlayerState const before = *agentById(server, id);
    EXPECT_FALSE(server.setAgentArm(id, weapon::WeaponType::k_protector));
    expectArmUnchanged(server, id, before);
}

// --- setAgentSuit (the tutor's armour booths) ---------------------------------------------------

// A heavy set: melee, pistol, light disc, medium chaingun, mortar, shock grenades in the arm.
std::array<weapon::WeaponType, k_inventory_slot_count> const k_heavy_suit_set = {
    weapon::WeaponType::k_sword,           weapon::WeaponType::k_pistol,
    weapon::WeaponType::k_disc_launcher_s, weapon::WeaponType::k_chaingun_m,
    weapon::WeaponType::k_mortar,          weapon::WeaponType::k_grenade_bouncy_shock};

// The suit-dependent fields setAgentSuit writes, plus the inventory.
void expectSuitUnchanged(GameServer const& server, std::uint64_t id, PlayerState const& before) {
    PlayerState const* agent = agentById(server, id);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->spawn.suit_type, before.spawn.suit_type);
    EXPECT_EQ(agent->spawn.loadout.weapons, before.spawn.loadout.weapons);
    EXPECT_EQ(agent->spawn.arm_weapon, before.spawn.arm_weapon);
    EXPECT_EQ(agent->live.slots.current, before.live.slots.current);
    EXPECT_EQ(agent->live.vitals.armor, before.live.vitals.armor);
    EXPECT_EQ(agent->live.vitals.energy, before.live.vitals.energy);
    EXPECT_EQ(agent->live.arm.items_ready, before.live.arm.items_ready);
}

TEST(SetAgentSuitTest, LightToHeavySwapsSuitInventoryArmAndVitalsAndLeavesTheBody) {
    GameServer server(flatFloor(), Slice{}, 16);
    PlayerState p = armAgent();
    p.live.vitals.armor = 1;
    p.live.vitals.shield = 111;
    std::uint64_t const id = server.addAgent(p);
    PlayerState const before = *agentById(server, id);
    ASSERT_TRUE(validateLoadout(Loadout{suit::SuitType::k_heavy, k_heavy_suit_set}));

    EXPECT_TRUE(server.setAgentSuit(id, suit::SuitType::k_heavy, k_heavy_suit_set, 4));

    PlayerState const* agent = agentById(server, id);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->spawn.suit_type, suit::SuitType::k_heavy);
    EXPECT_EQ(agent->live.slots.current, 4);
    Loadout const loadout{suit::SuitType::k_heavy, k_heavy_suit_set};
    EXPECT_EQ(agent->spawn.arm_weapon, armWeapon(loadout));
    EXPECT_EQ(agent->live.arm.item, armItem(loadout));
    EXPECT_EQ(agent->live.arm.items_ready, armCapacity(suit::SuitType::k_heavy, armItem(loadout)));
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        if (i == k_arm_index) continue;
        EXPECT_EQ(agent->spawn.loadout.weapons[i], k_heavy_suit_set[i]) << i;
    }
    for (NanosecondI64 const remaining : agent->live.slots.cooldown_remaining) {
        EXPECT_EQ(remaining, 0 * ns);
    }
    EXPECT_EQ(agent->live.vitals.armor, suit::describe(suit::SuitType::k_heavy).armor);
    EXPECT_EQ(agent->live.vitals.energy, suit::describe(suit::SuitType::k_heavy).energy);
    EXPECT_EQ(agent->live.vitals.shield, before.live.vitals.shield);
    EXPECT_EQ(toMillimeters(agent->live.body.position.x),
              toMillimeters(before.live.body.position.x));
    EXPECT_EQ(toMillimeters(agent->live.body.position.z),
              toMillimeters(before.live.body.position.z));
    EXPECT_EQ(agent->live.body.velocity.x.numerical_value_in(mm / s),
              before.live.body.velocity.x.numerical_value_in(mm / s));
}

TEST(SetAgentSuitTest, TheNextTickReportsOneLoadoutChangeRow) {
    GameServer server(flatFloor(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(armAgent());
    server.tick();
    server.tick();
    ASSERT_TRUE(server.setAgentSuit(id, suit::SuitType::k_heavy, k_heavy_suit_set, 4));
    server.tick();
    auto const& changes = server.loadoutChanges();
    EXPECT_EQ(std::ranges::count_if(
                  changes, [id](AgentLoadoutEntryData const& e) { return e.agent_id == id; }),
              1);
    auto const row = std::ranges::find_if(
        changes, [id](AgentLoadoutEntryData const& e) { return e.agent_id == id; });
    ASSERT_NE(row, changes.end());
    EXPECT_EQ(row->loadout.weapons, agentById(server, id)->spawn.loadout.weapons);
}

TEST(SetAgentSuitTest, HeavyToLightWithALightValidSetIsAccepted) {
    GameServer server(flatFloor(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(armAgent());
    ASSERT_TRUE(server.setAgentSuit(id, suit::SuitType::k_heavy, k_heavy_suit_set, 4));
    ASSERT_TRUE(validateLoadout(Loadout{suit::SuitType::k_light, k_valid_light_loadout}));
    EXPECT_TRUE(server.setAgentSuit(id, suit::SuitType::k_light, k_valid_light_loadout, 1));
    PlayerState const* agent = agentById(server, id);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->spawn.suit_type, suit::SuitType::k_light);
    EXPECT_EQ(agent->spawn.loadout.weapons, k_valid_light_loadout);
    EXPECT_EQ(agent->live.slots.current, 1);
    EXPECT_EQ(agent->live.vitals.armor, suit::describe(suit::SuitType::k_light).armor);
}

TEST(SetAgentSuitTest, ASetInvalidForTheSuitIsRejectedAndChangesNothing) {
    ASSERT_FALSE(validateLoadout(Loadout{suit::SuitType::k_light, k_heavy_suit_set}))
        << "test premise";
    GameServer server(flatFloor(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(armAgent());
    PlayerState const before = *agentById(server, id);
    EXPECT_FALSE(server.setAgentSuit(id, suit::SuitType::k_light, k_heavy_suit_set, 1));
    expectSuitUnchanged(server, id, before);
}

TEST(SetAgentSuitTest, AnEmptyOrArmCurrentSlotIsRejectedAndChangesNothing) {
    std::array<weapon::WeaponType, k_inventory_slot_count> with_railgun = k_heavy_suit_set;
    with_railgun[k_arm_index] = weapon::WeaponType::k_railgun;
    std::array<weapon::WeaponType, k_inventory_slot_count> with_gap = k_heavy_suit_set;
    with_gap[4] = weapon::WeaponType::k_none;
    struct Case {
        std::array<weapon::WeaponType, k_inventory_slot_count> weapons;
        std::uint8_t slot;
    };
    for (Case const& c :
         {Case{with_gap, 4}, Case{with_railgun, static_cast<std::uint8_t>(InventorySlot::k_arm)}}) {
        ASSERT_TRUE(validateLoadout(Loadout{suit::SuitType::k_heavy, c.weapons})) << "premise";
        GameServer server(flatFloor(), Slice{}, 16);
        std::uint64_t const id = server.addAgent(armAgent());
        PlayerState const before = *agentById(server, id);
        EXPECT_FALSE(server.setAgentSuit(id, suit::SuitType::k_heavy, c.weapons, c.slot))
            << +c.slot;
        expectSuitUnchanged(server, id, before);
    }
}

TEST(SetAgentSuitTest, NoBodyIsRejected) {
    GameServer server(flatFloor(), Slice{}, 16);
    EXPECT_FALSE(server.setAgentSuit(999, suit::SuitType::k_heavy, k_heavy_suit_set, 4));
    std::uint64_t const id = server.addAgent(armAgent());
    server.assignSpectator(id);
    EXPECT_FALSE(server.setAgentSuit(id, suit::SuitType::k_heavy, k_heavy_suit_set, 4));
}

TEST(SetAgentSuitTest, AnArmHoldingTheFlagIsRejectedAndChangesNothing) {
    GameServer server(flatFloor(), Slice{}, 16);
    std::uint64_t const id = server.addAgent(armAgent());
    PlayerState carrier = armAgent();
    carrier.spawn.agent_id = id;
    carrier.live.arm.item = ArmItem::k_flag;
    server.resetAgent(id, carrier);
    ASSERT_EQ(agentById(server, id)->live.arm.item, ArmItem::k_flag) << "test setup";
    PlayerState const before = *agentById(server, id);
    EXPECT_FALSE(server.setAgentSuit(id, suit::SuitType::k_heavy, k_heavy_suit_set, 4));
    expectSuitUnchanged(server, id, before);
    EXPECT_EQ(agentById(server, id)->live.arm.item, ArmItem::k_flag);
}

// -- Seeding, flag_return_s, capture scoring ----------------------

TEST(GameServerTest, ConstructedOnAMapWithTwoStandsSeedsTwoHomeFlagsInObjectiveOrder) {
    GameMap map = makeFlatMap();
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 100.0, 0.0, 0.0});
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 200.0, 0.0, 0.0});

    GameServer server(map, Slice{}, 16);
    ASSERT_EQ(server.state().flags.size(), 2u);
    EXPECT_EQ(server.state().flags[0].spawn.team_id, 1);
    EXPECT_EQ(server.state().flags[1].spawn.team_id, 2);
    EXPECT_EQ(server.state().flags[0].live.phase, FlagPhase::k_home);
}

// The pre-composed-world constructor keeps a NON-empty flags vector exactly as given, rather
// than re-deriving it from the map's own objectives.
TEST(GameServerTest, PreComposedWorldWithNonEmptyFlagsIsKeptAsGiven) {
    GameMap map = makeFlatMap();
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 100.0, 0.0, 0.0});

    WorldState initial;
    initial.rules.slice = Slice{};
    FlagState custom;
    custom.spawn.team_id = 2;  // deliberately not what the map's own objective would seed (team 1)
    initial.flags = {custom};

    GameServer server(map, initial, 16);
    ASSERT_EQ(server.state().flags.size(), 1u);
    EXPECT_EQ(server.state().flags[0].spawn.team_id, 2);
}

TEST(GameServerTest, SetModeRulesAppliesFlagReturnSToWorldFlagReturnNs) {
    GameServer server(makeFlatMap(), Slice{}, 16);
    ModeRules rules;
    rules.flag_return_s = 7;
    server.setModeRules(rules);
    EXPECT_EQ(toNanos(server.state().rules.flag_return_ns), 7'000'000'000);
}

// Drives an agent onto the enemy stand (grabbing that team's flag), then onto its own (capturing
// it): under ScoringKind::k_captures the capturer's own team is credited.
TEST(GameServerTest, CaptureEventBanksAScoreUnderScoringKindCaptures) {
    GameMap map = makeFlatMap();
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 0.0, 0.0, 0.0});
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 20000.0, 0.0, 0.0});

    GameServer server(map, Slice{}, 64);
    ModeRules rules;
    rules.kind = ModeKind::k_ctf;
    rules.team_count = 2;
    rules.scoring = ScoringKind::k_captures;
    rules.warmup_s = 600;  // the flag play stays in warmup: going live sends flags home
    server.setModeRules(rules);

    std::uint64_t const id = server.addAgent(makeAgent(0.0, 0.0));  // exactly on team 1's stand
    ASSERT_TRUE(server.assignTeam(id, 2));                          // an enemy of team 1's flag

    server.tick();  // grabs team 1's flag
    ASSERT_TRUE(flagIndexHeldBy(server.state().flags, id).has_value())
        << "test setup: the agent must actually grab the flag first";

    PlayerState carrying = server.state().agents[0];
    carrying.live.body.position =
        Vec3Point<ExactLength>{20000 * mm, 0 * mm, 0 * mm};  // to its own stand
    server.resetAgent(id, carrying);
    server.tick();  // captures

    ASSERT_EQ(server.events().flags.size(), 1u)
        << "test setup: the capture itself must fire exactly one FlagEvent";
    ASSERT_EQ(server.events().flags[0].kind, FlagEventKind::k_captured);
    ASSERT_EQ(server.events().flags[0].agent_team, 2)
        << "test setup: team 2 must be the credited (capturing) team";
    EXPECT_EQ(server.teamScores()[2], 1);
}

// The identical sequence under ScoringKind::k_kills (team roam) never touches the score table --
// only k_captures banks a FlagEvent::k_captured.
TEST(GameServerTest, CaptureEventUnderScoringKindKillsLeavesScoresUnchanged) {
    GameMap map = makeFlatMap();
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 0.0, 0.0, 0.0});
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 20000.0, 0.0, 0.0});

    GameServer server(map, Slice{}, 64);
    ModeRules rules;
    rules.kind = ModeKind::k_roam;
    rules.team_count = 2;
    rules.scoring = ScoringKind::k_kills;
    rules.warmup_s = 600;  // the flag play stays in warmup: going live sends flags home
    server.setModeRules(rules);

    std::uint64_t const id = server.addAgent(makeAgent(0.0, 0.0));
    ASSERT_TRUE(server.assignTeam(id, 2));

    server.tick();
    ASSERT_TRUE(flagIndexHeldBy(server.state().flags, id).has_value())
        << "test setup: the agent must actually grab the flag first";

    PlayerState carrying = server.state().agents[0];
    carrying.live.body.position = Vec3Point<ExactLength>{20000 * mm, 0 * mm, 0 * mm};
    server.resetAgent(id, carrying);
    server.tick();

    for (std::int64_t const score : server.teamScores()) EXPECT_EQ(score, 0);
}

// -- GameServer::resetWorld ------------------------------

// After a kill (stats) and a capture (team score) on the OLD map, resetWorld onto a fresh map +
// world must clear the match's own accumulated state while keeping the roster (team assignment)
// and chat, and must seed the new map's own flag stands (not the old map's).
TEST(GameServerTest, ResetWorldClearsStatsAndScoresButKeepsRosterAndChatAndReseedsFromTheNewMap) {
    GameMap map = makeFlatMap();
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 0.0, 0.0, 0.0});
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 20000.0, 0.0, 0.0});

    WorldState initial;
    initial.rules.slice = Slice{};
    PlayerState victim = makeAgent(0.0, 0.0, 2);
    victim.live.vitals.armor = 1;
    victim.live.vitals.shield = 0;
    PlayerState attacker = makeAgent(50000.0, 0.0, 7);
    initial.agents = {victim, attacker};
    // Owned by 7, overlapping the victim: a kill, for stats().
    ProjectileState killing_round;
    killing_round.spawn.owner = 7;
    killing_round.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    killing_round.live.position = Vec3Point<ExactLength>{-2500 * mm, 0 * mm, 100 * mm};
    killing_round.live.prev_position = killing_round.live.position;
    killing_round.live.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    initial.projectiles = {killing_round};

    GameServer server(map, initial, 64);
    ModeRules rules;
    rules.kind = ModeKind::k_ctf;
    rules.team_count = 2;
    rules.scoring = ScoringKind::k_captures;
    server.setModeRules(rules);
    // First assignment: survives (the attacker's own body).
    ASSERT_TRUE(server.assignTeam(7, 2));

    // The kill lands after go-live; victim pruned.
    for (int t = 0; t < 12; ++t) server.tick();
    ASSERT_GT(server.stats().count(7), 0u);
    ASSERT_GE(server.stats().at(7).kills, 1);
    ASSERT_EQ(server.state().agents.size(), 1u) << "test setup: only the attacker survives";

    // 7 (team 2) grabs team 1's flag, then carries it home to capture.
    PlayerState grabbing = server.state().agents[0];
    grabbing.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    server.resetAgent(7, grabbing);
    server.tick();
    ASSERT_TRUE(flagIndexHeldBy(server.state().flags, 7).has_value())
        << "test setup: 7 must actually grab the flag first";

    PlayerState carrying = server.state().agents[0];
    carrying.live.body.position = Vec3Point<ExactLength>{20000 * mm, 0 * mm, 0 * mm};
    server.resetAgent(7, carrying);
    server.tick();
    ASSERT_GT(server.teamScores()[2], 0) << "test setup: the capture must bank a score";

    ChatLine const posted = server.postChat(7, ChatScope::k_all, "gg").value();
    std::size_t const chat_size_before = server.recentChat().size();
    std::uint8_t const team_before = server.teamOf(7);

    // A different map: only ONE stand, for team 1 -- distinct from the old two-stand map, so a
    // reseed from it is distinguishable from merely keeping the old flags.
    GameMap new_map = makeFlatMap();
    new_map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 5000.0, 0.0, 0.0});

    WorldState fresh;
    fresh.agents = {makeAgent(1000.0, 1000.0, 42)};
    server.resetWorld(new_map, fresh);

    EXPECT_TRUE(server.stats().empty());
    for (std::int64_t const score : server.teamScores()) EXPECT_EQ(score, 0);
    EXPECT_EQ(server.teamOf(7), team_before) << "team assignment must survive a map change";
    ASSERT_EQ(server.recentChat().size(), chat_size_before) << "chat must survive a map change";
    EXPECT_EQ(server.recentChat().back().text, posted.text);
    ASSERT_EQ(server.state().agents.size(), fresh.agents.size());
    EXPECT_EQ(server.state().agents[0].spawn.agent_id, fresh.agents[0].spawn.agent_id);
    ASSERT_EQ(server.state().flags.size(), 1u) << "seeded from the NEW map's single stand";
    EXPECT_EQ(server.state().flags[0].spawn.team_id, 1);
    EXPECT_EQ(server.state().flags[0].live.phase, FlagPhase::k_home);
    EXPECT_EQ(server.match().phase, MatchPhase::k_warmup)
        << "setModeRules restarts a non-roam mode at warmup";
}

// -- Flag match events + capture/return stats -----------------

// A grab alone (before any capture) already produces one k_flag_taken match event naming the
// grabber and the flag's own (not the grabber's) team.
TEST(GameServerTest, GrabProducesAFlagTakenMatchEvent) {
    GameMap map = makeFlatMap();
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 0.0, 0.0, 0.0});
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 20000.0, 0.0, 0.0});

    GameServer server(map, Slice{}, 64);
    ModeRules rules;
    rules.kind = ModeKind::k_ctf;
    rules.team_count = 2;
    rules.scoring = ScoringKind::k_captures;
    rules.warmup_s = 600;  // the flag play stays in warmup: going live sends flags home
    server.setModeRules(rules);

    std::uint64_t const id = server.addAgent(makeAgent(0.0, 0.0));  // exactly on team 1's stand
    ASSERT_TRUE(server.assignTeam(id, 2));                          // an enemy of team 1's flag

    server.tick();  // grabs team 1's flag
    ASSERT_TRUE(flagIndexHeldBy(server.state().flags, id).has_value())
        << "test setup: the agent must actually grab the flag first";

    // Index 0 is this tick's own k_team_joined (drained from the assignTeam call above); the
    // grab's k_flag_taken follows it.
    ASSERT_EQ(server.matchEvents().size(), 2u)
        << "test setup: the grab itself must fire exactly one match event this tick";
    EXPECT_EQ(server.matchEvents()[1].kind, MatchEventKind::k_flag_taken);
    EXPECT_EQ(server.matchEvents()[1].subject_agent, id);
    EXPECT_EQ(server.matchEvents()[1].winner_team, 1) << "the FLAG's own team, not the grabber's";
}

// The grab's k_flag_taken event carries the grabber's OWN speed that
// tick, mm/s, as `value` -- compared against the agent's actual post-tick velocity magnitude
// (the same state a caller would read), not a hand-computed physics-dependent number.
TEST(GameServerTest, GrabRecordsTheGrabbersSpeedAsTheFlagTakenEventsValue) {
    GameMap map = makeFlatMap();
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 0.0, 0.0, 0.0});
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 20000.0, 0.0, 0.0});

    GameServer server(map, Slice{}, 64);
    ModeRules rules;
    rules.kind = ModeKind::k_ctf;
    rules.team_count = 2;
    rules.scoring = ScoringKind::k_captures;
    rules.warmup_s = 600;  // the flag play stays in warmup: going live sends flags home
    server.setModeRules(rules);

    PlayerState grabber = makeAgent(0.0, 0.0);  // exactly on team 1's stand
    grabber.live.body.velocity = Vec3<ExactSpeed>{3000 * mm / s, 0 * mm / s, 4000 * mm / s};
    std::uint64_t const id = server.addAgent(grabber);
    ASSERT_TRUE(server.assignTeam(id, 2));  // an enemy of team 1's flag

    server.tick();  // grabs team 1's flag
    ASSERT_TRUE(flagIndexHeldBy(server.state().flags, id).has_value())
        << "test setup: the agent must actually grab the flag first";

    MatchEventData const* grab_event = nullptr;
    for (MatchEventData const& e : server.matchEvents()) {
        if (e.kind == MatchEventKind::k_flag_taken) grab_event = &e;
    }
    ASSERT_NE(grab_event, nullptr);

    PlayerState const* moved = nullptr;
    for (PlayerState const& a : server.state().agents) {
        if (a.spawn.agent_id == id) moved = &a;
    }
    ASSERT_NE(moved, nullptr) << "test setup: the grabber must still have a body this tick";
    double const vx = static_cast<double>(moved->live.body.velocity.x.numerical_value_in(mm / s));
    double const vy = static_cast<double>(moved->live.body.velocity.y.numerical_value_in(mm / s));
    double const vz = static_cast<double>(moved->live.body.velocity.z.numerical_value_in(mm / s));
    double const speed_mm_s = std::sqrt(vx * vx + vy * vy + vz * vz);
    EXPECT_GT(grab_event->value, 0) << "the grabber was moving when it grabbed the flag";
    EXPECT_NEAR(static_cast<double>(grab_event->value), speed_mm_s, 1.0);
}

// Smoke: the host's ego (agent 0) grabs the enemy flag from its stand, throws it and picks it up
// from the ground; every step is announced with subject 0 and the detail naming its origin.
TEST(GameServerTest, TheEgosGrabThrowAndPickupAreAnnouncedWithTheirOrigins) {
    GameMap map = makeFlatMap();
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 0.0, 0.0, 0.0});
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 20000.0, 0.0, 0.0});
    WorldState initial;
    initial.rules.slice = Slice{};
    PlayerState ego = makeAgent(20000.0, 0.0);  // on team 2's stand
    ego.spawn.agent_id = 0;
    ego.spawn.team_id = 1;
    PlayerState enemy = makeAgent(0.0, 10000.0);  // far from both stands
    enemy.spawn.agent_id = 1;
    enemy.spawn.team_id = 2;
    initial.agents = {ego, enemy};

    GameServer server(map, initial, 64);
    ModeRules rules;
    rules.kind = ModeKind::k_ctf;
    rules.team_count = 2;
    rules.scoring = ScoringKind::k_captures;
    rules.warmup_s = 600;  // the flag play stays in warmup: going live sends flags home
    server.setModeRules(rules);

    std::vector<MatchEventData> seen;
    auto const tick = [&] {
        server.tick();
        for (MatchEventData const& e : server.matchEvents()) {
            if (e.kind == MatchEventKind::k_flag_taken || e.kind == MatchEventKind::k_flag_dropped)
                seen.push_back(e);
        }
    };

    tick();  // grabs team 2's flag from its stand
    ASSERT_TRUE(flagIndexHeldBy(server.state().flags, 0).has_value())
        << "test setup: the ego must grab the flag";
    ASSERT_EQ(seen.size(), 1u);
    EXPECT_EQ(seen[0].kind, MatchEventKind::k_flag_taken);
    EXPECT_EQ(seen[0].subject_agent, 0u);
    EXPECT_EQ(seen[0].detail, 0) << "from the stand";

    PlayerInputState in;
    in.controls.aim_target = Vec3Point<ExactLength>{exactLengthFromMm(15000), 0 * mm, 0 * mm};
    in.intents.throw_held = true;
    server.setInput(0, in);
    for (int t = 0; t < 60; ++t) tick();
    in.intents.throw_held = false;
    server.setInput(0, in);
    for (int t = 0; t < 200 && server.state().flags[1].live.phase != FlagPhase::k_dropped; ++t) {
        tick();
    }
    ASSERT_EQ(server.state().flags[1].live.phase, FlagPhase::k_dropped)
        << "test setup: the thrown flag must land";
    ASSERT_EQ(seen.size(), 2u);
    EXPECT_EQ(seen[1].kind, MatchEventKind::k_flag_dropped);
    EXPECT_EQ(seen[1].subject_agent, 0u);
    EXPECT_EQ(seen[1].detail, 1) << "thrown";

    PlayerState at_flag = *agentById(server, 0);
    at_flag.live.body.position = server.state().flags[1].live.position;
    at_flag.live.body.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, 0 * mm / s};
    server.resetAgent(0, at_flag);
    server.setInput(0, PlayerInputState{});
    tick();  // picks it up from the ground
    ASSERT_EQ(seen.size(), 3u);
    EXPECT_EQ(seen[2].kind, MatchEventKind::k_flag_taken);
    EXPECT_EQ(seen[2].subject_agent, 0u);
    EXPECT_EQ(seen[2].detail, 1) << "from the ground";
}

// Smoke: an agent throws the enemy flag and a teammate catches it in the air; the catch's
// k_flag_taken is detail 2 and carries the pass length, thrower at the throw to the catcher.
TEST(GameServerTest, AnAirCatchOfATeammatesThrowCarriesThePassDistance) {
    GameMap map = makeFlatMap();
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 0.0, 0.0, 0.0});
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 20000.0, 0.0, 0.0});
    WorldState initial;
    initial.rules.slice = Slice{};
    PlayerState thrower = makeAgent(20000.0, 0.0);  // on team 2's stand
    thrower.spawn.agent_id = 1;
    thrower.spawn.team_id = 1;
    PlayerState catcher = makeAgent(0.0, 10000.0);  // far from both stands
    catcher.spawn.agent_id = 2;
    catcher.spawn.team_id = 1;
    initial.agents = {thrower, catcher};

    GameServer server(map, initial, 64);
    ModeRules rules;
    rules.kind = ModeKind::k_ctf;
    rules.team_count = 2;
    rules.scoring = ScoringKind::k_captures;
    rules.warmup_s = 600;  // the flag play stays in warmup: going live sends flags home
    server.setModeRules(rules);

    server.tick();  // grabs team 2's flag from its stand
    ASSERT_TRUE(flagIndexHeldBy(server.state().flags, 1).has_value())
        << "test setup: the thrower must grab the flag";

    PlayerInputState in;
    in.controls.aim_target =
        Vec3Point<ExactLength>{exactLengthFromMm(15000), 0 * mm, exactLengthFromMm(3000)};
    in.intents.throw_held = true;
    server.setInput(1, in);
    for (int t = 0; t < 60; ++t) server.tick();
    in.intents.throw_held = false;
    server.setInput(1, in);
    std::optional<Vec3Point<ExactLength>> thrown_from;
    for (int t = 0; t < 200 && !thrown_from; ++t) {
        // The thrower's position in the world before the step that throws (the header's `before`).
        Vec3Point<ExactLength> const before_step = agentById(server, 1)->live.body.position;
        server.tick();
        for (MatchEventData const& e : server.matchEvents()) {
            if (e.kind == MatchEventKind::k_flag_dropped && e.detail == 1) {
                thrown_from = before_step;
            }
        }
    }
    ASSERT_TRUE(thrown_from.has_value()) << "test setup: the flag must be thrown";
    for (int t = 0; t < 5; ++t) server.tick();  // let it fly clear of the thrower
    ASSERT_EQ(server.state().flags[1].live.phase, FlagPhase::k_flying)
        << "test setup: the flag must still be in the air";

    PlayerState in_the_path = *agentById(server, 2);
    in_the_path.live.body.position = server.state().flags[1].live.position;
    in_the_path.live.body.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, 0 * mm / s};
    server.resetAgent(2, in_the_path);
    server.tick();  // catches it in the air

    std::vector<MatchEventData> taken;
    for (MatchEventData const& e : server.matchEvents()) {
        if (e.kind == MatchEventKind::k_flag_taken) taken.push_back(e);
    }
    ASSERT_EQ(taken.size(), 1u);
    EXPECT_EQ(taken[0].subject_agent, 2u);
    EXPECT_EQ(taken[0].detail, 2) << "caught in the air";
    Vec3Point<ExactLength> const caught_at = agentById(server, 2)->live.body.position;
    double const dx = (caught_at.x - thrown_from->x).numerical_value_in(mm);
    double const dy = (caught_at.y - thrown_from->y).numerical_value_in(mm);
    double const dz = (caught_at.z - thrown_from->z).numerical_value_in(mm);
    EXPECT_NEAR(taken[0].distance_mm, std::sqrt(dx * dx + dy * dy + dz * dz), 1.0);
    EXPECT_GT(taken[0].distance_mm, 0);
}

// The capture itself produces a k_flag_captured match event AND credits the capturer's own
// stats row with one capture (server/game_server.hpp's PlayerStats doc).
TEST(GameServerTest, CaptureProducesAFlagCapturedMatchEventAndCreditsTheCapturersStats) {
    GameMap map = makeFlatMap();
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 0.0, 0.0, 0.0});
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 20000.0, 0.0, 0.0});

    GameServer server(map, Slice{}, 64);
    ModeRules rules;
    rules.kind = ModeKind::k_ctf;
    rules.team_count = 2;
    rules.scoring = ScoringKind::k_captures;
    rules.warmup_s = 600;  // the flag play stays in warmup: going live sends flags home
    server.setModeRules(rules);

    std::uint64_t const id = server.addAgent(makeAgent(0.0, 0.0));
    ASSERT_TRUE(server.assignTeam(id, 2));

    server.tick();  // grabs team 1's flag
    ASSERT_TRUE(flagIndexHeldBy(server.state().flags, id).has_value())
        << "test setup: the agent must actually grab the flag first";

    PlayerState carrying = server.state().agents[0];
    carrying.live.body.position =
        Vec3Point<ExactLength>{20000 * mm, 0 * mm, 0 * mm};  // to its own stand
    server.resetAgent(id, carrying);
    server.tick();  // captures

    ASSERT_EQ(server.matchEvents().size(), 1u)
        << "test setup: the capture itself must fire exactly one match event this tick";
    EXPECT_EQ(server.matchEvents()[0].kind, MatchEventKind::k_flag_captured);
    EXPECT_EQ(server.matchEvents()[0].subject_agent, id);
    EXPECT_EQ(server.matchEvents()[0].winner_team, 1);

    auto const stats_it = server.stats().find(id);
    ASSERT_NE(stats_it, server.stats().end());
    EXPECT_EQ(stats_it->second.captures, 1);
}

// A same-team agent touching its own off-stand (k_dropped) flag returns it: one k_flag_returned
// match event naming the returner, and a credited return in that agent's own stats.
TEST(GameServerTest, TouchReturnProducesAFlagReturnedMatchEventAndCreditsTheReturnersStats) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.rules.slice = Slice{};
    FlagState flag;
    flag.spawn.team_id = 1;
    flag.live.phase = FlagPhase::k_dropped;
    flag.spawn.stand = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    flag.live.position = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 0 * mm};  // off its own stand
    flag.live.return_remaining_ns = 30'000'000'000 * ns;  // plenty left: not a timeout
    initial.flags = {flag};
    initial.rules.flag_return_ns = 30'000'000'000 * ns;

    GameServer server(map, initial, 16);
    ModeRules rules;
    rules.kind = ModeKind::k_ctf;
    rules.team_count = 2;
    rules.warmup_s = 600;  // the flag play stays in warmup: going live sends flags home
    server.setModeRules(rules);
    std::uint64_t const id = server.addAgent(makeAgent(5000.0, 0.0));  // exactly on the flag
    ASSERT_TRUE(server.assignTeam(id, 1));  // the flag's OWN team: touch returns it, doesn't grab

    server.tick();

    ASSERT_EQ(server.state().flags.size(), 1u);
    EXPECT_EQ(server.state().flags[0].live.phase, FlagPhase::k_home)
        << "test setup: the touch must actually return the flag";

    // Index 0 is this tick's own k_team_joined (drained from the assignTeam call above); the
    // touch-return's k_flag_returned follows it.
    ASSERT_EQ(server.matchEvents().size(), 2u)
        << "test setup: the touch-return itself must fire exactly one match event this tick";
    EXPECT_EQ(server.matchEvents()[1].kind, MatchEventKind::k_flag_returned);
    EXPECT_EQ(server.matchEvents()[1].subject_agent, id);
    EXPECT_EQ(server.matchEvents()[1].winner_team, 1);

    auto const stats_it = server.stats().find(id);
    ASSERT_NE(stats_it, server.stats().end());
    EXPECT_EQ(stats_it->second.returns, 1);
}

// A flag whose return_remaining_ns decays to 0 with nobody touching it returns home on its own:
// one k_flag_returned event with subject 0 (PlayerStats' own doc: "a timed return credits
// nobody").
TEST(GameServerTest, TimedReturnProducesAFlagReturnedMatchEventWithNoSubjectAndCreditsNobody) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.rules.slice = Slice{};
    FlagState flag;
    flag.spawn.team_id = 1;
    flag.live.phase = FlagPhase::k_dropped;
    flag.spawn.stand = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    flag.live.position = Vec3Point<ExactLength>{50000 * mm, 0 * mm, 0 * mm};  // far from anyone
    flag.live.return_remaining_ns = k_test_tick_ns * ns;  // exactly one tick's dt left
    initial.flags = {flag};
    initial.rules.flag_return_ns = 30'000'000'000 * ns;

    GameServer server(map, initial, 16);  // no agents at all -- nobody can touch it
    ModeRules rules;
    rules.kind = ModeKind::k_ctf;
    rules.team_count = 2;
    server.setModeRules(rules);
    server.tick();

    ASSERT_EQ(server.state().flags.size(), 1u);
    EXPECT_EQ(server.state().flags[0].live.phase, FlagPhase::k_home)
        << "test setup: return_remaining_ns must actually reach 0 this tick";

    ASSERT_EQ(server.matchEvents().size(), 1u)
        << "test setup: the timed return itself must fire exactly one match event this tick";
    EXPECT_EQ(server.matchEvents()[0].kind, MatchEventKind::k_flag_returned);
    EXPECT_EQ(server.matchEvents()[0].subject_agent, 0u);
    EXPECT_TRUE(server.stats().empty()) << "a timed return must credit nobody";
}

// The flag match-event stream is unconditional on scoring mode: tdm (kills scoring, no flag
// scoring at all; team roam, which keeps the team flags) still announces a grab, and the score
// table stays untouched by it.
TEST(GameServerTest, GrabFiresAFlagTakenEventInTeamRoamWithoutTouchingScores) {
    GameMap map = makeFlatMap();
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 0.0, 0.0, 0.0});
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 20000.0, 0.0, 0.0});

    GameServer server(map, Slice{}, 64);
    ModeRules rules;
    rules.kind = ModeKind::k_roam;
    rules.team_count = 2;
    rules.scoring = ScoringKind::k_kills;
    rules.warmup_s = 600;  // the flag play stays in warmup: going live sends flags home
    server.setModeRules(rules);

    std::uint64_t const id = server.addAgent(makeAgent(0.0, 0.0));  // exactly on team 1's stand
    ASSERT_TRUE(server.assignTeam(id, 2));                          // an enemy of team 1's flag

    server.tick();  // grabs team 1's flag
    ASSERT_TRUE(flagIndexHeldBy(server.state().flags, id).has_value())
        << "test setup: the agent must actually grab the flag first";

    // Index 0 is this tick's own k_team_joined (drained from the assignTeam call above); the
    // grab's k_flag_taken follows it.
    ASSERT_EQ(server.matchEvents().size(), 2u)
        << "test setup: the grab itself must fire exactly one match event this tick";
    EXPECT_EQ(server.matchEvents()[1].kind, MatchEventKind::k_flag_taken);
    EXPECT_EQ(server.matchEvents()[1].subject_agent, id);
    for (std::int64_t const score : server.teamScores()) EXPECT_EQ(score, 0);
}

// A carrier's death drops the flag (physics/flag_step.cpp's advanceFlags,
// the holder->vitals.armor <= 0 branch); the server maps that FlagEvent into a k_flag_dropped match
// event, detail 0 (dropped, not thrown), naming the agent the flag left.
TEST(GameServerTest, CarrierDeathDropsTheFlagAndFiresAFlagDroppedMatchEventWithDetailZero) {
    GameMap map = makeFlatMap();
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 0.0, 0.0, 0.0});
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 20000.0, 0.0, 0.0});

    GameServer server(map, Slice{}, 64);
    ModeRules rules;
    rules.kind = ModeKind::k_ctf;
    rules.team_count = 2;
    rules.scoring = ScoringKind::k_captures;
    rules.warmup_s = 600;  // the flag play stays in warmup: going live sends flags home
    server.setModeRules(rules);

    std::uint64_t const id = server.addAgent(makeAgent(0.0, 0.0));  // exactly on team 1's stand
    ASSERT_TRUE(server.assignTeam(id, 2));                          // an enemy of team 1's flag

    server.tick();  // grabs team 1's flag
    ASSERT_TRUE(flagIndexHeldBy(server.state().flags, id).has_value())
        << "test setup: the agent must actually grab the flag first";

    PlayerState dying = server.state().agents[0];
    dying.live.vitals.armor = 0;
    server.resetAgent(id, dying);
    server.tick();  // advanceFlags sees a dead holder and drops the flag

    ASSERT_FALSE(flagIndexHeldBy(server.state().flags, id).has_value())
        << "test setup: the flag must actually leave the dead carrier this tick";

    MatchEventData const* dropped = nullptr;
    for (MatchEventData const& e : server.matchEvents()) {
        if (e.kind == MatchEventKind::k_flag_dropped) dropped = &e;
    }
    ASSERT_NE(dropped, nullptr);
    EXPECT_EQ(dropped->subject_agent, id);
    EXPECT_EQ(dropped->winner_team, 1) << "the FLAG's own team, not the dropper's";
    EXPECT_EQ(dropped->detail, 0);
}

// A voluntary throw (launchFlag, physics/flag_step.cpp) also produces a k_flag_dropped match
// event, this time with detail 1 -- driving the same arm charge-then-swing timing
// physics_world_test.cc's StepArmIntegrationTest exercises for a grenade, since a flag's own
// spin-up/swing durations are identical (armSpinupNs/armFireCooldownNs, weapon.hpp).
TEST(GameServerTest, ThrowingTheFlagFiresAFlagDroppedMatchEventWithDetailOne) {
    GameMap map = makeFlatMap();
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 0.0, 0.0, 0.0});
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 20000.0, 0.0, 0.0});

    GameServer server(map, Slice{}, 256);
    ModeRules rules;
    rules.kind = ModeKind::k_ctf;
    rules.team_count = 2;
    rules.scoring = ScoringKind::k_captures;
    rules.warmup_s = 600;  // the flag play stays in warmup: going live sends flags home
    server.setModeRules(rules);

    std::uint64_t const id = server.addAgent(makeAgent(0.0, 0.0));  // exactly on team 1's stand
    ASSERT_TRUE(server.assignTeam(id, 2));                          // an enemy of team 1's flag

    server.tick();  // grabs team 1's flag
    ASSERT_TRUE(flagIndexHeldBy(server.state().flags, id).has_value())
        << "test setup: the agent must actually grab the flag first";

    PlayerInputState throw_input;
    throw_input.intents.throw_held = true;
    server.setInput(id, throw_input);

    std::int64_t const spinup_ticks =
        (k_arm_spinup_ns.numerical_value_in(ns) + k_physics_tick_ns - 1) / k_physics_tick_ns;
    for (std::int64_t t = 0; t < spinup_ticks + 5; ++t) server.tick();  // hold well past spin-up

    throw_input.intents.throw_held = false;
    server.setInput(id, throw_input);
    server.tick();  // the release/commit tick: cooldown starts, the swing has not ended yet

    std::int64_t const swing_ticks =
        (k_arm_throw_swing_ns.numerical_value_in(ns) + k_physics_tick_ns - 1) / k_physics_tick_ns;
    for (std::int64_t t = 1; t < swing_ticks; ++t) server.tick();
    server.tick();  // the swing's own end: launchFlag runs this tick

    ASSERT_FALSE(flagIndexHeldBy(server.state().flags, id).has_value())
        << "test setup: the throw must actually release the flag this tick";

    MatchEventData const* dropped = nullptr;
    for (MatchEventData const& e : server.matchEvents()) {
        if (e.kind == MatchEventKind::k_flag_dropped) dropped = &e;
    }
    ASSERT_NE(dropped, nullptr);
    EXPECT_EQ(dropped->subject_agent, id);
    EXPECT_EQ(dropped->winner_team, 1);
    EXPECT_EQ(dropped->detail, 1);
}

// A shock-payload grenade's direct hit on a live carrier forces the flag
// loose (physics/flag_step.hpp's applyForcedFlagDrops) even though the hit is zero-energy
// (projectile and carrier both at rest) and so never kills the carrier --
// game/match_event.hpp's own doc names this as one of the three causes a k_flag_dropped event
// fires for ("death, forced drop or throw"). physics/flag_step_test.cc already covers
// applyForcedFlagDrops itself from hand-built events; this drives it end to end through a real
// hit so a FORCED drop (as opposed to the death drop and the throw already covered above) is
// proven to reach GameServer's own match-event stream too.
TEST(GameServerTest, ShockForcedFlagDropFiresAFlagDroppedMatchEventWhileTheCarrierSurvives) {
    WorldState initial;
    initial.rules.slice = Slice{};
    PlayerState carrier = makeAgent(0.0, 0.0);
    carrier.spawn.agent_id = 3;
    carrier.live.vitals.armor = 1'000'000;  // must outlast whatever this tick's blast deals -- only
                                            // survival, not the exact remainder, is asserted below
    carrier.live.vitals.shield = 0;
    carrier.live.arm.item = ArmItem::k_flag;
    // An arm weapon whose item is NOT k_grenade/k_protector_turret (armCanHandleFlag): the arm
    // the forced drop restores must not itself be grab-eligible, or the carrier (still standing
    // exactly where an "in place" drop lands) would re-grab its own just-dropped flag within this
    // same tick.
    carrier.spawn.arm_weapon = weapon::WeaponType::k_railgun;
    PlayerState shooter = makeAgent(50'000.0, 0.0);  // far away, uninvolved otherwise
    shooter.spawn.agent_id = 7;
    initial.agents = {carrier, shooter};

    FlagState flag;
    flag.spawn.team_id = 1;
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = 3;
    flag.spawn.stand = Vec3Point<ExactLength>{90'000 * mm, 90'000 * mm, 0 * mm};
    flag.live.position = carrier.live.body.position;
    initial.flags = {flag};
    initial.rules.flag_return_ns = 30'000'000'000 * ns;

    ProjectileState shock;  // resting exactly on the carrier: zero relative velocity
    shock.spawn.owner = 7;
    shock.spawn.weapon =
        weapon::WeaponType::k_grenade_impact_shock;  // explodes on first contact, never bounces
    shock.live.position = Vec3Point<ExactLength>{-2000 * mm, 0 * mm, 900 * mm};
    shock.live.prev_position = shock.live.position;
    shock.live.velocity = Vec3<ExactSpeed>{600'000 * mm / s, 0 * mm / s, 0 * mm / s};
    initial.projectiles = {shock};

    GameServer server(makeFlatMap(), initial, 64);
    std::vector<MatchEventData> dropped_events;
    std::vector<FlagEvent> physics_drop_events;
    for (int t = 0; t < 5; ++t) {
        server.tick();
        for (MatchEventData const& e : server.matchEvents()) {
            if (e.kind == MatchEventKind::k_flag_dropped) dropped_events.push_back(e);
        }
        for (FlagEvent const& fe : server.events().flags) {
            if (fe.kind == FlagEventKind::k_dropped) physics_drop_events.push_back(fe);
        }
    }

    PlayerState const* after = nullptr;
    for (PlayerState const& a : server.state().agents) {
        if (a.spawn.agent_id == 3) after = &a;
    }
    ASSERT_NE(after, nullptr) << "test setup: the carrier must survive this hit";
    EXPECT_GT(after->live.vitals.armor, 0);

    ASSERT_FALSE(flagIndexHeldBy(server.state().flags, 3).has_value())
        << "test setup: the shock hit must actually force the flag loose within these ticks";
    ASSERT_EQ(physics_drop_events.size(), 1u)
        << "test setup: the physics layer (WorldStepEvents::flags, physics/flag_step.hpp's "
           "applyForcedFlagDrops) must fire exactly one FlagEventKind::k_dropped for this hit";

    // game/match_event.hpp's own MatchEventData doc: k_flag_dropped's subject is "the agent the
    // flag left (death, forced drop OR THROW)" -- the physics-level FlagEventKind::k_dropped
    // above is confirmed to fire; GameServer must surface the SAME event as a k_flag_dropped
    // match event exactly like it already does for a death drop (CarrierDeathDropsTheFlag...
    // above) and a throw (ThrowingTheFlagFires... above).
    ASSERT_EQ(dropped_events.size(), 1u)
        << "the forced drop's FlagEventKind::k_dropped never reached GameServer::matchEvents() "
           "as a k_flag_dropped MatchEventData, even though the physics layer fired it";
    EXPECT_EQ(dropped_events[0].subject_agent, 3u);
    EXPECT_EQ(dropped_events[0].winner_team, 1u);
    EXPECT_EQ(dropped_events[0].detail, 0);
}

// -- The round hooks (rules/slice_wars.hpp) ---------------
// A minimal 3-slice slice-wars-legal map, built on flatFloor() (9x9 cells, 2000mm apart, so x/y
// each span [-8000, 8000] mm): zones[0]/[1]/[2] are 2500mm-radius circles centered at
// y = -6000/0/6000 mm (x = 0) -- team 1's end, the front, team 2's end -- team 1's flag stand sits
// at zones[0]'s center and team 2's at zones[2]'s, and every zone has one linked spawn zone per
// team: 400mm-radius circles at x = -5000 (team 1) / +5000 (team 2) mm, same y as their own zone
// -- well clear of k_flag_grab_radius_mm (1500mm) from either stand, so an ordinary respawn at an
// end slice never auto-grabs a flag, and clear of the protector turret's own footprint (3000mm
// from the stand toward that same spawn point). Matches rules/slice_wars_test.cc's own fixture
// (kept independent per-file, see BUILD).

GameMap sliceWarsValidMap() {
    GameMap map = flatFloor();
    double const rows_mm[3] = {-6000.0, 0.0, 6000.0};
    for (std::size_t i = 0; i < 3; ++i) {
        MapZone zone;
        zone.kind = MapZoneKind::k_capture;
        zone.footprint.shape = RegionShape::k_circle;
        zone.footprint.center_x_mm = 0.0;
        zone.footprint.center_y_mm = rows_mm[i];
        zone.footprint.radius_mm = 2500.0;
        zone.name = "zone" + std::to_string(i);
        map.zones.push_back(zone);

        SpawnZone team1;
        team1.footprint.shape = RegionShape::k_circle;
        team1.footprint.center_x_mm = -5000.0;
        team1.footprint.center_y_mm = rows_mm[i];
        team1.footprint.radius_mm = 400.0;
        team1.team_id = 1;
        team1.zone_index = static_cast<std::int32_t>(i);
        map.spawn_zones.push_back(team1);

        SpawnZone team2 = team1;
        team2.footprint.center_x_mm = 5000.0;
        team2.team_id = 2;
        map.spawn_zones.push_back(team2);
    }

    MapObjective stand1;
    stand1.kind = ObjectiveKind::k_flag_stand;
    stand1.team_id = 1;
    stand1.x_mm = 0.0;
    stand1.y_mm = rows_mm[0];
    stand1.z_mm = 0.0;
    map.objectives.push_back(stand1);

    MapObjective stand2 = stand1;
    stand2.team_id = 2;
    stand2.y_mm = rows_mm[2];
    map.objectives.push_back(stand2);

    return map;
}

// A spawnable duelist at map (x_mm, y_mm), ground level -- like makeDuelist, but on the row a
// slice-wars zone actually occupies (makeDuelist only ever varies x, y = 0).
PlayerState sliceWarsDuelist(double x_mm, double y_mm) {
    PlayerState p = makeDuelist(x_mm);
    p.live.body.position.y = exactLengthFromMm(std::llround(y_mm));
    p.live.body.prev_position = p.live.body.position;
    return p;
}

// Like tickUntilKilled, generalized to an explicit aim point -- slice wars' duelists move along
// y between rounds, so the fixed (3000, 0, 1500) world point tickUntilKilled aims at would miss
// anywhere but y = 0.
bool sliceWarsTickUntilKilled(GameServer& server, std::uint64_t shooter, std::uint64_t victim,
                              Vec3Point<ExactLength> aim_target, int max_ticks) {
    PlayerInputState in;
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    in.controls.fire_held = true;
    in.controls.aim_target = aim_target;
    for (int t = 0; t < max_ticks; ++t) {
        in.controls.tick = server.state().tick;
        server.setInput(shooter, in);
        server.tick();
        if (!hasAgent(server.state(), victim)) {
            server.setInput(shooter, PlayerInputState{});
            return true;
        }
    }
    server.setInput(shooter, PlayerInputState{});
    return false;
}

// A slice-wars GameServer over `map`: UNCLAMPED (free heading), not the default clamped-to-a-
// line session every plain duel test above uses -- a duelist's own position must move along BOTH
// x (team) and y (the front's own row) across rounds, which a clamped slice would otherwise
// project back onto a single line every tick.
GameServer sliceWarsServer(GameMap map, std::size_t history_capacity) {
    WorldState initial;
    initial.rules.constraint = freeHeading();
    return GameServer(std::move(map), initial, history_capacity);
}

// setModeRules seeds the live owners from sliceWarsZoneOwners on a map whose layout passes
// sliceWarsLayoutError, and falls back to the map's own (here all-neutral) authored owners with
// no front at all otherwise -- and, without a valid layout, the mode runs exactly like duel (the
// winner keeps its body across the round-end intermission).
TEST(GameServerTest, SliceWarsSeedsZoneOwnersFromAValidLayoutOrFallsBackToDuelWithoutOne) {
    {
        GameServer server = sliceWarsServer(sliceWarsValidMap(), 64);
        server.setModeRules(rulesFor(ModeKind::k_slice_wars));
        EXPECT_EQ(server.zoneOwners(), (std::vector<std::uint8_t>{255, 0, 255}));
        ASSERT_TRUE(server.sliceWarsFront().has_value());
        EXPECT_EQ(*server.sliceWarsFront(), 1);
    }
    {
        GameServer server(flatFloor(), Slice{}, 512);  // no zones: fails sliceWarsLayoutError
        ModeRules rules = rulesFor(ModeKind::k_slice_wars);
        rules.warmup_s = 0;
        rules.intermission_s = 0;
        server.setModeRules(rules);
        EXPECT_TRUE(server.zoneOwners().empty());
        EXPECT_FALSE(server.sliceWarsFront().has_value());

        std::uint64_t const a = server.addAgent(makeDuelist(0.0));
        std::uint64_t const b = server.addAgent(makeDuelist(3000.0));
        server.joinQueue(a);
        server.joinQueue(b);
        server.tick();
        server.resetAgent(a, makeDuelist(0.0));
        server.resetAgent(b, makeDuelist(3000.0));
        ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 8));
        ASSERT_TRUE(tickUntilKilled(server, a, b, 400));
        EXPECT_TRUE(hasAgent(server.state(), a))
            << "without a slice-wars layout the winner keeps its body, exactly like duel";
        EXPECT_TRUE(server.zoneOwners().empty());
    }
}

// The round hooks: a kill moves the front toward the winner's enemy (clamped at the edges), BOTH
// duelists lose their bodies at every round end -- winner included -- flags go home and
// deployables clear, and beginRound (re)builds exactly one fresh protector on the defending team
// whenever the round is fought at an end slice.
TEST(GameServerTest, SliceWarsRoundHooksMoveTheFrontAndRebuildTheProtectorEachRound) {
    GameServer server = sliceWarsServer(sliceWarsValidMap(), 2048);
    ModeRules rules = rulesFor(ModeKind::k_slice_wars);
    rules.warmup_s = 0;
    rules.intermission_s = 0;
    server.setModeRules(rules);
    std::uint64_t const a = server.addAgent(sliceWarsDuelist(-5000.0, 0.0));
    std::uint64_t const b = server.addAgent(sliceWarsDuelist(5000.0, 0.0));
    server.joinQueue(a);
    server.joinQueue(b);
    server.tick();  // warmup promotes both
    ASSERT_EQ(server.teamOf(a), 1);
    ASSERT_EQ(server.teamOf(b), 2);
    server.resetAgent(a, sliceWarsDuelist(-5000.0, 0.0));
    server.resetAgent(b, sliceWarsDuelist(5000.0, 0.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 8));
    ASSERT_EQ(server.sliceWarsFront(), std::optional<std::uint8_t>{1});

    // Team 1 kills team 2 in the middle slice.
    ASSERT_TRUE(sliceWarsTickUntilKilled(
        server, a, b, Vec3Point<ExactLength>{5000 * mm, 0 * mm, 1500 * mm}, 400));
    EXPECT_EQ(server.sliceWarsFront(), std::optional<std::uint8_t>{2});
    EXPECT_FALSE(hasAgent(server.state(), a)) << "the winner must lose its body too";
    EXPECT_FALSE(hasAgent(server.state(), b));
    // The round-end reset takes the bodies alone: both duelists stay present with their rows.
    EXPECT_TRUE(server.isPresent(a)) << "the round-end reset must not mark the winner departed";
    EXPECT_TRUE(server.isPresent(b)) << "the round-end reset must not mark the loser departed";
    EXPECT_TRUE(server.stats().contains(a));
    EXPECT_TRUE(server.stats().contains(b));
    for (FlagState const& f : server.state().flags) EXPECT_EQ(f.live.phase, FlagPhase::k_home);
    EXPECT_TRUE(server.state().deployables.empty());
    EXPECT_EQ(server.match().phase, MatchPhase::k_intermission);
    bool round_end_seen = false;
    for (MatchEventData const& e : server.matchEvents()) {
        if (e.kind == MatchEventKind::k_round_end) round_end_seen = true;
    }
    EXPECT_TRUE(round_end_seen);

    // Both respawn at the new front (zones[2], team 2's end): the round goes live and, since team
    // 2 defends there, beginRound adds exactly one fresh protector on team 2.
    server.resetAgent(a, sliceWarsDuelist(-5000.0, 6000.0));
    server.resetAgent(b, sliceWarsDuelist(5000.0, 6000.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 8));
    ASSERT_EQ(server.state().deployables.size(), 1u);
    EXPECT_EQ(server.state().deployables[0].spawn.kind, DeployableKind::k_protector_turret);
    EXPECT_EQ(server.state().deployables[0].spawn.team_id, 2);
    EXPECT_EQ(server.state().deployables[0].spawn.owner, 0u);

    // The attacker (team 1) kills the defender at the LAST slice: a kill in the last slice by
    // the attacker restarts the same slice, and the next round still gets exactly one fresh
    // protector.
    ASSERT_TRUE(sliceWarsTickUntilKilled(
        server, a, b, Vec3Point<ExactLength>{5000 * mm, 6000 * mm, 1500 * mm}, 400));
    EXPECT_EQ(server.sliceWarsFront(), std::optional<std::uint8_t>{2});
    server.resetAgent(a, sliceWarsDuelist(-5000.0, 6000.0));
    server.resetAgent(b, sliceWarsDuelist(5000.0, 6000.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 8));
    ASSERT_EQ(server.state().deployables.size(), 1u);
    EXPECT_EQ(server.state().deployables[0].spawn.kind, DeployableKind::k_protector_turret);
    EXPECT_EQ(server.state().deployables[0].spawn.team_id, 2);
}

// A capture -- the enemy flag carried into your own team's OPEN spawn zone -- ends the match
// immediately regardless of score_limit (0 in this preset): it banks a round of its own (on top
// of the elimination round that pushed the front here), announces k_round_end then k_match_end,
// and the following intermission rotates the ladder and resets the front to its initial slice.
TEST(GameServerTest, SliceWarsCaptureEndsTheMatchAndTheFollowingIntermissionResetsTheFront) {
    GameServer server = sliceWarsServer(sliceWarsValidMap(), 2048);
    ModeRules rules = rulesFor(ModeKind::k_slice_wars);
    rules.warmup_s = 0;
    rules.intermission_s = 0;
    server.setModeRules(rules);
    std::uint64_t const a = server.addAgent(sliceWarsDuelist(-5000.0, 0.0));
    std::uint64_t const b = server.addAgent(sliceWarsDuelist(5000.0, 0.0));
    server.joinQueue(a);
    server.joinQueue(b);
    server.tick();
    ASSERT_EQ(server.teamOf(a), 1);
    ASSERT_EQ(server.teamOf(b), 2);
    server.resetAgent(a, sliceWarsDuelist(-5000.0, 0.0));
    server.resetAgent(b, sliceWarsDuelist(5000.0, 0.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 8));

    // Push the front to the last slice (team 2's end) with an ordinary kill -- one round banked.
    ASSERT_TRUE(sliceWarsTickUntilKilled(
        server, a, b, Vec3Point<ExactLength>{5000 * mm, 0 * mm, 1500 * mm}, 400));
    ASSERT_EQ(server.sliceWarsFront(), std::optional<std::uint8_t>{2});
    ASSERT_EQ(server.teamScores()[1], 1) << "test setup: exactly one round banked so far";
    server.resetAgent(a, sliceWarsDuelist(-5000.0, 6000.0));
    server.resetAgent(b, sliceWarsDuelist(5000.0, 6000.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 8));

    // Team 1's duelist walks onto team 2's flag stand (0, 6000, 0) and grabs it -- the ordinary
    // flag-touch rule (physics/flag_step.hpp), unrelated to slice wars.
    PlayerState const* attacker = findAgent(server.state(), a);
    ASSERT_NE(attacker, nullptr);
    PlayerState near_stand = *attacker;
    near_stand.live.body.position = Vec3Point<ExactLength>{0 * mm, 6000 * mm, 0 * mm};
    near_stand.live.body.prev_position = near_stand.live.body.position;
    server.resetAgent(a, near_stand);
    server.tick();
    ASSERT_TRUE(flagIndexHeldBy(server.state().flags, a).has_value())
        << "test setup: the attacker must actually grab team 2's flag first";

    // Carry it into team 1's own OPEN spawn zone of the last slice.
    attacker = findAgent(server.state(), a);
    ASSERT_NE(attacker, nullptr);
    PlayerState carrying = *attacker;
    carrying.live.body.position = Vec3Point<ExactLength>{-5000 * mm, 6000 * mm, 0 * mm};
    carrying.live.body.prev_position = carrying.live.body.position;
    server.resetAgent(a, carrying);
    server.tick();

    bool round_end_seen = false;
    bool match_end_seen = false;
    for (MatchEventData const& e : server.matchEvents()) {
        if (e.kind == MatchEventKind::k_round_end) {
            round_end_seen = true;
            EXPECT_EQ(e.winner_team, 1);
        }
        if (e.kind == MatchEventKind::k_match_end) {
            match_end_seen = true;
            EXPECT_EQ(e.winner_team, 1);
        }
    }
    EXPECT_TRUE(round_end_seen);
    EXPECT_TRUE(match_end_seen);
    EXPECT_EQ(server.teamScores()[1], 2)
        << "the capture banks its own round on top of the earlier elimination round";

    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_warmup, 8))
        << "the match-end intermission must rotate to warmup, exactly like duel's own match end";
    ASSERT_TRUE(server.sliceWarsFront().has_value());
    EXPECT_EQ(*server.sliceWarsFront(), 1) << "the front must reset to its initial slice";
}

// A draw (the round's time limit elapsing with nobody eliminated) must not move the front.
TEST(GameServerTest, SliceWarsDrawFromATimedOutRoundLeavesTheFrontUnchanged) {
    GameServer server = sliceWarsServer(sliceWarsValidMap(), 1024);
    ModeRules rules = rulesFor(ModeKind::k_slice_wars);
    rules.warmup_s = 0;
    rules.intermission_s = 0;
    rules.time_limit_s = 1;  // 100 ticks, no kill needed
    server.setModeRules(rules);
    std::uint64_t const a = server.addAgent(sliceWarsDuelist(-5000.0, 0.0));
    std::uint64_t const b = server.addAgent(sliceWarsDuelist(5000.0, 0.0));
    server.joinQueue(a);
    server.joinQueue(b);
    server.tick();
    server.resetAgent(a, sliceWarsDuelist(-5000.0, 0.0));
    server.resetAgent(b, sliceWarsDuelist(5000.0, 0.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 8));
    ASSERT_EQ(server.sliceWarsFront(), std::optional<std::uint8_t>{1});

    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_intermission, 200));
    EXPECT_EQ(server.sliceWarsFront(), std::optional<std::uint8_t>{1})
        << "a draw must not move the front";
}

// A slice-wars round end is a ResetFlags: a flag carried away from its stand when the round
// ends is back at home, at its own stand, with no holder, like every other flag.
TEST(GameServerTest, SliceWarsRoundEndReseedsACarriedFlagAtHome) {
    GameServer server = sliceWarsServer(sliceWarsValidMap(), 1024);
    ModeRules rules = rulesFor(ModeKind::k_slice_wars);
    rules.warmup_s = 0;
    rules.intermission_s = 0;
    rules.time_limit_s = 1;  // the round ends on time, no kill needed
    server.setModeRules(rules);
    std::uint64_t const a = server.addAgent(sliceWarsDuelist(-5000.0, 0.0));
    std::uint64_t const b = server.addAgent(sliceWarsDuelist(5000.0, 0.0));
    server.joinQueue(a);
    server.joinQueue(b);
    server.tick();
    ASSERT_EQ(server.teamOf(b), 2);
    server.resetAgent(a, sliceWarsDuelist(-5000.0, 0.0));
    server.resetAgent(b, sliceWarsDuelist(5000.0, 0.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 8));
    ASSERT_EQ(server.state().flags.size(), 2u) << "test setup: both team flags are seeded";

    // Team 2's duelist steps onto team 1's stand (0, -6000, 0) and grabs team 1's flag.
    PlayerState const* grabber = findAgent(server.state(), b);
    ASSERT_NE(grabber, nullptr);
    PlayerState on_stand = *grabber;
    on_stand.live.body.position = Vec3Point<ExactLength>{0 * mm, -6000 * mm, 0 * mm};
    on_stand.live.body.prev_position = on_stand.live.body.position;
    server.resetAgent(b, on_stand);
    server.tick();
    ASSERT_TRUE(flagIndexHeldBy(server.state().flags, b).has_value())
        << "test setup: team 2 must actually carry team 1's flag";

    // Carry it off the stand so a flag left where it was would not read as home.
    grabber = findAgent(server.state(), b);
    ASSERT_NE(grabber, nullptr);
    PlayerState carrying = *grabber;
    carrying.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    carrying.live.body.prev_position = carrying.live.body.position;
    server.resetAgent(b, carrying);
    server.tick();
    ASSERT_TRUE(flagIndexHeldBy(server.state().flags, b).has_value())
        << "test setup: the flag must still be carried when the round ends";

    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_intermission, 200));
    ASSERT_EQ(server.state().flags.size(), 2u);
    for (FlagState const& f : server.state().flags) {
        EXPECT_EQ(f.live.phase, FlagPhase::k_home);
        EXPECT_EQ(f.live.position.x, f.spawn.stand.x) << "a flag at home sits on its own stand";
        EXPECT_EQ(f.live.position.y, f.spawn.stand.y) << "a flag at home sits on its own stand";
        EXPECT_EQ(f.live.position.z, f.spawn.stand.z) << "a flag at home sits on its own stand";
    }
    EXPECT_FALSE(flagIndexHeldBy(server.state().flags, b).has_value());
}

// Switching the SAME server away from slice wars restores the map's own authored owners (all
// neutral on this fixture) and disables the round hooks -- an ordinary duel kill afterward keeps
// the winner's body, unlike slice wars' own round-end reset.
TEST(GameServerTest, SwitchingAwayFromSliceWarsRestoresTheAuthoredOwnersAndDisablesTheHooks) {
    GameServer server = sliceWarsServer(sliceWarsValidMap(), 512);
    server.setModeRules(rulesFor(ModeKind::k_slice_wars));
    ASSERT_EQ(server.zoneOwners(), (std::vector<std::uint8_t>{255, 0, 255}));
    ASSERT_TRUE(server.sliceWarsFront().has_value());

    server.setModeRules(instantDuelRules(1));
    EXPECT_EQ(server.zoneOwners(), (std::vector<std::uint8_t>{0, 0, 0}))
        << "the map's own authored owners (all neutral here), not the slice-wars live ones";
    EXPECT_FALSE(server.sliceWarsFront().has_value());

    std::uint64_t const a = server.addAgent(sliceWarsDuelist(-5000.0, 0.0));
    std::uint64_t const b = server.addAgent(sliceWarsDuelist(5000.0, 0.0));
    server.joinQueue(a);
    server.joinQueue(b);
    server.tick();
    server.resetAgent(a, sliceWarsDuelist(-5000.0, 0.0));
    server.resetAgent(b, sliceWarsDuelist(5000.0, 0.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 8));
    ASSERT_TRUE(sliceWarsTickUntilKilled(
        server, a, b, Vec3Point<ExactLength>{5000 * mm, 0 * mm, 1500 * mm}, 400));
    EXPECT_TRUE(hasAgent(server.state(), a)) << "duel must keep the winner's body";
}

// --- Crash and fall deaths through the server ---

// A body at `x_mm`/`z_mm` with full armor for its suit, moving along x at `vx_mm_s` and along z
// at `vz_mm_s`. Used on flatFloor() (16 m x 16 m) so no map edge is near.
PlayerState impactBody(std::uint64_t id, suit::SuitType suit, double x_mm, double z_mm,
                       std::int64_t vx_mm_s, std::int64_t vz_mm_s) {
    PlayerState p = makeAgent(x_mm, z_mm, id, suit);
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.body.velocity = Vec3<ExactSpeed>{vx_mm_s * mm / s, 0 * mm / s, vz_mm_s * mm / s};
    return p;
}

std::vector<MatchEventData> tickCollectingKills(GameServer& server, int ticks) {
    std::vector<MatchEventData> kills;
    for (int t = 0; t < ticks; ++t) {
        server.tick();
        for (MatchEventData const& e : server.matchEvents()) {
            if (e.kind == MatchEventKind::k_kill) kills.push_back(e);
        }
    }
    return kills;
}

// Smoke (end to end): a Light given 150 m/s toward a standing Heavy one tick from contact dies in
// the crash, credited to the Heavy, which stays on the field having lost no larger a share of its
// armor than the Light (all of it).
TEST(GameServerTest, LightRammingAStandingHeavyDiesCreditedToTheHeavy) {
    constexpr std::uint64_t k_light = 3;
    constexpr std::uint64_t k_heavy = 4;
    WorldState initial;
    initial.rules.slice = Slice{};
    initial.agents = {impactBody(k_light, suit::SuitType::k_light, -1500.0, 0.0, 150'000, 0),
                      impactBody(k_heavy, suit::SuitType::k_heavy, 0.0, 0.0, 0, 0)};
    GameServer server(flatFloor(), initial, 64);

    std::vector<MatchEventData> const kills = tickCollectingKills(server, 5);

    EXPECT_FALSE(hasAgent(server.state(), k_light));
    ASSERT_TRUE(hasAgent(server.state(), k_heavy));
    ASSERT_EQ(kills.size(), 1u);
    EXPECT_EQ(kills[0].subject_agent, k_light);
    EXPECT_EQ(kills[0].other_agent, k_heavy);
    EXPECT_EQ(kills[0].detail, k_kill_detail_collision);
    ASSERT_EQ(server.stats().count(k_heavy), 1u);
    EXPECT_EQ(server.stats().at(k_heavy).kills, 1);

    for (PlayerState const& a : server.state().agents) {
        if (a.spawn.agent_id != k_heavy) continue;
        EXPECT_GT(a.live.vitals.armor, 0);
        // ISSUE 26-09-23-01 Midair and physical-damage test gaps
        double const heavy_lost =
            static_cast<double>(suit::describe(suit::SuitType::k_heavy).armor -
                                a.live.vitals.armor) /
            suit::describe(suit::SuitType::k_heavy).armor;
        double const light_lost = 1.0;  // it died
        EXPECT_LE(heavy_lost, light_lost);
    }
}

TEST(GameServerTest, FallDeathReadsCraterAndCreditsNoKill) {
    constexpr std::uint64_t k_faller = 3;
    WorldState initial;
    initial.rules.slice = Slice{};
    auto const fall_mm_s = static_cast<std::int64_t>(
        1.3 * surfaceLethalClosingSpeed(suit::SuitType::k_light, k_impact_bounce_fraction)
                  .numerical_value_in(mm / s));
    initial.agents = {impactBody(k_faller, suit::SuitType::k_light, 0.0, 300.0, 0, -fall_mm_s)};
    GameServer server(flatFloor(), initial, 64);

    std::vector<MatchEventData> const kills = tickCollectingKills(server, 5);

    EXPECT_FALSE(hasAgent(server.state(), k_faller));
    ASSERT_EQ(kills.size(), 1u);
    EXPECT_EQ(kills[0].subject_agent, k_faller);
    EXPECT_EQ(kills[0].detail, k_kill_detail_crater);
    ASSERT_EQ(server.stats().count(k_faller), 1u);
    EXPECT_EQ(server.stats().at(k_faller).kills, 0);
    EXPECT_EQ(server.stats().at(k_faller).deaths, 1);
}

// Control for the fall death: the same light 3 m up, falling at 0.9 x the lethal closing speed,
// lands alive with armor left.
TEST(GameServerTest, FallBelowLethalClosingSpeedSurvivesWithArmor) {
    constexpr std::uint64_t k_faller = 3;
    WorldState initial;
    initial.rules.slice = Slice{};
    auto const fall_mm_s = static_cast<std::int64_t>(
        0.9 * surfaceLethalClosingSpeed(suit::SuitType::k_light, k_impact_bounce_fraction)
                  .numerical_value_in(mm / s));
    initial.agents = {impactBody(k_faller, suit::SuitType::k_light, 0.0, 3000.0, 0, -fall_mm_s)};
    GameServer server(flatFloor(), initial, 64);

    std::vector<MatchEventData> const kills = tickCollectingKills(server, 10);

    EXPECT_TRUE(kills.empty());
    ASSERT_TRUE(hasAgent(server.state(), k_faller));
    for (PlayerState const& a : server.state().agents) {
        if (a.spawn.agent_id != k_faller) continue;
        EXPECT_GT(a.live.vitals.armor, 0);
        EXPECT_LT(a.live.vitals.armor, suit::describe(suit::SuitType::k_light).armor)
            << "setup: the landing must have happened";
    }
}

// -- The overtime state machine, through real captures and drops -----------

constexpr double k_stand_1_x_mm = 0.0;
constexpr double k_stand_2_x_mm = 20000.0;
constexpr std::int64_t k_ns_per_minute = 60'000'000'000;

// A 2-team CTF match on a flat map with one stand per team: `red` on team 1, `blue` on team 2,
// both parked between the stands, the phase already live. time_limit_s = 1 keeps the regular
// clock short; score_limit is set high enough not to interfere unless a test lowers it.
struct CtfOvertimeMatch {
    std::unique_ptr<GameServer> server;
    std::uint64_t red = 0;
    std::uint64_t blue = 0;
};

CtfOvertimeMatch startCtfOvertimeMatch(std::int32_t overtime_min, std::uint32_t score_limit = 10) {
    GameMap map = makeFlatMap();
    map.objectives.push_back(
        MapObjective{ObjectiveKind::k_flag_stand, 1, k_stand_1_x_mm, 0.0, 0.0});
    map.objectives.push_back(
        MapObjective{ObjectiveKind::k_flag_stand, 2, k_stand_2_x_mm, 0.0, 0.0});

    CtfOvertimeMatch m;
    m.server = std::make_unique<GameServer>(map, Slice{}, 64);
    ModeRules rules = rulesFor(ModeKind::k_ctf);
    rules.time_limit_s = 1;
    rules.warmup_s = 0;
    rules.intermission_s = 5;
    rules.score_limit = score_limit;
    rules.overtime_min = overtime_min;
    m.server->setModeRules(rules);

    m.red = m.server->addAgent(makeAgent(8000.0, 0.0));
    m.blue = m.server->addAgent(makeAgent(12000.0, 0.0));
    EXPECT_TRUE(m.server->assignTeam(m.red, 1));
    EXPECT_TRUE(m.server->assignTeam(m.blue, 2));
    EXPECT_TRUE(tickUntilPhase(*m.server, MatchPhase::k_live, 10))
        << "test setup: the match must go live";
    return m;
}

void moveAgentTo(GameServer& server, std::uint64_t id, double x_mm) {
    PlayerState const* agent = findAgent(server.state(), id);
    ASSERT_NE(agent, nullptr);
    PlayerState moved = *agent;
    moved.live.body.position =
        Vec3Point<ExactLength>{static_cast<std::int64_t>(x_mm) * mm, 0 * mm, 0 * mm};
    server.resetAgent(id, moved);
}

double enemyStandX(GameServer const& server, std::uint64_t id) {
    return server.teamOf(id) == 1 ? k_stand_2_x_mm : k_stand_1_x_mm;
}
double ownStandX(GameServer const& server, std::uint64_t id) {
    return server.teamOf(id) == 1 ? k_stand_1_x_mm : k_stand_2_x_mm;
}

// Puts `id` on the enemy stand for one tick; it keeps carrying that flag afterwards.
void grabEnemyFlag(GameServer& server, std::uint64_t id) {
    moveAgentTo(server, id, enemyStandX(server, id));
    server.tick();
    ASSERT_TRUE(flagIndexHeldBy(server.state().flags, id).has_value())
        << "test setup: the agent must actually grab the enemy flag";
}

// Carries the held flag onto the agent's own stand for one tick.
void captureHeldFlag(GameServer& server, std::uint64_t id) {
    std::int64_t const before = server.teamScores()[server.teamOf(id)];
    moveAgentTo(server, id, ownStandX(server, id));
    server.tick();
    ASSERT_EQ(server.teamScores()[server.teamOf(id)], before + 1)
        << "test setup: the capture must bank one score";
}

double parkX(GameServer const& server, std::uint64_t id) {
    return server.teamOf(id) == 1 ? 8000.0 : 12000.0;
}

void scoreOnce(GameServer& server, std::uint64_t id) {
    grabEnemyFlag(server, id);
    captureHeldFlag(server, id);
    moveAgentTo(server, id, parkX(server, id));
}

// Kills the carrier; its flag drops on that tick.
void killCarrier(GameServer& server, std::uint64_t id) {
    PlayerState const* agent = findAgent(server.state(), id);
    ASSERT_NE(agent, nullptr);
    PlayerState dying = *agent;
    dying.live.vitals.armor = 0;
    dying.live.vitals.shield = 0;
    server.resetAgent(id, dying);
    server.tick();
    ASSERT_FALSE(flagIndexHeldBy(server.state().flags, id).has_value())
        << "test setup: the flag must leave the dead carrier";
}

// Ticks until the live phase leaves k_none overtime or ends, collecting every k_overtime event.
struct TickResult {
    bool changed = false;
    std::vector<MatchEventData> overtime_events;
};

TickResult tickUntilOvertimeChangesOrMatchEnds(GameServer& server, int max_ticks) {
    TickResult r;
    OvertimeKind const start = server.overtime();
    for (int t = 0; t < max_ticks; ++t) {
        server.tick();
        for (MatchEventData const& e : server.matchEvents()) {
            if (e.kind == MatchEventKind::k_overtime) r.overtime_events.push_back(e);
        }
        if (server.overtime() != start || server.match().phase != MatchPhase::k_live) {
            r.changed = true;
            return r;
        }
    }
    return r;
}

std::int64_t nowNs(GameServer const& server) { return toNanos(server.state().tick); }

constexpr int k_ticks_per_second = static_cast<int>(k_second_ns / k_tick_ns);
constexpr int k_regular_clock_budget_ticks = 4 * k_ticks_per_second;
constexpr int k_one_minute_budget_ticks = 70 * k_ticks_per_second;
constexpr std::int32_t k_timed_overtime_min = 1;
constexpr std::int32_t k_unlimited_overtime_min = -1;
constexpr std::int32_t k_no_overtime_min = 0;

TEST(GameServerOvertimeTest, ATiedExpiryEntersTimedSuddenDeathWithOneEventAndItsOwnClock) {
    CtfOvertimeMatch m = startCtfOvertimeMatch(k_timed_overtime_min);
    GameServer& server = *m.server;
    EXPECT_EQ(server.overtime(), OvertimeKind::k_none) << "no overtime before the clock runs out";
    std::uint32_t const round = server.roundIndex();

    TickResult const r = tickUntilOvertimeChangesOrMatchEnds(server, k_regular_clock_budget_ticks);
    ASSERT_TRUE(r.changed);
    EXPECT_EQ(server.match().phase, MatchPhase::k_live);
    EXPECT_EQ(server.overtime(), OvertimeKind::k_sudden_death);
    ASSERT_EQ(r.overtime_events.size(), 1u);
    EXPECT_EQ(r.overtime_events[0].detail, static_cast<std::uint8_t>(OvertimeKind::k_sudden_death));
    EXPECT_EQ(r.overtime_events[0].winner_team, 0);
    EXPECT_EQ(r.overtime_events[0].round_index, round);
    EXPECT_NEAR(static_cast<double>(server.phaseEndsNs() - nowNs(server)),
                static_cast<double>(k_ns_per_minute), static_cast<double>(k_tick_ns))
        << "a timed sudden death ends overtime_min minutes after it began";

    server.tick();
    int overtime_events_next_tick = 0;
    for (MatchEventData const& e : server.matchEvents()) {
        if (e.kind == MatchEventKind::k_overtime) ++overtime_events_next_tick;
    }
    EXPECT_EQ(overtime_events_next_tick, 0) << "the event is one-shot";
}

TEST(GameServerOvertimeTest, ACaptureInSuddenDeathEndsTheMatchOnThatTickAndCounts) {
    CtfOvertimeMatch m = startCtfOvertimeMatch(k_timed_overtime_min);
    GameServer& server = *m.server;
    ASSERT_TRUE(tickUntilOvertimeChangesOrMatchEnds(server, k_regular_clock_budget_ticks).changed);
    ASSERT_EQ(server.overtime(), OvertimeKind::k_sudden_death);

    grabEnemyFlag(server, m.blue);
    EXPECT_EQ(server.match().phase, MatchPhase::k_live) << "a grab alone decides nothing";
    captureHeldFlag(server, m.blue);
    EXPECT_EQ(server.match().phase, MatchPhase::k_intermission);
    EXPECT_EQ(server.teamScores()[2], server.teamScores()[1] + 1);
    EXPECT_EQ(server.overtime(), OvertimeKind::k_none) << "overtime ends with the match";
}

TEST(GameServerOvertimeTest, ATimedSuddenDeathThatRunsOutTiedWithNoFlagCarriedEndsAsADraw) {
    CtfOvertimeMatch m = startCtfOvertimeMatch(k_timed_overtime_min);
    GameServer& server = *m.server;
    scoreOnce(server, m.red);
    scoreOnce(server, m.blue);
    ASSERT_TRUE(tickUntilOvertimeChangesOrMatchEnds(server, k_regular_clock_budget_ticks).changed);
    ASSERT_EQ(server.overtime(), OvertimeKind::k_sudden_death);
    std::int64_t const ends_ns = server.phaseEndsNs();

    TickResult const r = tickUntilOvertimeChangesOrMatchEnds(server, k_one_minute_budget_ticks);
    ASSERT_TRUE(r.changed);
    EXPECT_EQ(server.match().phase, MatchPhase::k_intermission);
    EXPECT_GE(nowNs(server), ends_ns - k_tick_ns) << "not before the sudden death's own clock";
    EXPECT_EQ(server.teamScores()[1], 1);
    EXPECT_EQ(server.teamScores()[2], 1);
    EXPECT_EQ(server.overtime(), OvertimeKind::k_none);
    EXPECT_TRUE(r.overtime_events.empty()) << "a draw starts no further overtime";
}

TEST(GameServerOvertimeTest, UnlimitedSuddenDeathHasNoClockAndEndsOnlyOnACapture) {
    CtfOvertimeMatch m = startCtfOvertimeMatch(k_unlimited_overtime_min);
    GameServer& server = *m.server;
    ASSERT_TRUE(tickUntilOvertimeChangesOrMatchEnds(server, k_regular_clock_budget_ticks).changed);
    ASSERT_EQ(server.overtime(), OvertimeKind::k_sudden_death);
    EXPECT_EQ(server.phaseEndsNs(), 0);

    EXPECT_FALSE(tickUntilOvertimeChangesOrMatchEnds(server, k_one_minute_budget_ticks).changed)
        << "past any timed length, still in sudden death";
    EXPECT_EQ(server.match().phase, MatchPhase::k_live);
    EXPECT_EQ(server.phaseEndsNs(), 0);

    scoreOnce(server, m.red);
    EXPECT_EQ(server.match().phase, MatchPhase::k_intermission);
    EXPECT_EQ(server.teamScores()[1], server.teamScores()[2] + 1);
}

TEST(GameServerOvertimeTest, ZeroOvertimeEndsAtTheTimeLimitOnATie) {
    CtfOvertimeMatch m = startCtfOvertimeMatch(k_no_overtime_min);
    GameServer& server = *m.server;
    TickResult const r = tickUntilOvertimeChangesOrMatchEnds(server, k_regular_clock_budget_ticks);
    ASSERT_TRUE(r.changed);
    EXPECT_EQ(server.match().phase, MatchPhase::k_intermission);
    EXPECT_EQ(server.overtime(), OvertimeKind::k_none);
    EXPECT_TRUE(r.overtime_events.empty());
}

TEST(GameServerOvertimeTest, ZeroOvertimeEndsAtTheTimeLimitWithADecidingFlagCarried) {
    CtfOvertimeMatch m = startCtfOvertimeMatch(k_no_overtime_min);
    GameServer& server = *m.server;
    scoreOnce(server, m.blue);
    grabEnemyFlag(server, m.red);
    TickResult const r = tickUntilOvertimeChangesOrMatchEnds(server, k_regular_clock_budget_ticks);
    ASSERT_TRUE(r.changed);
    EXPECT_EQ(server.match().phase, MatchPhase::k_intermission);
    EXPECT_EQ(server.overtime(), OvertimeKind::k_none);
    EXPECT_TRUE(r.overtime_events.empty());
}

// 1:2, team 1 carries team 2's flag when the clock runs out.
CtfOvertimeMatch startFlagHeldExtension() {
    CtfOvertimeMatch m = startCtfOvertimeMatch(k_timed_overtime_min);
    GameServer& server = *m.server;
    scoreOnce(server, m.red);
    scoreOnce(server, m.blue);
    scoreOnce(server, m.blue);
    grabEnemyFlag(server, m.red);
    TickResult const r = tickUntilOvertimeChangesOrMatchEnds(server, k_regular_clock_budget_ticks);
    EXPECT_TRUE(r.changed);
    EXPECT_EQ(server.overtime(), OvertimeKind::k_flag_held);
    EXPECT_EQ(r.overtime_events.size(), 1u);
    if (!r.overtime_events.empty()) {
        EXPECT_EQ(r.overtime_events[0].detail,
                  static_cast<std::uint8_t>(OvertimeKind::k_flag_held));
        EXPECT_EQ(r.overtime_events[0].winner_team, 0);
    }
    return m;
}

TEST(GameServerOvertimeTest, AnExpiryWhileTheTrailerCarriesADecidingFlagExtendsWithoutAClock) {
    CtfOvertimeMatch m = startFlagHeldExtension();
    GameServer& server = *m.server;
    EXPECT_EQ(server.match().phase, MatchPhase::k_live);
    EXPECT_EQ(server.phaseEndsNs(), 0);
    EXPECT_FALSE(tickUntilOvertimeChangesOrMatchEnds(server, 200).changed)
        << "the extension holds while the flag is carried";
}

TEST(GameServerOvertimeTest, ATyingCaptureInTheExtensionStartsTimedSuddenDeath) {
    CtfOvertimeMatch m = startFlagHeldExtension();
    GameServer& server = *m.server;
    captureHeldFlag(server, m.red);
    EXPECT_EQ(server.teamScores()[1], server.teamScores()[2]);
    EXPECT_EQ(server.match().phase, MatchPhase::k_live);
    EXPECT_EQ(server.overtime(), OvertimeKind::k_sudden_death);
    std::vector<MatchEventData> overtime_events;
    for (MatchEventData const& e : server.matchEvents()) {
        if (e.kind == MatchEventKind::k_overtime) overtime_events.push_back(e);
    }
    ASSERT_EQ(overtime_events.size(), 1u) << "a change of kind announces once";
    EXPECT_EQ(overtime_events[0].detail, static_cast<std::uint8_t>(OvertimeKind::k_sudden_death));
    EXPECT_NEAR(static_cast<double>(server.phaseEndsNs() - nowNs(server)),
                static_cast<double>(k_ns_per_minute), static_cast<double>(k_tick_ns));
}

TEST(GameServerOvertimeTest, TheDecidingCarrierDroppingTheFlagEndsTheMatch) {
    CtfOvertimeMatch m = startFlagHeldExtension();
    GameServer& server = *m.server;
    killCarrier(server, m.red);
    EXPECT_EQ(server.match().phase, MatchPhase::k_intermission);
    EXPECT_EQ(server.teamScores()[1], 1);
    EXPECT_EQ(server.teamScores()[2], 2);
    EXPECT_EQ(server.overtime(), OvertimeKind::k_none);
}

TEST(GameServerOvertimeTest, TheLeaderCarryingAtExpiryEndsTheMatch) {
    CtfOvertimeMatch m = startCtfOvertimeMatch(k_timed_overtime_min);
    GameServer& server = *m.server;
    scoreOnce(server, m.red);
    scoreOnce(server, m.red);
    scoreOnce(server, m.blue);
    grabEnemyFlag(server, m.red);
    TickResult const r = tickUntilOvertimeChangesOrMatchEnds(server, k_regular_clock_budget_ticks);
    ASSERT_TRUE(r.changed);
    EXPECT_EQ(server.match().phase, MatchPhase::k_intermission);
    EXPECT_TRUE(r.overtime_events.empty());
}

TEST(GameServerOvertimeTest, ATeamTwoBehindCarryingAtExpiryEndsTheMatch) {
    CtfOvertimeMatch m = startCtfOvertimeMatch(k_timed_overtime_min);
    GameServer& server = *m.server;
    scoreOnce(server, m.blue);
    scoreOnce(server, m.blue);
    grabEnemyFlag(server, m.red);
    TickResult const r = tickUntilOvertimeChangesOrMatchEnds(server, k_regular_clock_budget_ticks);
    ASSERT_TRUE(r.changed);
    EXPECT_EQ(server.match().phase, MatchPhase::k_intermission);
    EXPECT_TRUE(r.overtime_events.empty());
}

// A timed sudden death runs out tied while a flag is carried.
CtfOvertimeMatch startExtensionAfterSpentSuddenDeath() {
    CtfOvertimeMatch m = startCtfOvertimeMatch(k_timed_overtime_min);
    GameServer& server = *m.server;
    EXPECT_TRUE(tickUntilOvertimeChangesOrMatchEnds(server, k_regular_clock_budget_ticks).changed);
    EXPECT_EQ(server.overtime(), OvertimeKind::k_sudden_death);
    grabEnemyFlag(server, m.red);
    TickResult const r = tickUntilOvertimeChangesOrMatchEnds(server, k_one_minute_budget_ticks);
    EXPECT_TRUE(r.changed);
    EXPECT_EQ(server.match().phase, MatchPhase::k_live);
    EXPECT_EQ(server.overtime(), OvertimeKind::k_flag_held);
    EXPECT_EQ(r.overtime_events.size(), 1u);
    EXPECT_EQ(server.phaseEndsNs(), 0);
    return m;
}

TEST(GameServerOvertimeTest, ASuddenDeathRunningOutWithAFlagCarriedExtendsAndACaptureDecides) {
    CtfOvertimeMatch m = startExtensionAfterSpentSuddenDeath();
    GameServer& server = *m.server;
    captureHeldFlag(server, m.red);
    EXPECT_EQ(server.match().phase, MatchPhase::k_intermission);
    EXPECT_EQ(server.teamScores()[1], server.teamScores()[2] + 1);
}

TEST(GameServerOvertimeTest, ADropAfterASpentSuddenDeathEndsTheMatchWithoutANewSuddenDeath) {
    CtfOvertimeMatch m = startExtensionAfterSpentSuddenDeath();
    GameServer& server = *m.server;
    killCarrier(server, m.red);
    EXPECT_EQ(server.match().phase, MatchPhase::k_intermission);
    EXPECT_EQ(server.overtime(), OvertimeKind::k_none);
    EXPECT_EQ(server.teamScores()[1], server.teamScores()[2]) << "a draw";
    for (MatchEventData const& e : server.matchEvents()) {
        EXPECT_NE(e.kind, MatchEventKind::k_overtime) << "sudden death never restarts";
    }
}

TEST(GameServerOvertimeTest, OvertimeClearsOnTheNextMatchAndOnSetModeRules) {
    CtfOvertimeMatch m = startCtfOvertimeMatch(k_unlimited_overtime_min);
    GameServer& server = *m.server;
    ASSERT_TRUE(tickUntilOvertimeChangesOrMatchEnds(server, k_regular_clock_budget_ticks).changed);
    ASSERT_EQ(server.overtime(), OvertimeKind::k_sudden_death);
    server.setModeRules(server.modeRules());
    EXPECT_EQ(server.overtime(), OvertimeKind::k_none)
        << "/force restart and /force mode go through here";

    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 10));
    ASSERT_TRUE(tickUntilOvertimeChangesOrMatchEnds(server, k_regular_clock_budget_ticks).changed);
    EXPECT_EQ(server.overtime(), OvertimeKind::k_sudden_death);
}

TEST(GameServerOvertimeTest, OvertimeClearsOnResetWorld) {
    CtfOvertimeMatch m = startCtfOvertimeMatch(k_unlimited_overtime_min);
    GameServer& server = *m.server;
    ASSERT_TRUE(tickUntilOvertimeChangesOrMatchEnds(server, k_regular_clock_budget_ticks).changed);
    ASSERT_EQ(server.overtime(), OvertimeKind::k_sudden_death);
    WorldState fresh;
    fresh.rules.slice = Slice{};
    server.resetWorld(server.map(), fresh);
    EXPECT_EQ(server.overtime(), OvertimeKind::k_none) << "/force map goes through here";
}

TEST(GameServerOvertimeTest, EveryPresetButCtfAndTdmHasNoOvertime) {
    for (ModeKind const kind : k_all_mode_kinds) {
        if (kind == ModeKind::k_ctf || kind == ModeKind::k_tdm) {
            EXPECT_NE(rulesFor(kind).overtime_min, 0);
        } else {
            EXPECT_EQ(rulesFor(kind).overtime_min, 0) << "mode " << static_cast<int>(kind);
        }
    }
}

TEST(GameServerOvertimeTest, RoundBasedModesNeverEnterOvertime) {
    GameServer server(makeFlatMap(), Slice{}, 512);
    ModeRules rules = instantDuelRules(3);
    rules.time_limit_s = 1;
    rules.overtime_min = 1;
    server.setModeRules(rules);
    std::uint64_t const a = server.addAgent(makeDuelist(0.0));
    std::uint64_t const b = server.addAgent(makeDuelist(3000.0));
    server.joinQueue(a);
    server.joinQueue(b);
    server.tick();
    server.resetAgent(a, makeDuelist(0.0));
    server.resetAgent(b, makeDuelist(3000.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 4));
    for (int t = 0; t < k_regular_clock_budget_ticks; ++t) {
        server.tick();
        ASSERT_EQ(server.overtime(), OvertimeKind::k_none);
        for (MatchEventData const& e : server.matchEvents()) {
            ASSERT_NE(e.kind, MatchEventKind::k_overtime);
        }
    }
}

// Smoke: tie, sudden death, a capture from the flag fixtures, intermission one ahead.
TEST(GameServerOvertimeTest, SmokeATiedCtfMatchIsDecidedByTheFirstSuddenDeathCapture) {
    CtfOvertimeMatch m = startCtfOvertimeMatch(k_timed_overtime_min);
    GameServer& server = *m.server;
    scoreOnce(server, m.red);
    scoreOnce(server, m.blue);
    TickResult const r = tickUntilOvertimeChangesOrMatchEnds(server, k_regular_clock_budget_ticks);
    ASSERT_TRUE(r.changed);
    ASSERT_EQ(server.overtime(), OvertimeKind::k_sudden_death);
    ASSERT_EQ(r.overtime_events.size(), 1u);
    std::uint32_t const round = server.roundIndex();

    scoreOnce(server, m.blue);
    EXPECT_EQ(server.match().phase, MatchPhase::k_intermission);
    EXPECT_EQ(server.teamScores()[2], server.teamScores()[1] + 1);
    EXPECT_EQ(server.roundIndex(), round + 1);
    EXPECT_EQ(server.overtime(), OvertimeKind::k_none);
}

// ---------------------------------------------------------------------------
// carriedPouchFor and resetAgent's pouch carry-over. Capacities and
// reload times come from armCapacity/armReloadNs; the aged pouch is checked against
// carriedArmPouch, never against literals.
// ---------------------------------------------------------------------------

namespace {

constexpr suit::SuitType k_carry_suit = suit::SuitType::k_heavy;

// A heavy agent with a grenade arm holding one grenade (a spent pouch).
PlayerState spentGrenadier(double x_mm, std::uint64_t id = 0) {
    PlayerState p = makeAgent(x_mm, 0.0, id, k_carry_suit);
    p.live.arm.item = ArmItem::k_grenade;
    p.live.arm.items_ready = 1;
    return p;
}

PlayerState const* liveAgent(GameServer const& server, std::uint64_t id) {
    for (PlayerState const& a : server.state().agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

// Spends, then kills `id` and ticks until its body is pruned.
void killAndPrune(GameServer& server, std::uint64_t id) {
    ASSERT_TRUE(server.killAgent(id));
    for (int i = 0; i < 4 && liveAgent(server, id) != nullptr; ++i) server.tick();
    ASSERT_EQ(liveAgent(server, id), nullptr) << "test setup: the body must be pruned";
}

}  // namespace

TEST(GameServerPouchTest, NoRecordBeforeTheFirstTickAndOneAfter) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const id = server.addAgent(spentGrenadier(0.0));
    EXPECT_FALSE(server.carriedPouchFor(id, k_carry_suit, ArmItem::k_grenade).has_value());
    server.tick();
    auto const carried = server.carriedPouchFor(id, k_carry_suit, ArmItem::k_grenade);
    ASSERT_TRUE(carried.has_value());
    PlayerState const* agent = liveAgent(server, id);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(carried->items_ready, agent->live.arm.items_ready);
    EXPECT_EQ(carried->refill_remaining, agent->live.arm.refill_remaining_ns);
}

TEST(GameServerPouchTest, UnknownIdHasNoRecord) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    server.tick();
    EXPECT_FALSE(server.carriedPouchFor(42, k_carry_suit, ArmItem::k_grenade).has_value());
}

TEST(GameServerPouchTest, RespawnRightAfterDeathKeepsTheSpentCount) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const id = server.addAgent(spentGrenadier(0.0));
    server.tick();
    killAndPrune(server, id);

    auto const carried = server.carriedPouchFor(id, k_carry_suit, ArmItem::k_grenade);
    ASSERT_TRUE(carried.has_value());
    PlayerState respawn = makeAgent(0.0, 0.0, id, k_carry_suit);  // a full pouch as given
    respawn.live.arm.item = ArmItem::k_grenade;
    server.resetAgent(id, respawn);

    PlayerState const* agent = liveAgent(server, id);
    ASSERT_NE(agent, nullptr);
    EXPECT_LT(agent->live.arm.items_ready, armCapacity(k_carry_suit, ArmItem::k_grenade))
        << "dying must not refill the pouch";
    EXPECT_EQ(agent->live.arm.items_ready, carried->items_ready);
    EXPECT_EQ(agent->live.arm.refill_remaining_ns, carried->refill_remaining);
}

TEST(GameServerPouchTest, TimeDeadAgesTheCarriedPouchByTheRefillRule) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const id = server.addAgent(spentGrenadier(0.0));
    server.tick();
    killAndPrune(server, id);

    auto const at_death = server.carriedPouchFor(id, k_carry_suit, ArmItem::k_grenade);
    ASSERT_TRUE(at_death.has_value());
    int const ticks = static_cast<int>(toNanos(armReloadNs(ArmItem::k_grenade)) * 2 / k_tick_ns);
    for (int i = 0; i < ticks; ++i) server.tick();

    auto const later = server.carriedPouchFor(id, k_carry_suit, ArmItem::k_grenade);
    ASSERT_TRUE(later.has_value());
    EXPECT_EQ(*later, carriedArmPouch(*at_death, static_cast<std::int64_t>(ticks) * k_tick_ns * ns,
                                      k_carry_suit, ArmItem::k_grenade));
    EXPECT_GT(later->items_ready, at_death->items_ready) << "two reloads dead must add items";

    PlayerState respawn = makeAgent(0.0, 0.0, id, k_carry_suit);
    respawn.live.arm.item = ArmItem::k_grenade;
    server.resetAgent(id, respawn);
    PlayerState const* agent = liveAgent(server, id);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->live.arm.items_ready, later->items_ready);
    EXPECT_EQ(agent->live.arm.refill_remaining_ns, later->refill_remaining);
}

TEST(GameServerPouchTest, ResetAgentToAnotherItemAppliesCarriedPouchForThatItem) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const id = server.addAgent(spentGrenadier(0.0));
    server.tick();
    killAndPrune(server, id);

    auto const carried = server.carriedPouchFor(id, k_carry_suit, ArmItem::k_marker_turret);
    ASSERT_TRUE(carried.has_value());
    PlayerState respawn = makeAgent(0.0, 0.0, id, k_carry_suit);
    respawn.spawn.arm_weapon = weapon::WeaponType::k_marker;
    respawn.live.arm.item = ArmItem::k_marker_turret;
    server.resetAgent(id, respawn);
    PlayerState const* agent = liveAgent(server, id);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->live.arm.items_ready, carried->items_ready);
    EXPECT_EQ(agent->live.arm.refill_remaining_ns, carried->refill_remaining);
    EXPECT_LE(agent->live.arm.items_ready, armCapacity(k_carry_suit, ArmItem::k_marker_turret));
}

TEST(GameServerPouchTest, ResetAgentLeavesTheRecordAsItWas) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const id = server.addAgent(spentGrenadier(0.0));
    server.tick();
    killAndPrune(server, id);
    auto const before = server.carriedPouchFor(id, k_carry_suit, ArmItem::k_grenade);
    PlayerState respawn = makeAgent(0.0, 0.0, id, k_carry_suit);
    respawn.live.arm.item = ArmItem::k_grenade;
    server.resetAgent(id, respawn);
    EXPECT_EQ(server.carriedPouchFor(id, k_carry_suit, ArmItem::k_grenade), before);
}

TEST(GameServerPouchTest, RemoveAgentForgetsThePouchSoARejoinStartsFull) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const id = server.addAgent(spentGrenadier(0.0));
    server.tick();
    ASSERT_TRUE(server.carriedPouchFor(id, k_carry_suit, ArmItem::k_grenade).has_value());

    server.removeAgent(id);
    EXPECT_FALSE(server.carriedPouchFor(id, k_carry_suit, ArmItem::k_grenade).has_value());

    server.resetAgent(id, spentGrenadier(0.0, id));
    PlayerState const* agent = liveAgent(server, id);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->live.arm.items_ready, armCapacity(k_carry_suit, ArmItem::k_grenade));
}

TEST(GameServerPouchTest, ResetWorldForgetsEveryPouch) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const a = server.addAgent(spentGrenadier(0.0));
    std::uint64_t const b = server.addAgent(spentGrenadier(3000.0));
    server.tick();
    ASSERT_TRUE(server.carriedPouchFor(a, k_carry_suit, ArmItem::k_grenade).has_value());

    WorldState fresh;
    fresh.agents = {makeAgent(0.0, 0.0, a, k_carry_suit)};
    server.resetWorld(makeFlatMap(), fresh);
    EXPECT_FALSE(server.carriedPouchFor(a, k_carry_suit, ArmItem::k_grenade).has_value());
    EXPECT_FALSE(server.carriedPouchFor(b, k_carry_suit, ArmItem::k_grenade).has_value());

    server.resetAgent(b, spentGrenadier(3000.0, b));
    PlayerState const* agent = liveAgent(server, b);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->live.arm.items_ready, armCapacity(k_carry_suit, ArmItem::k_grenade));
}

TEST(GameServerPouchTest, LivePlacedMinesStillTrimTheCarriedPouch) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    PlayerState start = withMineArm(makeAgent(0.0, 0.0, 0, k_carry_suit));
    int const capacity = armCapacity(k_carry_suit, start.live.arm.item);
    ASSERT_GE(capacity, 4) << "test setup: the suit must carry four mines";
    start.live.arm.items_ready = static_cast<std::uint8_t>(capacity - 1);
    std::uint64_t const id = server.addAgent(start);
    server.tick();
    killAndPrune(server, id);
    ASSERT_NE(server.addDeployable(farAwayOwnedMine(id, 80'000.0)), 0u);
    ASSERT_NE(server.addDeployable(farAwayOwnedMine(id, 90'000.0)), 0u);

    auto const carried = server.carriedPouchFor(id, k_carry_suit, ArmItem::k_grenade);
    ASSERT_TRUE(carried.has_value());
    server.resetAgent(id, withMineArm(makeAgent(0.0, 0.0, id, k_carry_suit)));
    PlayerState const* agent = liveAgent(server, id);
    ASSERT_NE(agent, nullptr);
    int const expected = std::min(static_cast<int>(carried->items_ready), capacity - 2);
    EXPECT_EQ(static_cast<int>(agent->live.arm.items_ready), expected);
    EXPECT_LT(expected, static_cast<int>(carried->items_ready)) << "test setup: the trim must bite";
}

// ---------------------------------------------------------------------------
// A flag carrier's record is the empty pouch, and every
// round or match boundary erases the records and refills every live agent's pouch.
// ---------------------------------------------------------------------------

namespace {

// A duelist whose grenade pouch is empty, so a refill is observable.
PlayerState emptyPouchDuelist(double x_mm) {
    PlayerState p = makeDuelist(x_mm);
    p.live.arm.item = ArmItem::k_grenade;
    p.live.arm.items_ready = 0;
    return p;
}

std::uint8_t grenadeCapacity(PlayerState const& p) {
    return armCapacity(p.spawn.suit_type, ArmItem::k_grenade);
}

// The live agent's pouch is full with no refill running.
void expectFullPouch(GameServer const& server, std::uint64_t id) {
    PlayerState const* agent = liveAgent(server, id);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->live.arm.items_ready,
              armCapacity(agent->spawn.suit_type, agent->live.arm.item));
    EXPECT_EQ(agent->live.arm.refill_remaining_ns, 0 * ns);
}

// Respawning `id` with an empty grenade pouch starts it full: the boundary left no spent record.
void expectRespawnStartsFull(GameServer& server, std::uint64_t id, PlayerState respawn) {
    server.resetAgent(id, respawn);
    PlayerState const* agent = liveAgent(server, id);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->live.arm.items_ready, grenadeCapacity(respawn));
}

// A CTF match on a flat map, one stand per team, a long clock so no boundary interferes.
struct CtfPouchMatch {
    std::unique_ptr<GameServer> server;
    std::uint64_t red = 0;
    std::uint64_t blue = 0;
};

CtfPouchMatch startCtfPouchMatch() {
    GameMap map = makeFlatMap();
    map.objectives.push_back(
        MapObjective{ObjectiveKind::k_flag_stand, 1, k_stand_1_x_mm, 0.0, 0.0});
    map.objectives.push_back(
        MapObjective{ObjectiveKind::k_flag_stand, 2, k_stand_2_x_mm, 0.0, 0.0});
    CtfPouchMatch m;
    m.server = std::make_unique<GameServer>(map, Slice{}, 64);
    ModeRules rules = rulesFor(ModeKind::k_ctf);
    rules.time_limit_s = 3600;
    rules.warmup_s = 0;
    rules.score_limit = 10;
    m.server->setModeRules(rules);
    PlayerState red = makeAgent(8000.0, 0.0, 0, k_carry_suit);
    red.live.arm.item = ArmItem::k_grenade;
    red.live.arm.items_ready = armCapacity(k_carry_suit, ArmItem::k_grenade);
    m.red = m.server->addAgent(red);
    m.blue = m.server->addAgent(makeAgent(12000.0, 0.0, 0, k_carry_suit));
    EXPECT_TRUE(m.server->assignTeam(m.red, 1));
    EXPECT_TRUE(m.server->assignTeam(m.blue, 2));
    EXPECT_TRUE(tickUntilPhase(*m.server, MatchPhase::k_live, 10))
        << "test setup: the match must go live";
    return m;
}

// A duel on a flat map with team 2's flag stand under `a`, so `a` grabs it on spawning.
GameMap duelMapWithStandUnderA() {
    GameMap map = makeFlatMap();
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, -20000.0, 0.0, 0.0});
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 0.0, 0.0, 0.0});
    return map;
}

}  // namespace

TEST(GameServerPouchTest, AFlagCarrierIsRecordedWithTheEmptyPouch) {
    CtfPouchMatch m = startCtfPouchMatch();
    GameServer& server = *m.server;
    grabEnemyFlag(server, m.red);
    PlayerState const* carrier = liveAgent(server, m.red);
    ASSERT_NE(carrier, nullptr);
    ASSERT_EQ(carrier->live.arm.item, ArmItem::k_flag);
    // The record is written at the end of the tick, so aging by zero reads it back as written.
    auto const carried = server.carriedPouchFor(m.red, k_carry_suit, ArmItem::k_grenade);
    ASSERT_TRUE(carried.has_value());
    EXPECT_EQ(*carried,
              carriedArmPouch(ArmPouch{0, 0 * ns}, 0 * ns, k_carry_suit, ArmItem::k_grenade));
}

TEST(GameServerPouchTest, ACarrierWhoDiesWithTheFlagRespawnsFromZeroAgedByTheTimeDead) {
    CtfPouchMatch m = startCtfPouchMatch();
    GameServer& server = *m.server;
    ASSERT_GT(toNanos(armReloadNs(ArmItem::k_grenade)), 8 * k_tick_ns)
        << "test setup: the reload must outlast the few ticks around the death";
    grabEnemyFlag(server, m.red);
    killCarrier(server, m.red);
    for (int i = 0; i < 4 && liveAgent(server, m.red) != nullptr; ++i) server.tick();
    ASSERT_EQ(liveAgent(server, m.red), nullptr) << "test setup: the body must be pruned";

    auto const at_death = server.carriedPouchFor(m.red, k_carry_suit, ArmItem::k_grenade);
    ASSERT_TRUE(at_death.has_value());
    EXPECT_EQ(at_death->items_ready, 0) << "not the full pouch from before the grab";
    EXPECT_GT(at_death->refill_remaining, 0 * ns) << "the fresh refill runs while dead";

    int const ticks = static_cast<int>(toNanos(armReloadNs(ArmItem::k_grenade)) * 2 / k_tick_ns);
    for (int i = 0; i < ticks; ++i) server.tick();
    auto const later = server.carriedPouchFor(m.red, k_carry_suit, ArmItem::k_grenade);
    ASSERT_TRUE(later.has_value());
    EXPECT_EQ(*later, carriedArmPouch(*at_death, static_cast<std::int64_t>(ticks) * k_tick_ns * ns,
                                      k_carry_suit, ArmItem::k_grenade));
    EXPECT_GT(later->items_ready, 0) << "time dead refills from zero";

    PlayerState respawn = makeAgent(8000.0, 0.0, m.red, k_carry_suit);
    respawn.live.arm.item = ArmItem::k_grenade;
    server.resetAgent(m.red, respawn);
    PlayerState const* agent = liveAgent(server, m.red);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->live.arm.items_ready, later->items_ready);
    EXPECT_EQ(agent->live.arm.refill_remaining_ns, later->refill_remaining);
}

TEST(GameServerPouchTest, ADuelRoundEndRefillsTheSurvivorAndTheLosersRespawnStartsFull) {
    GameServer server(makeFlatMap(), Slice{}, 1024);
    server.setModeRules(instantDuelRules(2));  // two rounds, so the first end is not the match
    std::uint64_t const a = server.addAgent(emptyPouchDuelist(0.0));
    std::uint64_t const b = server.addAgent(emptyPouchDuelist(3000.0));
    server.joinQueue(a);
    server.joinQueue(b);
    server.tick();
    server.resetAgent(a, emptyPouchDuelist(0.0));
    server.resetAgent(b, emptyPouchDuelist(3000.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 8));
    ASSERT_TRUE(tickUntilKilled(server, a, b, 400));
    ASSERT_EQ(server.match().phase, MatchPhase::k_intermission);
    ASSERT_NE(liveAgent(server, a), nullptr) << "test setup: the duel winner keeps its body";

    expectFullPouch(server, a);
    EXPECT_FALSE(server.carriedPouchFor(b, k_carry_suit, ArmItem::k_grenade).has_value())
        << "the round end erases the loser's record";
    expectRespawnStartsFull(server, b, emptyPouchDuelist(3000.0));
}

// The duel rules with the slice_wars kind: a duel seeds no flags, so the round-based mode that
// seeds the team flags stands in for it to put a flag on the carrier's arm.
TEST(GameServerPouchTest, ALiveFlagCarrierKeepsItsFlagPouchAcrossARoundEnd) {
    GameServer server(duelMapWithStandUnderA(), Slice{}, 1024);
    ModeRules rules = instantDuelRules(2);
    rules.kind = ModeKind::k_slice_wars;
    server.setModeRules(rules);
    std::uint64_t const a = server.addAgent(emptyPouchDuelist(0.0));
    std::uint64_t const b = server.addAgent(emptyPouchDuelist(3000.0));
    server.joinQueue(a);
    server.joinQueue(b);
    server.tick();
    server.resetAgent(a, emptyPouchDuelist(0.0));
    server.resetAgent(b, emptyPouchDuelist(3000.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 8));
    server.tick();
    PlayerState const* carrier = liveAgent(server, a);
    ASSERT_NE(carrier, nullptr);
    ASSERT_EQ(carrier->live.arm.item, ArmItem::k_flag) << "test setup: a must carry b's flag";
    ArmPouch const flag_pouch{carrier->live.arm.items_ready, carrier->live.arm.refill_remaining_ns};

    ASSERT_TRUE(tickUntilKilled(server, a, b, 400));
    ASSERT_EQ(server.match().phase, MatchPhase::k_intermission);
    carrier = liveAgent(server, a);
    ASSERT_NE(carrier, nullptr);
    ASSERT_EQ(carrier->live.arm.item, ArmItem::k_flag)
        << "test setup: a still carries at the round end";
    EXPECT_EQ((ArmPouch{carrier->live.arm.items_ready, carrier->live.arm.refill_remaining_ns}),
              flag_pouch);
}

TEST(GameServerPouchTest, ASliceWarsRoundEndLeavesBothRespawnsFull) {
    GameServer server = sliceWarsServer(sliceWarsValidMap(), 2048);
    ModeRules rules = rulesFor(ModeKind::k_slice_wars);
    rules.warmup_s = 0;
    rules.intermission_s = 0;
    server.setModeRules(rules);
    auto duelist = [](double x_mm) {
        PlayerState p = sliceWarsDuelist(x_mm, 0.0);
        p.live.arm.item = ArmItem::k_grenade;
        p.live.arm.items_ready = 0;
        return p;
    };
    std::uint64_t const a = server.addAgent(duelist(-5000.0));
    std::uint64_t const b = server.addAgent(duelist(5000.0));
    server.joinQueue(a);
    server.joinQueue(b);
    server.tick();
    server.resetAgent(a, duelist(-5000.0));
    server.resetAgent(b, duelist(5000.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 8));
    ASSERT_TRUE(sliceWarsTickUntilKilled(
        server, a, b, Vec3Point<ExactLength>{5000 * mm, 0 * mm, 1500 * mm}, 400));
    ASSERT_EQ(liveAgent(server, a), nullptr) << "test setup: the reset takes both bodies";

    expectRespawnStartsFull(server, a, duelist(-5000.0));
    expectRespawnStartsFull(server, b, duelist(5000.0));
}

TEST(GameServerPouchTest, ANewLadderMatchStartsBothDuelistsFull) {
    GameServer server(makeFlatMap(), Slice{}, 1024);
    server.setModeRules(instantDuelRules(1));  // one round decides the match
    std::uint64_t const a = server.addAgent(emptyPouchDuelist(0.0));
    std::uint64_t const b = server.addAgent(emptyPouchDuelist(3000.0));
    server.joinQueue(a);
    server.joinQueue(b);
    server.tick();
    server.resetAgent(a, emptyPouchDuelist(0.0));
    server.resetAgent(b, emptyPouchDuelist(3000.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 8));
    ASSERT_TRUE(tickUntilKilled(server, a, b, 400));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_warmup, 8));
    server.tick();  // warmup promotes the next pairing

    expectRespawnStartsFull(server, a, emptyPouchDuelist(0.0));
    expectRespawnStartsFull(server, b, emptyPouchDuelist(3000.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 8));
    expectFullPouch(server, a);
    expectFullPouch(server, b);
}

TEST(GameServerPouchTest, ResetWorldLeavesTheGivenPouchesAsGiven) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const a = server.addAgent(spentGrenadier(0.0));
    server.tick();
    WorldState fresh;
    fresh.agents = {spentGrenadier(0.0, a)};
    server.resetWorld(makeFlatMap(), fresh);
    PlayerState const* agent = liveAgent(server, a);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(agent->live.arm.items_ready, 1) << "resetWorld clears records, it refills nobody";
}

namespace {

// A CTF match with a real warmup, clock and intermission, so each phase change is observable.
CtfPouchMatch ctfPouchMatchInWarmup(std::uint32_t warmup_s, std::uint32_t time_limit_s,
                                    std::uint32_t intermission_s) {
    GameMap map = makeFlatMap();
    map.objectives.push_back(
        MapObjective{ObjectiveKind::k_flag_stand, 1, k_stand_1_x_mm, 0.0, 0.0});
    map.objectives.push_back(
        MapObjective{ObjectiveKind::k_flag_stand, 2, k_stand_2_x_mm, 0.0, 0.0});
    CtfPouchMatch m;
    m.server = std::make_unique<GameServer>(map, Slice{}, 64);
    ModeRules rules = rulesFor(ModeKind::k_ctf);
    rules.warmup_s = warmup_s;
    rules.time_limit_s = time_limit_s;
    rules.intermission_s = intermission_s;
    rules.score_limit = 10;
    rules.overtime_min = 0;
    m.server->setModeRules(rules);
    PlayerState red = makeAgent(8000.0, 0.0, 0, k_carry_suit);
    red.live.arm.item = ArmItem::k_grenade;
    red.live.arm.items_ready = 0;
    m.red = m.server->addAgent(red);
    m.blue = m.server->addAgent(makeAgent(12000.0, 0.0, 0, k_carry_suit));
    m.server->tick();  // records red's empty pouch
    EXPECT_TRUE(m.server->assignTeam(m.red, 1));
    EXPECT_TRUE(m.server->assignTeam(m.blue, 2));
    // A team switch takes the body; the respawn takes red's empty record back.
    PlayerState respawn = red;
    respawn.spawn.agent_id = m.red;
    m.server->resetAgent(m.red, respawn);
    m.server->resetAgent(m.blue, makeAgent(12000.0, 0.0, m.blue, k_carry_suit));
    return m;
}

std::int64_t seconds(std::uint32_t s) { return static_cast<std::int64_t>(s) * k_second_ns; }

}  // namespace

TEST(GameServerPouchTest, BeginRoundRefillsALiveAgentThatWarmedUpSpent) {
    ASSERT_GE(armCapacity(k_carry_suit, ArmItem::k_grenade), 2);
    ASSERT_GT(toNanos(armReloadNs(ArmItem::k_grenade)), seconds(1))
        << "test setup: warmup alone must not refill the pouch";
    CtfPouchMatch m = ctfPouchMatchInWarmup(1, 3600, 0);
    GameServer& server = *m.server;
    ASSERT_EQ(server.match().phase, MatchPhase::k_warmup);
    PlayerState const* red = liveAgent(server, m.red);
    ASSERT_NE(red, nullptr);
    ASSERT_LT(red->live.arm.items_ready, armCapacity(k_carry_suit, ArmItem::k_grenade));

    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 400));
    expectFullPouch(server, m.red);
}

TEST(GameServerPouchTest, ABoundaryRefillIsTrimmedByTheOwnersLivePlacedMines) {
    GameServer server(makeFlatMap(), Slice{}, 1024);
    server.setModeRules(instantDuelRules(2));
    auto mine_duelist = [](double x_mm) {
        PlayerState p = withMineArm(makeDuelist(x_mm));
        p.live.arm.items_ready = 0;
        return p;
    };
    std::uint64_t const a = server.addAgent(mine_duelist(0.0));
    std::uint64_t const b = server.addAgent(emptyPouchDuelist(3000.0));
    server.joinQueue(a);
    server.joinQueue(b);
    server.tick();
    server.resetAgent(a, mine_duelist(0.0));
    server.resetAgent(b, emptyPouchDuelist(3000.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 8));
    PlayerState const* agent = liveAgent(server, a);
    ASSERT_NE(agent, nullptr);
    int const capacity = armCapacity(agent->spawn.suit_type, agent->live.arm.item);
    ASSERT_GE(capacity, 3) << "test setup: the suit must carry three mines";
    ASSERT_NE(server.addDeployable(farAwayOwnedMine(a, 80'000.0)), 0u);
    ASSERT_NE(server.addDeployable(farAwayOwnedMine(a, 90'000.0)), 0u);

    ASSERT_TRUE(tickUntilKilled(server, a, b, 400));
    ASSERT_EQ(server.match().phase, MatchPhase::k_intermission);
    int live_mines = 0;
    for (DeployableState const& d : server.state().deployables) {
        if (d.spawn.owner == a) ++live_mines;
    }
    ASSERT_GT(live_mines, 0) << "test setup: the mines must outlive the round end";
    agent = liveAgent(server, a);
    ASSERT_NE(agent, nullptr);
    EXPECT_EQ(static_cast<int>(agent->live.arm.items_ready), capacity - live_mines);
    EXPECT_EQ(agent->live.arm.refill_remaining_ns, 0 * ns);
}

TEST(GameServerPouchTest, ACtfMatchEndIsNoBoundaryButItsIntermissionToWarmupIs) {
    CtfPouchMatch m = ctfPouchMatchInWarmup(0, 1, 1);
    GameServer& server = *m.server;
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 10));
    // Spend red's pouch inside the live match: respawn it on a mine arm with two live mines out,
    // then take the mines away, so its pouch sits two short of full.
    PlayerState mine_red = withMineArm(makeAgent(8000.0, 0.0, m.red, k_carry_suit));
    ArmItem const mine = mine_red.live.arm.item;
    int const capacity = armCapacity(k_carry_suit, mine);
    ASSERT_GE(capacity, 2);
    ASSERT_GT(toNanos(armReloadNs(mine)), seconds(2))
        << "test setup: the clock and intermission alone must not refill the pouch";
    std::uint64_t const m1 = server.addDeployable(farAwayOwnedMine(m.red, 80'000.0));
    std::uint64_t const m2 = server.addDeployable(farAwayOwnedMine(m.red, 90'000.0));
    ASSERT_NE(m1, 0u);
    ASSERT_NE(m2, 0u);
    server.resetAgent(m.red, mine_red);
    ASSERT_TRUE(server.removeDeployable(m1));
    ASSERT_TRUE(server.removeDeployable(m2));
    ASSERT_EQ(server.match().phase, MatchPhase::k_live);

    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_intermission, 200));
    PlayerState const* red = liveAgent(server, m.red);
    ASSERT_NE(red, nullptr) << "test setup: red keeps its body into the intermission";
    EXPECT_LT(static_cast<int>(red->live.arm.items_ready), capacity)
        << "a continuous match's end refills nobody";
    EXPECT_TRUE(server.carriedPouchFor(m.red, k_carry_suit, mine).has_value())
        << "a continuous match's end erases no record";

    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_warmup, 200));
    ASSERT_NE(liveAgent(server, m.red), nullptr) << "test setup: red keeps its body into warmup";
    expectFullPouch(server, m.red);
}
TEST(GameServerTest, AJumpPressedWithTheJetHeldLiftsASettledAgentOffTheFloor) {
    GameServer server(flatFloor(), Slice{}, 128);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 0.0));
    int t = 1;
    for (; t <= 100; ++t) {
        PlayerInputState idle;
        idle.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * k_tick_ns);
        server.setInput(id, idle);
        server.tick();
    }
    PlayerState const* settled = nullptr;
    for (PlayerState const& a : server.state().agents)
        if (a.spawn.agent_id == id) settled = &a;
    ASSERT_NE(settled, nullptr);
    ASSERT_TRUE(settled->live.body.grounded);
    ASSERT_LE(settled->live.body.jump_cooldown_remaining, 0 * ns);

    PlayerInputState in;
    in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * k_tick_ns);
    in.intents.jump_pressed = true;
    in.controls.jet_held = true;
    in.controls.thrust_z = 1;
    server.setInput(id, in);
    server.tick();
    PlayerState const* after = nullptr;
    for (PlayerState const& a : server.state().agents)
        if (a.spawn.agent_id == id) after = &a;
    ASSERT_NE(after, nullptr);
    EXPECT_FALSE(after->live.body.grounded);
    EXPECT_EQ(after->live.body.jump_cooldown_remaining, k_jump_min_interval);
}

// -- setZoneOwners: the tutor opens and closes spawn spots between ticks ------------------------

// A roam server over the slice-wars fixture map (three linked capture zones, authored neutral).
GameServer roamZoneServer() {
    GameServer server = sliceWarsServer(sliceWarsValidMap(), 64);
    server.setModeRules(rulesFor(ModeKind::k_roam));
    return server;
}

TEST(GameServerSetZoneOwnersTest, AValidVectorOnARoamServerIsApplied) {
    GameServer server = roamZoneServer();
    std::vector<std::uint8_t> const owners{k_zone_closed, 2, 0};
    ASSERT_TRUE(server.setZoneOwners(owners));
    EXPECT_EQ(server.zoneOwners(), owners);
    EXPECT_EQ(server.matchStateData().zone_owners, owners);
}

TEST(GameServerSetZoneOwnersTest, AClosedZoneRefusesPicksInItsLinkedSpawnZone) {
    GameServer server = roamZoneServer();
    // The centres of team 1's spawn zones linked to zones[1] and zones[0].
    auto team1_centre = [&server](std::int32_t zone) {
        for (SpawnZone const& s : server.map().spawn_zones) {
            if (s.team_id == 1 && s.zone_index == zone) return s.footprint;
        }
        ADD_FAILURE() << "fixture has no team-1 spawn zone for zone " << zone;
        return PlanShape{};
    };
    PlanShape const closing = team1_centre(1);
    PlanShape const open = team1_centre(0);
    auto refusal = [&server](PlanShape const& at) {
        return spawnPickRefusal(server.map(), 1, server.zoneOwners(), at.center_x_mm,
                                at.center_y_mm, {}, 0.0);
    };
    ASSERT_EQ(refusal(closing), SpawnPickRefusal::k_none)
        << "test setup: the authored owners must accept the point";
    ASSERT_TRUE(server.setZoneOwners({0, k_zone_closed, 0}));
    EXPECT_EQ(refusal(closing), SpawnPickRefusal::k_outside_zone);
    EXPECT_EQ(refusal(open), SpawnPickRefusal::k_none) << "an open zone's spawn zone still accepts";
}

TEST(GameServerSetZoneOwnersTest, SetModeRulesAfterwardsRestoresTheAuthoredOwners) {
    GameServer server = roamZoneServer();
    std::vector<std::uint8_t> const authored = server.zoneOwners();
    ASSERT_TRUE(server.setZoneOwners({k_zone_closed, k_zone_closed, k_zone_closed}));
    server.setModeRules(rulesFor(ModeKind::k_roam));
    EXPECT_EQ(server.zoneOwners(), authored);
}

TEST(GameServerSetZoneOwnersTest, AWrongSizeIsRejectedAndChangesNothing) {
    GameServer server = roamZoneServer();
    std::vector<std::uint8_t> const before = server.zoneOwners();
    EXPECT_FALSE(server.setZoneOwners({k_zone_closed, k_zone_closed}));
    EXPECT_EQ(server.zoneOwners(), before);
    EXPECT_FALSE(server.setZoneOwners({k_zone_closed, k_zone_closed, k_zone_closed, 0}));
    EXPECT_EQ(server.zoneOwners(), before);
    EXPECT_EQ(server.matchStateData().zone_owners, before);
}

TEST(GameServerSetZoneOwnersTest, AnEntryAboveMaxTeamsThatIsNotClosedIsRejected) {
    GameServer server = roamZoneServer();
    std::vector<std::uint8_t> const before = server.zoneOwners();
    EXPECT_FALSE(server.setZoneOwners({0, static_cast<std::uint8_t>(k_max_teams + 1), 0}));
    EXPECT_EQ(server.zoneOwners(), before);
    EXPECT_TRUE(server.setZoneOwners({0, k_max_teams, 0})) << "k_max_teams itself is in range";
}

TEST(GameServerSetZoneOwnersTest, SliceWarsRejectsAndKeepsItsFront) {
    GameServer server = sliceWarsServer(sliceWarsValidMap(), 64);
    server.setModeRules(rulesFor(ModeKind::k_slice_wars));
    std::vector<std::uint8_t> const before = server.zoneOwners();
    ASSERT_FALSE(before.empty()) << "test setup: slice wars must own the zones";
    EXPECT_FALSE(server.setZoneOwners({0, 0, 0}));
    EXPECT_EQ(server.zoneOwners(), before);
}

// -- Match and map stats over scripted CTF and duel play ----------------------------

// A two-stand CTF server at score limit 1 with no warmup: team 1's stand at x = 0, team 2's at
// x = 20000. `carrier` (team 2) stands between them; `ally` (team 2) waits far off.
struct CtfStats {
    GameServer server;
    std::uint64_t carrier = 0;
    std::uint64_t ally = 0;
    static GameMap ctfMap() {
        GameMap map = makeFlatMap();
        map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 0.0, 0.0, 0.0});
        map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 20000.0, 0.0, 0.0});
        return map;
    }
    CtfStats() : server(ctfMap(), Slice{}, 64) {
        ModeRules rules = rulesFor(ModeKind::k_ctf);
        rules.score_limit = 1;
        rules.warmup_s = 0;
        rules.time_limit_s = 0;
        rules.intermission_s = 0;
        server.setModeRules(rules);
        carrier = server.addAgent(makeAgent(10000.0, 0.0));
        ally = server.addAgent(makeAgent(10000.0, 30000.0));
        EXPECT_TRUE(server.assignTeam(carrier, 2));
        EXPECT_TRUE(server.assignTeam(ally, 2));
    }
    void goLive() {
        for (int t = 0; t < 50 && server.match().phase != MatchPhase::k_live; ++t) server.tick();
        ASSERT_EQ(server.match().phase, MatchPhase::k_live);
        server.tick();  // one step that began live
    }
    void moveTo(std::uint64_t id, double x_mm) {
        for (PlayerState p : server.state().agents) {
            if (p.spawn.agent_id != id) continue;
            p.live.body.position =
                Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)), 0 * mm, 0 * mm};
            p.live.body.prev_position = p.live.body.position;
            server.resetAgent(id, p);
        }
    }
    void grab() {
        moveTo(carrier, 0.0);
        server.tick();
        ASSERT_TRUE(flagIndexHeldBy(server.state().flags, carrier).has_value());
    }
    std::vector<MatchSummary> capture() {
        moveTo(carrier, 20000.0);
        server.tick();
        return server.matchSummaries();
    }
};

TEST(GameServerMatchStatsTest, ACtfCaptureLimitGivesOneMapSummaryWithTheCaptureInTheRows) {
    CtfStats f;
    f.goLive();
    f.grab();
    std::vector<MatchSummary> const summaries = f.capture();
    ASSERT_EQ(summaries.size(), 1u);
    MatchSummary const& s = summaries[0];
    EXPECT_EQ(s.kind, MatchSummaryKind::k_map);
    EXPECT_EQ(s.mode, ModeKind::k_ctf);
    EXPECT_EQ(s.winner_team, 2);
    EXPECT_EQ(s.team_scores, f.server.teamScores());
    auto const row = std::find_if(s.rows.begin(), s.rows.end(),
                                  [&](SummaryRow const& r) { return r.agent_id == f.carrier; });
    ASSERT_NE(row, s.rows.end());
    EXPECT_EQ(row->base.captures, 1);
    EXPECT_EQ(row->stats.grabs, 1);
    EXPECT_EQ(row->team_id, 2);
    auto const fastest = std::find_if(s.awards.begin(), s.awards.end(), [](Award const& a) {
        return a.kind == AwardKind::k_fastest_grab;
    });
    ASSERT_NE(fastest, s.awards.end());
    EXPECT_EQ(fastest->agent_id, f.carrier);
    EXPECT_TRUE(f.server.matchStats().map.base.empty());
    EXPECT_TRUE(f.server.matchStats().map.rows.empty());
}

TEST(GameServerMatchStatsTest, TheMatchTableIsEmptyAgainWhenTheNextMatchGoesLive) {
    CtfStats f;
    f.goLive();
    f.grab();
    ASSERT_EQ(f.capture().size(), 1u);
    ASSERT_FALSE(f.server.matchStats().match.rows.empty()) << "setup: the grab is recorded";
    bool left_live = false;
    bool live_again = false;
    for (int t = 0; t < 400 && !live_again; ++t) {
        f.server.tick();
        left_live = left_live || f.server.match().phase != MatchPhase::k_live;
        live_again = left_live && f.server.match().phase == MatchPhase::k_live;
    }
    ASSERT_TRUE(live_again);
    for (auto const& [id, row] : f.server.matchStats().match.rows) EXPECT_EQ(row.grabs, 0) << id;
    for (auto const& [id, row] : f.server.matchStats().match.base) {
        EXPECT_EQ(row.captures, 0) << id;
    }
}

TEST(GameServerMatchStatsTest, ALivePhaseStartClearsEveryLifeRecord) {
    CtfStats f;
    f.goLive();
    f.grab();
    ASSERT_EQ(f.capture().size(), 1u);
    ASSERT_TRUE(f.server.matchStats().memory.lives.contains(f.carrier))
        << "setup: the carrier's life is remembered";
    bool left_live = false;
    bool live_again = false;
    for (int t = 0; t < 400 && !live_again; ++t) {
        f.server.tick();
        left_live = left_live || f.server.match().phase != MatchPhase::k_live;
        live_again = left_live && f.server.match().phase == MatchPhase::k_live;
    }
    ASSERT_TRUE(live_again);
    EXPECT_TRUE(f.server.matchStats().memory.lives.empty());
    EXPECT_TRUE(f.server.matchStats().memory.damage_windows.empty());
    for (auto const& t : f.server.matchStats().memory.last_grab_by_team) EXPECT_FALSE(t);
}

TEST(GameServerMatchStatsTest, SetModeRulesEmptiesBothTablesAndTheMemory) {
    CtfStats f;
    f.goLive();
    f.grab();
    ASSERT_FALSE(f.server.matchStats().match.rows.empty()) << "setup";
    f.server.setModeRules(f.server.modeRules());
    MatchStatsTracker const& t = f.server.matchStats();
    EXPECT_TRUE(t.match.base.empty());
    EXPECT_TRUE(t.match.rows.empty());
    EXPECT_TRUE(t.map.base.empty());
    EXPECT_TRUE(t.map.rows.empty());
    EXPECT_TRUE(t.memory.lives.empty());
    EXPECT_TRUE(t.memory.rounds.empty());
    EXPECT_TRUE(t.memory.damage_windows.empty());
    for (FlagRun const& run : t.memory.flag_runs) {
        EXPECT_FALSE(run.stand_grab_tick.has_value());
        EXPECT_TRUE(run.carriers.empty());
    }
    for (auto const& g : t.memory.last_grab_by_team) EXPECT_FALSE(g);
    for (auto const& g : t.memory.last_grab_of_team) EXPECT_FALSE(g);
}

// An FFA (team_count 0) with two players, live before anything happens.
struct FfaStats {
    GameServer server{makeFlatMap(), Slice{}, 512};
    std::uint64_t a = 0;
    std::uint64_t b = 0;
    explicit FfaStats(std::int32_t score_limit, std::int32_t time_limit_s) {
        ModeRules rules = rulesFor(ModeKind::k_ffa);
        rules.scoring = ScoringKind::k_kills;
        rules.life = LifeKind::k_continuous;
        rules.score_limit = score_limit;
        rules.time_limit_s = time_limit_s;
        rules.warmup_s = 0;
        rules.intermission_s = 5;
        server.setModeRules(rules);
        a = server.addAgent(makeDuelist(0.0));
        b = server.addAgent(makeDuelist(3000.0));
        EXPECT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 50));
        server.tick();
    }
};

std::optional<MatchEventData> matchEndOf(GameServer const& server) {
    for (MatchEventData const& e : server.matchEvents()) {
        if (e.kind == MatchEventKind::k_match_end) return e;
    }
    return std::nullopt;
}

TEST(GameServerMatchStatsTest, ATeamlessMatchEndNamesTheTopScorer) {
    FfaStats f(1, 0);
    ASSERT_TRUE(tickUntilKilled(f.server, f.a, f.b, 400));
    std::optional<MatchEventData> const end = matchEndOf(f.server);
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->subject_agent, f.a);
    EXPECT_EQ(end->winner_team, 0);
    ASSERT_EQ(f.server.matchSummaries().size(), 1u);
    EXPECT_EQ(f.server.matchSummaries()[0].winner_agent, f.a);
    EXPECT_EQ(f.server.matchSummaries()[0].winner_team, 0);
}

TEST(GameServerMatchStatsTest, ATeamlessMatchEndWithASharedTopScoreIsADraw) {
    FfaStats f(0, 1);
    std::optional<MatchEventData> end;
    for (int t = 0; t < 300 && !end; ++t) {
        f.server.tick();
        end = matchEndOf(f.server);
    }
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->subject_agent, 0u);
    EXPECT_EQ(end->winner_team, 0);
    ASSERT_EQ(f.server.matchSummaries().size(), 1u);
    EXPECT_FALSE(f.server.matchSummaries()[0].winner_agent.has_value());
}

// Fires `shooter`'s chaingun at the point `aim_x_mm` on the y = 0 line for `ticks` ticks, or
// until `victim` has no body when `victim` is set; then stops firing.
void fireAt(GameServer& server, std::uint64_t shooter, double aim_x_mm, int ticks,
            std::optional<std::uint64_t> victim = std::nullopt) {
    PlayerInputState in;
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    in.controls.fire_held = true;
    in.controls.aim_target =
        Vec3Point<ExactLength>{static_cast<std::int64_t>(aim_x_mm) * mm, 0 * mm, 1500 * mm};
    for (int t = 0; t < ticks; ++t) {
        in.controls.tick = server.state().tick;
        server.setInput(shooter, in);
        server.tick();
        if (victim && !hasAgent(server.state(), *victim)) break;
    }
    server.setInput(shooter, PlayerInputState{});
}

std::int64_t ffaScoreOf(GameServer const& server, std::uint64_t id) {
    StatsTable const& base = server.matchStats().match.base;
    auto const it = base.find(id);
    if (it == base.end()) return 0;
    return scoreFor(it->second.kills, it->second.damage_dealt, it->second.captures,
                    it->second.returns, scoreWeightsFor(ScoringKind::k_kills));
}

TEST(GameServerMatchStatsTest, ATeamlessScoreLimitEndNamesTheKillerOverAHigherTopScorer) {
    GameServer server{makeFlatMap(), Slice{}, 512};
    ModeRules rules = rulesFor(ModeKind::k_ffa);
    rules.score_limit = 1;
    rules.time_limit_s = 0;
    rules.warmup_s = 0;
    rules.intermission_s = 5;
    server.setModeRules(rules);
    std::uint64_t const killer = server.addAgent(makeDuelist(-3000.0));
    std::uint64_t const damager = server.addAgent(makeDuelist(0.0));
    PlayerState sponge = makeDuelist(3000.0);
    sponge.live.vitals.armor = 1'000'000'000;
    std::uint64_t const target = server.addAgent(sponge);
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 50));
    server.tick();

    // The damager piles up damage dealt (no kill) until a kill would not outscore it.
    for (int round = 0; round < 200 && ffaScoreOf(server, damager) <= 300; ++round) {
        fireAt(server, damager, 3000.0, 100);
    }
    ASSERT_GT(ffaScoreOf(server, damager), 300);
    ASSERT_TRUE(hasAgent(server.state(), target));
    ASSERT_EQ(server.match().phase, MatchPhase::k_live);

    std::optional<MatchEventData> end;
    PlayerInputState in;
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    in.controls.fire_held = true;
    in.controls.aim_target = Vec3Point<ExactLength>{0 * mm, 0 * mm, 1500 * mm};
    for (int t = 0; t < 400 && !end; ++t) {
        in.controls.tick = server.state().tick;
        server.setInput(killer, in);
        server.tick();
        end = matchEndOf(server);
    }
    ASSERT_TRUE(end.has_value());
    ASSERT_GT(ffaScoreOf(server, damager), ffaScoreOf(server, killer))
        << "the top scorer alone would name the damager";
    EXPECT_EQ(end->subject_agent, killer);
    EXPECT_EQ(end->winner_team, 0);
    ASSERT_EQ(server.matchSummaries().size(), 1u);
    EXPECT_EQ(server.matchSummaries()[0].winner_agent, killer);
}

TEST(GameServerMatchStatsTest, TheEgoReachingATeamlessScoreLimitIsTheWinnerOverAHigherTopScorer) {
    WorldState initial;
    initial.agents = {makeDuelist(-3000.0)};
    initial.agents[0].spawn.agent_id = k_ego_agent_id;
    GameServer server{makeFlatMap(), initial, 512};
    ModeRules rules = rulesFor(ModeKind::k_ffa);
    rules.score_limit = 1;
    rules.time_limit_s = 0;
    rules.warmup_s = 0;
    rules.intermission_s = 5;
    server.setModeRules(rules);
    std::uint64_t const damager = server.addAgent(makeDuelist(0.0));
    PlayerState sponge = makeDuelist(3000.0);
    sponge.live.vitals.armor = 1'000'000'000;
    std::uint64_t const target = server.addAgent(sponge);
    ASSERT_NE(damager, k_ego_agent_id);
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 50));
    server.tick();

    for (int round = 0; round < 200 && ffaScoreOf(server, damager) <= 300; ++round) {
        fireAt(server, damager, 3000.0, 100);
    }
    ASSERT_GT(ffaScoreOf(server, damager), 300);
    ASSERT_TRUE(hasAgent(server.state(), target));
    ASSERT_EQ(server.match().phase, MatchPhase::k_live);

    std::optional<MatchEventData> end;
    PlayerInputState in;
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    in.controls.fire_held = true;
    in.controls.aim_target = Vec3Point<ExactLength>{0 * mm, 0 * mm, 1500 * mm};
    for (int t = 0; t < 400 && !end; ++t) {
        in.controls.tick = server.state().tick;
        server.setInput(k_ego_agent_id, in);
        server.tick();
        end = matchEndOf(server);
    }
    ASSERT_TRUE(end.has_value());
    ASSERT_GT(ffaScoreOf(server, damager), ffaScoreOf(server, k_ego_agent_id))
        << "the top scorer alone would name the damager";
    EXPECT_EQ(end->subject_agent, k_ego_agent_id);
    EXPECT_EQ(end->winner_team, 0);
    ASSERT_EQ(server.matchSummaries().size(), 1u);
    EXPECT_EQ(server.matchSummaries()[0].winner_agent, k_ego_agent_id);
}

TEST(GameServerMatchStatsTest, ATeamlessTimeLimitEndNamesTheTopScorer) {
    FfaStats f(0, 2);
    ASSERT_TRUE(tickUntilKilled(f.server, f.a, f.b, 400));
    ASSERT_EQ(f.server.match().phase, MatchPhase::k_live);
    std::optional<MatchEventData> end;
    for (int t = 0; t < 400 && !end; ++t) {
        f.server.tick();
        end = matchEndOf(f.server);
    }
    ASSERT_TRUE(end.has_value());
    EXPECT_EQ(end->subject_agent, f.a);
    EXPECT_EQ(end->winner_team, 0);
}

TEST(GameServerMatchStatsTest, AUidReconnectFoldsTheDepartedRowsIntoTheSurvivor) {
    CtfStats f;
    f.server.setAgentUid(f.carrier, 555);
    f.goLive();
    f.grab();
    std::uint64_t const old_id = f.carrier;
    f.server.removeAgent(old_id);
    std::uint64_t const new_id = f.server.addAgent(makeAgent(10000.0, -30000.0));
    f.server.setAgentUid(new_id, 555);
    for (MatchStatsTable const* table :
         {&f.server.matchStats().match, &f.server.matchStats().map}) {
        EXPECT_FALSE(table->rows.contains(old_id));
        ASSERT_TRUE(table->rows.contains(new_id));
        EXPECT_EQ(table->rows.at(new_id).grabs, 1);
    }
}

TEST(GameServerMatchStatsTest, ADuelSetEndGivesAMatchSummaryWithoutAwardsAndKeepsTheMapTable) {
    GameServer server(makeFlatMap(), Slice{}, 512);
    ModeRules rules = instantDuelRules(1);
    server.setModeRules(rules);
    std::uint64_t const a = server.addAgent(makeDuelist(0.0));
    std::uint64_t const b = server.addAgent(makeDuelist(3000.0));
    server.joinQueue(a);
    server.joinQueue(b);
    server.tick();
    server.resetAgent(a, makeDuelist(0.0));
    server.resetAgent(b, makeDuelist(3000.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 4));
    std::vector<MatchSummary> summaries;
    PlayerInputState in;
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    in.controls.fire_held = true;
    in.controls.aim_target = Vec3Point<ExactLength>{3000 * mm, 0 * mm, 1500 * mm};
    for (int t = 0; t < 400 && summaries.empty(); ++t) {
        in.controls.tick = server.state().tick;
        server.setInput(a, in);
        server.tick();
        summaries = server.matchSummaries();
    }
    ASSERT_EQ(summaries.size(), 1u);
    EXPECT_EQ(summaries[0].kind, MatchSummaryKind::k_match);
    EXPECT_EQ(summaries[0].mode, ModeKind::k_duel);
    EXPECT_EQ(summaries[0].winner_agent, a);
    EXPECT_TRUE(summaries[0].awards.empty());
    auto const& map_base = server.matchStats().map.base;
    ASSERT_TRUE(map_base.contains(a)) << "the map table outlives a set";
    EXPECT_GE(map_base.at(a).kills, 1);
}

// ============================================================================
// k_lives spawn gate, forfeit, isDuelist, map summaries
// ============================================================================

// A live k_lives match: `a` on team 1, `b` and `c` on team 2, `lives` per team.
struct LivesMatch {
    GameServer server{makeFlatMap(), Slice{}, 512};
    std::uint64_t a = 0;
    std::uint64_t b = 0;
    std::uint64_t c = 0;

    explicit LivesMatch(std::uint32_t lives, std::int32_t warmup_s = 0) {
        ModeRules rules = rulesFor(ModeKind::k_tdm);
        EXPECT_EQ(rules.scoring, ScoringKind::k_lives);
        rules.score_limit = lives;
        rules.warmup_s = warmup_s;
        rules.time_limit_s = 0;
        server.setModeRules(rules);
        a = server.addAgent(makeAgent(0.0, 0.0));
        b = server.addAgent(makeAgent(3000.0, 0.0));
        c = server.addAgent(makeAgent(6000.0, 0.0));
        EXPECT_TRUE(server.assignTeam(a, 1));
        EXPECT_TRUE(server.assignTeam(b, 2));
        EXPECT_TRUE(server.assignTeam(c, 2));
        for (std::uint64_t const id : {a, b, c}) {
            if (!hasAgent(server.state(), id)) server.resetAgent(id, makeAgent(0.0, 0.0));
        }
        server.tick();
    }
};

TEST(GameServerLivesTest, AnAgentOfATeamOutOfLivesGetsNoBodyInLive) {
    LivesMatch f(1);
    ASSERT_EQ(f.server.match().phase, MatchPhase::k_live);
    ASSERT_TRUE(f.server.killAgent(f.b));
    f.server.tick();
    ASSERT_EQ(f.server.match().phase, MatchPhase::k_live) << "c still stands for team 2";
    ASSERT_EQ(f.server.teamScores()[2], 0);

    std::optional<SpawnRefusal> const refusal =
        f.server.spawnRefusalFor(f.b, f.server.teamOf(f.b), suit::SuitType::k_light);
    ASSERT_TRUE(refusal.has_value());
    EXPECT_EQ(refusal->team_id, 2);
    f.server.resetAgent(f.b, makeAgent(3000.0, 0.0));
    EXPECT_FALSE(hasAgent(f.server.state(), f.b));
}

TEST(GameServerLivesTest, ALivingAgentOfATeamOutOfLivesMayStillBeReset) {
    LivesMatch f(1);
    ASSERT_TRUE(f.server.killAgent(f.b));
    f.server.tick();
    ASSERT_EQ(f.server.teamScores()[2], 0);
    EXPECT_FALSE(
        f.server.spawnRefusalFor(f.c, f.server.teamOf(f.c), suit::SuitType::k_light).has_value());
    f.server.resetAgent(f.c, makeAgent(9000.0, 0.0));
    EXPECT_TRUE(hasAgent(f.server.state(), f.c));
}

TEST(GameServerLivesTest, WarmupNeverRefusesABody) {
    LivesMatch f(0, 600);  // zero lives, but the match is still in warmup
    ASSERT_EQ(f.server.match().phase, MatchPhase::k_warmup);
    ASSERT_TRUE(f.server.killAgent(f.b));
    f.server.tick();
    EXPECT_FALSE(
        f.server.spawnRefusalFor(f.b, f.server.teamOf(f.b), suit::SuitType::k_light).has_value());
    f.server.resetAgent(f.b, makeAgent(3000.0, 0.0));
    EXPECT_TRUE(hasAgent(f.server.state(), f.b));
}

// Suit caps through resetAgent: team 2 holds b and c (n = 2); medium two thirds (cap 2), heavy
// one third (cap 1). The thirds are set here, not read from the tdm preset.
struct CappedLivesMatch : LivesMatch {
    CappedLivesMatch() : LivesMatch(50) {
        ModeRules rules = server.match().rules;
        rules.suit_cap_thirds = {3, 2, 1};
        server.setModeRules(rules);
        server.tick();
    }
    [[nodiscard]] std::optional<suit::SuitType> suitOf(std::uint64_t id) const {
        for (PlayerState const& p : server.state().agents) {
            if (p.spawn.agent_id == id) return p.spawn.suit_type;
        }
        return std::nullopt;
    }
};

TEST(GameServerSuitCapTest, AResetOverTheTeamsSuitCapChangesNothing) {
    CappedLivesMatch f;
    f.server.resetAgent(f.b, makeAgent(3000.0, 0.0, 0, suit::SuitType::k_heavy));
    ASSERT_EQ(f.suitOf(f.b), suit::SuitType::k_heavy) << "b alone takes the one heavy slot";
    ASSERT_EQ(f.suitOf(f.c), suit::SuitType::k_light);

    std::optional<SpawnRefusal> const refusal =
        f.server.spawnRefusalFor(f.c, 2, suit::SuitType::k_heavy);
    ASSERT_TRUE(refusal.has_value());
    EXPECT_EQ(refusal->kind, SpawnRefusalKind::k_suit_full);
    EXPECT_EQ(refusal->team_id, 2);
    EXPECT_EQ(refusal->suit, suit::SuitType::k_heavy);
    EXPECT_EQ(refusal->cap, suitCap(1, 2));

    EXPECT_FALSE(f.server.resetAgent(f.c, makeAgent(6000.0, 0.0, 0, suit::SuitType::k_heavy)))
        << "a spawn refusal stores nothing";
    EXPECT_EQ(f.suitOf(f.c), suit::SuitType::k_light) << "the refused reset leaves c as it was";
}

TEST(GameServerSuitCapTest, AResetOneBelowTheCapIsAllowed) {
    CappedLivesMatch f;
    f.server.resetAgent(f.b, makeAgent(3000.0, 0.0, 0, suit::SuitType::k_medium));
    ASSERT_EQ(f.suitOf(f.b), suit::SuitType::k_medium);
    EXPECT_FALSE(f.server.spawnRefusalFor(f.c, 2, suit::SuitType::k_medium).has_value());
    f.server.resetAgent(f.c, makeAgent(6000.0, 0.0, 0, suit::SuitType::k_medium));
    EXPECT_EQ(f.suitOf(f.c), suit::SuitType::k_medium);
}

TEST(GameServerSuitCapTest, ALivingAgentReAskingItsOwnCappedSuitIsAllowed) {
    CappedLivesMatch f;
    f.server.resetAgent(f.b, makeAgent(3000.0, 0.0, 0, suit::SuitType::k_heavy));
    ASSERT_EQ(f.suitOf(f.b), suit::SuitType::k_heavy);
    EXPECT_FALSE(f.server.spawnRefusalFor(f.b, 2, suit::SuitType::k_heavy).has_value());
    f.server.resetAgent(f.b, makeAgent(4000.0, 0.0, 0, suit::SuitType::k_heavy));
    EXPECT_EQ(f.suitOf(f.b), suit::SuitType::k_heavy);
    EXPECT_TRUE(hasAgent(f.server.state(), f.b));
}

TEST(GameServerSuitCapTest, MatchStateDataCarriesTheCapsAndEveryTeamsPopulation) {
    CappedLivesMatch f;
    MatchStateData const data = f.server.matchStateData();
    EXPECT_EQ(data.suit_cap_thirds, f.server.modeRules().suit_cap_thirds);
    for (std::uint8_t t = 0; t <= k_max_teams; ++t) {
        EXPECT_EQ(data.team_population[t], teamPopulation(f.server.match(), f.server.state(), t))
            << int{t};
    }
    EXPECT_EQ(data.team_population[1], 1);
    EXPECT_EQ(data.team_population[2], 2);
}

ModeRules warmDuelRules() {
    ModeRules rules = rulesFor(ModeKind::k_duel);
    rules.warmup_s = 600;
    return rules;
}

TEST(GameServerForfeitTest, TheFirstTwoLadderEntriesAreTheDuelists) {
    GameServer server(makeFlatMap(), Slice{}, 512);
    server.setModeRules(warmDuelRules());
    std::uint64_t const a = server.addAgent(makeDuelist(0.0));
    std::uint64_t const b = server.addAgent(makeDuelist(3000.0));
    std::uint64_t const c = server.addAgent(makeDuelist(6000.0));
    for (std::uint64_t const id : {a, b, c}) server.joinQueue(id);
    EXPECT_TRUE(server.isDuelist(a));
    EXPECT_TRUE(server.isDuelist(b));
    EXPECT_FALSE(server.isDuelist(c));
    EXPECT_FALSE(server.isDuelist(999));
}

TEST(GameServerForfeitTest, NobodyIsADuelistInAContinuousMode) {
    GameServer server(makeFlatMap(), Slice{}, 512);
    server.setModeRules(rulesFor(ModeKind::k_tdm));
    std::uint64_t const a = server.addAgent(makeAgent(0.0, 0.0));
    server.joinQueue(a);
    EXPECT_FALSE(server.isDuelist(a));
    EXPECT_FALSE(server.forfeit(a));
}

TEST(GameServerForfeitTest, AWarmupForfeitHandsTheSlotToTheNextEntrant) {
    GameServer server(makeFlatMap(), Slice{}, 512);
    server.setModeRules(warmDuelRules());
    std::uint64_t const a = server.addAgent(makeDuelist(0.0));
    std::uint64_t const b = server.addAgent(makeDuelist(3000.0));
    std::uint64_t const c = server.addAgent(makeDuelist(6000.0));
    for (std::uint64_t const id : {a, b, c}) server.joinQueue(id);
    server.tick();
    EXPECT_FALSE(server.forfeit(c)) << "a waiting entrant has no slot to give up";
    EXPECT_TRUE(server.forfeit(a));
    server.tick();
    EXPECT_FALSE(server.isDuelist(a));
    EXPECT_TRUE(server.isDuelist(c));
    EXPECT_EQ(server.teamOf(a), k_spectator_team);
}

TEST(GameServerForfeitTest, AForfeitWithNobodyWaitingIsRefused) {
    GameServer server(makeFlatMap(), Slice{}, 512);
    server.setModeRules(warmDuelRules());
    std::uint64_t const a = server.addAgent(makeDuelist(0.0));
    std::uint64_t const b = server.addAgent(makeDuelist(3000.0));
    server.joinQueue(a);
    server.joinQueue(b);
    server.tick();
    EXPECT_FALSE(server.forfeit(a));
    server.tick();
    EXPECT_TRUE(server.isDuelist(a));
}

TEST(GameServerForfeitTest, ALiveForfeitIsRefused) {
    GameServer server(makeFlatMap(), Slice{}, 512);
    server.setModeRules(instantDuelRules(3));
    std::uint64_t const a = server.addAgent(makeDuelist(0.0));
    std::uint64_t const b = server.addAgent(makeDuelist(3000.0));
    server.joinQueue(a);
    server.joinQueue(b);
    server.tick();
    server.resetAgent(a, makeDuelist(0.0));
    server.resetAgent(b, makeDuelist(3000.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 4));
    EXPECT_FALSE(server.forfeit(a));
    EXPECT_TRUE(server.isDuelist(a));
}

// A duel of a, b (and c waiting), score_limit 1, both duelists re-bodied whenever they may.
struct MapDuel {
    GameServer server{makeFlatMap(), Slice{}, 512};
    std::vector<std::uint64_t> ids;

    MapDuel(std::uint32_t match_limit, std::uint32_t map_time_limit_s, int entrants) {
        ModeRules rules = instantDuelRules(1);
        rules.warmup_s = 1;
        rules.match_limit = match_limit;
        rules.map_time_limit_s = map_time_limit_s;
        server.setModeRules(rules);
        for (int i = 0; i < entrants; ++i) {
            ids.push_back(server.addAgent(makeDuelist(3000.0 * i)));
            server.joinQueue(ids.back());
        }
    }
    void rebody() {
        for (std::size_t i = 0; i < ids.size(); ++i) {
            if (server.isDuelist(ids[i]) && !hasAgent(server.state(), ids[i])) {
                server.resetAgent(ids[i], makeDuelist(3000.0 * static_cast<double>(i)));
            }
        }
    }
};

std::vector<MatchSummaryKind> summaryKinds(GameServer const& server) {
    std::vector<MatchSummaryKind> out;
    for (MatchSummary const& s : server.matchSummaries()) out.push_back(s.kind);
    return out;
}

TEST(GameServerMapTest, AMapEndingBySetsSummarisesTheSetThenTheMap) {
    MapDuel duel(1, 0, 2);
    std::vector<MatchSummaryKind> kinds;
    for (int t = 0; t < 2000 && kinds.empty(); ++t) {
        duel.rebody();
        if (duel.server.match().phase == MatchPhase::k_warmup) (void)duel.server.forceReady();
        if (duel.server.match().phase == MatchPhase::k_live &&
            hasAgent(duel.server.state(), duel.ids[1])) {
            ASSERT_TRUE(duel.server.killAgent(duel.ids[1]));
        }
        duel.server.tick();
        kinds = summaryKinds(duel.server);
    }
    EXPECT_EQ(kinds,
              (std::vector<MatchSummaryKind>{MatchSummaryKind::k_match, MatchSummaryKind::k_map}));
    EXPECT_TRUE(duel.server.match().map_over);
}

TEST(GameServerMapTest, AMapEndingByTheClockSummarisesOnlyTheMap) {
    MapDuel duel(0, 2, 3);
    std::vector<MatchSummaryKind> kinds;
    for (int t = 0; t < 2000 && kinds.empty(); ++t) {
        duel.rebody();
        duel.server.tick();
        kinds = summaryKinds(duel.server);
    }
    EXPECT_EQ(kinds, (std::vector<MatchSummaryKind>{MatchSummaryKind::k_map}));
    EXPECT_TRUE(duel.server.match().map_over);
}

// Smoke: the side arm of a parsed loadout through the server's own tick.
TEST(GameServerTest, ALightWithAnExTipImpalerXsSwitchesFiresOnceAndReloads) {
    constexpr std::size_t k_slot = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    GameServer server(makeFlatMap(), Slice{}, 512);
    Loadout loadout{suit::SuitType::k_light, {}};
    std::array<char const*, 3> const tokens = {"sword", "imploder_xs", "disc_launcher_s"};
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        std::optional<weapon::WeaponType> const parsed = weapon::weaponFromName(tokens[i]);
        ASSERT_TRUE(parsed.has_value()) << tokens[i];
        loadout.weapons[i] = *parsed;
    }
    PlayerState const agent = makeSpawnState(makeFlatMap(), 0.0, 0.0, loadout, 0 * ns);
    ASSERT_EQ(agent.live.slots.magazine_rounds[k_slot], 1);
    std::uint64_t const id = server.addAgent(agent);

    weapon::WeaponType const gun = weapon::WeaponType::k_imploder_xs;
    int const ready =
        2 + static_cast<int>(toNanos(suit::describe(suit::SuitType::k_light).slot_switch_duration) /
                             k_tick_ns);
    int const reload_ticks = static_cast<int>(toNanos(magazineReload(gun)) / k_tick_ns);
    bool spent = false;
    std::set<std::uint64_t> shots;
    for (int t = 1; t <= ready + reload_ticks + 20; ++t) {
        PlayerInputState in;
        in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * k_tick_ns);
        if (t == 1) in.intents.select_slot = static_cast<std::uint8_t>(k_slot);
        in.controls.fire_held = t >= ready;
        in.intents.fire_pressed = t == ready;
        server.setInput(id, in);
        server.tick();
        PlayerState const& state = server.state().agents.front();
        if (state.live.slots.magazine_rounds[k_slot] == 0) spent = true;
        for (ProjectileState const& p : server.state().projectiles) {
            if (p.spawn.weapon == gun) shots.insert(p.spawn.id);
        }
    }
    EXPECT_EQ(shots.size(), 1u);
    EXPECT_TRUE(spent);
    EXPECT_EQ(server.state().agents.front().live.slots.magazine_rounds[k_slot], 1);
}

// --- Ready state wrappers ---

// A tdm server in a long warmup with two joinQueue'd humans on teams 1 and 2.
struct ReadyServer {
    GameServer server{makeFlatMap(), Slice{}, 128};
    std::uint64_t a = 0;
    std::uint64_t b = 0;
    ReadyServer() {
        ModeRules rules = rulesFor(ModeKind::k_tdm);
        rules.team_count = 2;
        rules.warmup_s = 1000;
        server.setModeRules(rules);
        a = server.addAgent(makeAgent(0.0, 3000.0));
        b = server.addAgent(makeAgent(6000.0, 3000.0));
        EXPECT_TRUE(server.assignTeam(a, 1));
        EXPECT_TRUE(server.assignTeam(b, 2));
        server.joinQueue(a);
        server.joinQueue(b);
        EXPECT_EQ(server.match().phase, MatchPhase::k_warmup);
    }
};

TEST(GameServerReadyTest, SetReadyForwardsAndIsReadyReadsItBack) {
    ReadyServer r;
    EXPECT_FALSE(r.server.isReady(r.a));
    EXPECT_TRUE(r.server.setReady(r.a, true));
    EXPECT_TRUE(r.server.isReady(r.a));
    EXPECT_TRUE(isReady(r.server.match(), r.a));
    EXPECT_TRUE(r.server.setReady(r.a, false));
    EXPECT_FALSE(r.server.isReady(r.a));
}

TEST(GameServerReadyTest, SetReadyRefusesANonCountingAgentAndChangesNothing) {
    ReadyServer r;
    MatchState const before = r.server.match();
    EXPECT_FALSE(r.server.setReady(r.a + r.b + 100, true));
    EXPECT_EQ(r.server.match(), before);
}

TEST(GameServerReadyTest, ForceReadyForwardsInWarmup) {
    ReadyServer r;
    EXPECT_TRUE(r.server.forceReady());
    EXPECT_TRUE(r.server.match().ready_forced);
    EXPECT_TRUE(readyPassed(r.server.match()));
}

TEST(GameServerReadyTest, ForceReadyOutsideWarmupIsRefusedAndChangesNothing) {
    GameServer server(makeFlatMap(), Slice{}, 128);
    server.setModeRules(rulesFor(ModeKind::k_roam));
    ASSERT_EQ(server.match().phase, MatchPhase::k_live);
    MatchState const before = server.match();
    EXPECT_FALSE(server.forceReady());
    EXPECT_EQ(server.match(), before);
}

TEST(GameServerReadyTest, ReadyTallyForwards) {
    ReadyServer r;
    ASSERT_TRUE(r.server.setReady(r.b, true));
    EXPECT_EQ(r.server.readyTally(), readyTally(r.server.match()));
    EXPECT_EQ(r.server.readyTally(), (std::vector<ReadyTally>{{1, 1, 0}, {2, 1, 1}}));
}

TEST(GameServerReadySmokeTest, BothTeamsReadyPassesTheWarmup) {
    ReadyServer r;
    ASSERT_TRUE(r.server.setReady(r.a, true));
    EXPECT_FALSE(readyPassed(r.server.match()));
    ASSERT_TRUE(r.server.setReady(r.b, true));
    EXPECT_TRUE(readyPassed(r.server.match()));
}

// -- Going live releases flag carriers ----------------------------

// ctf on a flat map with team 1's stand at x = 0 and team 2's at x = 20000. A (team 1) carries
// team 2's flag out of warmup; B (team 2) never carries and shares A's suit and arm.
struct CarrierServer {
    GameServer server{
        [] {
            GameMap map = makeFlatMap();
            map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 0.0, 0.0, 0.0});
            map.objectives.push_back(
                MapObjective{ObjectiveKind::k_flag_stand, 2, 20000.0, 0.0, 0.0});
            return map;
        }(),
        Slice{}, 64};
    std::uint64_t a = 0;
    std::uint64_t b = 0;

    CarrierServer() {
        ModeRules rules = rulesFor(ModeKind::k_ctf);
        // Live starts at max(warmup_s, ready + countdown): a short warmup leaves the countdown
        // after forceReady as the gate.
        rules.warmup_s = 1;
        server.setModeRules(rules);
        a = server.addAgent(makeAgent(-10000.0, 0.0));
        b = server.addAgent(makeAgent(-12000.0, 0.0));
        EXPECT_TRUE(server.assignTeam(a, 1));
        EXPECT_TRUE(server.assignTeam(b, 2));
    }

    PlayerState const* body(std::uint64_t id) const {
        for (PlayerState const& p : server.state().agents) {
            if (p.spawn.agent_id == id) return &p;
        }
        return nullptr;
    }

    // Moves `id`'s living body to (x, 0) with resetAgent, keeping everything else.
    void moveTo(std::uint64_t id, double x) {
        PlayerState moved = *body(id);
        moved.live.body.position =
            Vec3Point<ExactLength>{static_cast<std::int64_t>(x) * mm, moved.live.body.position.y,
                                   moved.live.body.position.z};
        server.resetAgent(id, moved);
    }

    // Places A on team 2's stand and ticks until a k_grabbed FlagEvent names A.
    bool grabWithA() {
        moveTo(a, 20000.0);
        for (int t = 0; t < 50; ++t) {
            server.tick();
            for (FlagEvent const& e : server.events().flags) {
                if (e.kind == FlagEventKind::k_grabbed && e.agent == a) return true;
            }
        }
        return false;
    }

    // forceReady, then ticks until the phase turns live (the go-live tick is the last one).
    bool goLive() {
        if (!server.forceReady()) {
            ADD_FAILURE() << "forceReady refused in phase " << int(server.match().phase);
            return false;
        }
        for (int t = 0; t < 5000; ++t) {
            server.tick();
            if (server.match().phase == MatchPhase::k_live) return true;
        }
        return false;
    }
};

TEST(GameServerGoLiveFlagTest, GoingLiveSendsTheFlagsHomeAndFreesTheCarriersArm) {
    CarrierServer r;
    ASSERT_TRUE(r.grabWithA());
    r.moveTo(r.a, 10000.0);  // off both stands, still carrying
    ASSERT_EQ(r.body(r.a)->live.arm.item, ArmItem::k_flag) << "setup: A carries";
    ASSERT_TRUE(r.goLive());

    for (FlagState const& f : r.server.state().flags) {
        EXPECT_EQ(f.live.phase, FlagPhase::k_home) << "flag of team " << int(f.spawn.team_id);
        EXPECT_EQ(f.live.holder, 0u);
    }
    PlayerState const* a = r.body(r.a);
    PlayerState const* b = r.body(r.b);
    ASSERT_NE(a, nullptr);
    ASSERT_NE(b, nullptr);
    EXPECT_EQ(a->live.arm.item, armItemForWeapon(a->spawn.arm_weapon));
    ASSERT_EQ(a->spawn.suit_type, b->spawn.suit_type);
    ASSERT_EQ(a->live.arm.item, b->live.arm.item);
    EXPECT_EQ(a->live.arm.items_ready, b->live.arm.items_ready)
        << "the release is followed by the same refill a non-carrier gets";
    EXPECT_QUANTITY_EQ(a->live.arm.refill_remaining_ns, b->live.arm.refill_remaining_ns);
}

TEST(GameServerGoLiveFlagTest, AnAgentNotCarryingKeepsItsArmItemThroughGoLive) {
    CarrierServer r;
    ArmItem const before = r.body(r.b)->live.arm.item;
    ASSERT_NE(before, ArmItem::k_flag);
    ASSERT_TRUE(r.goLive());
    ASSERT_NE(r.body(r.b), nullptr);
    EXPECT_EQ(r.body(r.b)->live.arm.item, before);
}

// An in-place resetAgent continues the life: a carrier reset in place and then killed by an
// enemy still credits that enemy with a carrier kill.
TEST(GameServerGoLiveFlagTest, AnInPlaceResetKeepsTheCarriedFlagForTheStatsFold) {
    CarrierServer r;
    ASSERT_TRUE(r.goLive());
    ASSERT_TRUE(r.grabWithA()) << "setup: A grabs in live";

    PlayerState fragile = *r.body(r.a);
    fragile.live.vitals.armor = 1;
    fragile.live.vitals.shield = 0;
    r.server.resetAgent(r.a, fragile);
    ASSERT_NE(r.body(r.a), nullptr);
    ASSERT_EQ(r.body(r.a)->live.arm.item, ArmItem::k_flag) << "setup: still carrying";

    DeployableState mine;  // B's armed mine against A's chest
    mine.spawn.owner = r.b;
    mine.spawn.kind = DeployableKind::k_mine;
    mine.live.center = r.body(r.a)->live.body.position;
    mine.spawn.half_extents = Vec3<ExactLength>{100 * mm, 100 * mm, 100 * mm};
    mine.live.mine_armed = true;
    ASSERT_NE(r.server.addDeployable(mine), 0u);
    for (int t = 0; t < 50 && r.body(r.a) != nullptr; ++t) r.server.tick();
    ASSERT_EQ(r.body(r.a), nullptr) << "setup: the mine kills A";

    auto const& rows = r.server.matchStats().match.rows;
    auto const it = rows.find(r.b);
    ASSERT_NE(it, rows.end());
    EXPECT_EQ(it->second.carrier_kills, 1);
}

// A tick's edits land after its world step: a carrier left on the enemy stand through go-live
// holds no flag after the go-live tick and regrabs on a later step.
TEST(GameServerGoLiveFlagTest, ACarrierLeftOnTheEnemyStandRegrabsOnlyAfterTheGoLiveTick) {
    CarrierServer r;
    ASSERT_TRUE(r.grabWithA());  // A stays on team 2's stand
    ASSERT_TRUE(r.goLive());
    EXPECT_FALSE(flagIndexHeldBy(r.server.state().flags, r.a).has_value());
    ASSERT_NE(r.body(r.a), nullptr);
    EXPECT_NE(r.body(r.a)->live.arm.item, ArmItem::k_flag);
    bool regrabbed = false;
    for (int t = 0; t < 50 && !regrabbed; ++t) {
        r.server.tick();
        for (FlagEvent const& e : r.server.events().flags) {
            if (e.kind == FlagEventKind::k_grabbed && e.agent == r.a) regrabbed = true;
        }
    }
    EXPECT_TRUE(regrabbed);
}

// Smoke: a warmup grab, go-live releases it, and the flag is grabbable again in live.
TEST(GameServerGoLiveFlagSmokeTest, AWarmupCarrierIsFreedAtGoLiveAndCanGrabAgain) {
    CarrierServer r;
    ASSERT_TRUE(r.grabWithA());
    r.moveTo(r.a, 10000.0);
    ASSERT_TRUE(r.goLive());
    ASSERT_NE(r.body(r.a), nullptr);
    EXPECT_EQ(r.body(r.a)->live.arm.item, armItemForWeapon(r.body(r.a)->spawn.arm_weapon));
    EXPECT_FALSE(flagIndexHeldBy(r.server.state().flags, r.a).has_value());
    EXPECT_TRUE(r.grabWithA()) << "team 2's flag is home and grabbable in live";
}

// --- Shootout on the server --------------------------------------------------
// Two on team 1, one or two on team 2, entered with joinQueue + assignTeam, bodies from warmup.

ModeRules serverShootoutRules(std::uint32_t time_limit_s, std::uint32_t intermission_s) {
    ModeRules rules = rulesFor(ModeKind::k_shootout);
    rules.warmup_s = 0;  // warmup holds until the humans ready, then counts down
    rules.time_limit_s = time_limit_s;
    rules.intermission_s = intermission_s;
    return rules;
}

PlayerState fullBody(double x_mm) { return makeAgent(x_mm, 0.0); }

struct ServerShootout {
    GameServer server{makeFlatMap(), Slice{}, 1024};
    std::uint64_t a1 = 0;
    std::uint64_t a2 = 0;
    std::uint64_t b1 = 0;
    std::uint64_t b2 = 0;  // 0 when team 2 has a single member

    ServerShootout(ModeRules const& rules, bool two_on_team_2,
                   PlayerState (*body)(double) = fullBody) {
        server.setModeRules(rules);
        a1 = enter(body(0.0), 1);
        a2 = enter(body(1000.0), 1);
        b1 = enter(body(3000.0), 2);
        if (two_on_team_2) b2 = enter(body(4000.0), 2);
    }
    std::uint64_t enter(PlayerState const& p, std::uint8_t team) {
        std::uint64_t const id = server.addAgent(p);
        server.joinQueue(id);
        EXPECT_TRUE(server.assignTeam(id, team));
        server.resetAgent(id, p);
        return id;
    }
    [[nodiscard]] std::uint64_t fighter(std::uint8_t team) const {
        return shootoutFighter(server.match(), team).value_or(0);
    }
    [[nodiscard]] std::uint64_t waiting1() const { return fighter(1) == a1 ? a2 : a1; }
};

TEST(GameServerShootoutTest, GoingLiveLeavesBodiesOnTheTwoFightersOnly) {
    ServerShootout f(serverShootoutRules(0, 600), true);
    ASSERT_TRUE(tickUntilPhase(f.server, MatchPhase::k_live, 4));
    EXPECT_TRUE(hasAgent(f.server.state(), f.fighter(1)));
    EXPECT_TRUE(hasAgent(f.server.state(), f.fighter(2)));
    EXPECT_EQ(f.server.state().agents.size(), 2u);
}

TEST(GameServerShootoutTest, PastTheBoutClockFightersLoseArmorByTheDrainStepsAndKeepTheirShield) {
    ServerShootout f(serverShootoutRules(1, 600), false);
    ASSERT_TRUE(tickUntilPhase(f.server, MatchPhase::k_live, 4));
    std::array<std::uint64_t, 2> const ids{f.fighter(1), f.fighter(2)};
    std::array<std::vector<std::int32_t>, 2> drops;
    std::array<std::int32_t, 2> shield_before{};
    for (std::size_t i = 0; i < 2; ++i) {
        shield_before[i] = findAgent(f.server.state(), ids[i])->live.vitals.shield;
    }
    constexpr int k_ticks = 300;  // three bout clocks: well into the drain, far from empty
    for (int t = 0; t < k_ticks; ++t) {
        std::array<std::int32_t, 2> before{};
        for (std::size_t i = 0; i < 2; ++i) {
            before[i] = findAgent(f.server.state(), ids[i])->live.vitals.armor;
        }
        f.server.tick();
        for (std::size_t i = 0; i < 2; ++i) {
            PlayerState const* p = findAgent(f.server.state(), ids[i]);
            ASSERT_NE(p, nullptr);
            drops[i].push_back(before[i] - p->live.vitals.armor);
            EXPECT_EQ(p->live.vitals.shield, shield_before[i]) << "tick " << t;
        }
    }
    std::int32_t const max_armor = suit::describe(suit::SuitType::k_light).armor;
    for (std::size_t i = 0; i < 2; ++i) {
        std::int32_t total = 0;
        for (std::int32_t const d : drops[i]) total += d;
        EXPECT_GT(total, 0) << "the bout clock ran out, so the fighter drains";
        // Some start tick o puts every tick's drop on shootoutDrainStep(max, t - o).
        bool aligned = false;
        for (int o = -1; o < k_ticks && !aligned; ++o) {
            bool all = true;
            for (std::size_t t = 0; t < drops[i].size() && all; ++t) {
                all = drops[i][t] == shootoutDrainStep(max_armor, static_cast<std::int64_t>(t) - o);
            }
            aligned = all;
        }
        EXPECT_TRUE(aligned) << "fighter " << ids[i] << " is off the shootoutDrainStep sequence";
    }
}

TEST(GameServerShootoutTest, AFighterDrainedFromOneArmorDiesByItsOwnHand) {
    ServerShootout f(serverShootoutRules(1, 600), false, makeDuelist);
    ASSERT_TRUE(tickUntilPhase(f.server, MatchPhase::k_live, 4));
    std::uint64_t const victim = f.fighter(1);
    bool died = false;
    for (int t = 0; t < 1000 && !died; ++t) {
        f.server.tick();
        for (DeathEvent const& d : f.server.events().deaths) {
            if (d.victim != victim) continue;
            EXPECT_EQ(d.killer, victim);
            died = true;
        }
    }
    EXPECT_TRUE(died);
    EXPECT_FALSE(hasAgent(f.server.state(), victim));
}

TEST(GameServerShootoutTest, InLiveOnlyAFighterIsRespawned) {
    ServerShootout f(serverShootoutRules(0, 600), false);
    ASSERT_TRUE(tickUntilPhase(f.server, MatchPhase::k_live, 4));
    std::uint64_t const waiting = f.waiting1();
    EXPECT_FALSE(f.server.resetAgent(waiting, makeAgent(500.0, 0.0)));
    EXPECT_FALSE(hasAgent(f.server.state(), waiting));

    PlayerState const moved = makeAgent(1500.0, 0.0);
    EXPECT_TRUE(f.server.resetAgent(f.fighter(1), moved));
    PlayerState const* p = findAgent(f.server.state(), f.fighter(1));
    ASSERT_NE(p, nullptr);
    EXPECT_QUANTITY_EQ(p->live.body.position.x, moved.live.body.position.x);
}

TEST(GameServerShootoutTest, InTheIntermissionAWaitingMemberGetsNoBody) {
    ServerShootout f(serverShootoutRules(0, 600), false);
    ASSERT_TRUE(tickUntilPhase(f.server, MatchPhase::k_live, 4));
    std::uint64_t const waiting = f.waiting1();
    ASSERT_TRUE(f.server.killAgent(f.b1));
    ASSERT_TRUE(tickUntilPhase(f.server, MatchPhase::k_intermission, 10));
    EXPECT_FALSE(f.server.resetAgent(waiting, makeAgent(500.0, 0.0)));
    EXPECT_FALSE(hasAgent(f.server.state(), waiting));
}

TEST(GameServerShootoutTest, InTheIntermissionTheLosingTeamsLastFighterGetsNoBody) {
    ServerShootout f(serverShootoutRules(0, 600), false);
    ASSERT_TRUE(tickUntilPhase(f.server, MatchPhase::k_live, 4));
    std::uint64_t const first = f.fighter(1);
    ASSERT_TRUE(f.server.killAgent(first));
    for (int t = 0; t < 10 && (f.fighter(1) == first || f.fighter(1) == 0); ++t) f.server.tick();
    std::uint64_t const last = f.fighter(1);
    ASSERT_NE(last, first);
    ASSERT_NE(last, 0u);
    for (int t = 0; t < 10 && !hasAgent(f.server.state(), last); ++t) f.server.tick();
    if (!hasAgent(f.server.state(), last)) {
        ASSERT_TRUE(f.server.resetAgent(last, makeAgent(500.0, 0.0))) << "setup: fighter body";
    }
    ASSERT_TRUE(f.server.killAgent(last));
    ASSERT_TRUE(tickUntilPhase(f.server, MatchPhase::k_intermission, 10));
    EXPECT_FALSE(f.server.resetAgent(last, makeAgent(500.0, 0.0)));
    EXPECT_FALSE(hasAgent(f.server.state(), last));
}

// Kills team 1's first fighter and ticks until its replacement holds a body; returns it.
std::uint64_t secondTeam1Fighter(ServerShootout& f) {
    std::uint64_t const first = f.fighter(1);
    EXPECT_TRUE(f.server.killAgent(first));
    for (int t = 0; t < 10 && (f.fighter(1) == first || f.fighter(1) == 0); ++t) f.server.tick();
    std::uint64_t const last = f.fighter(1);
    for (int t = 0; t < 10 && !hasAgent(f.server.state(), last); ++t) f.server.tick();
    if (!hasAgent(f.server.state(), last)) (void)f.server.resetAgent(last, makeAgent(500.0, 0.0));
    return last;
}

TEST(GameServerShootoutTest, InTheIntermissionTheSurvivorStillGetsABody) {
    ServerShootout f(serverShootoutRules(0, 600), false);
    ASSERT_TRUE(tickUntilPhase(f.server, MatchPhase::k_live, 4));
    std::uint64_t const last = secondTeam1Fighter(f);
    ASSERT_TRUE(hasAgent(f.server.state(), last));
    ASSERT_TRUE(f.server.killAgent(last));
    ASSERT_TRUE(tickUntilPhase(f.server, MatchPhase::k_intermission, 10));
    ASSERT_EQ(f.fighter(2), f.b1);
    EXPECT_TRUE(f.server.resetAgent(f.b1, makeAgent(3000.0, 0.0)));
    EXPECT_TRUE(hasAgent(f.server.state(), f.b1));
}

TEST(GameServerShootoutTest, InTheIntermissionAfterADrawNobodyGetsABody) {
    ServerShootout f(serverShootoutRules(0, 600), false);
    ASSERT_TRUE(tickUntilPhase(f.server, MatchPhase::k_live, 4));
    std::uint64_t const last = secondTeam1Fighter(f);
    ASSERT_TRUE(hasAgent(f.server.state(), last));
    ASSERT_TRUE(hasAgent(f.server.state(), f.b1));
    ASSERT_TRUE(f.server.killAgent(last));
    ASSERT_TRUE(f.server.killAgent(f.b1));
    ASSERT_TRUE(tickUntilPhase(f.server, MatchPhase::k_intermission, 10));
    for (std::uint64_t const id : {f.a1, f.a2, f.b1}) {
        EXPECT_FALSE(f.server.resetAgent(id, makeAgent(500.0, 0.0))) << id;
        EXPECT_FALSE(hasAgent(f.server.state(), id)) << id;
    }
}

TEST(GameServerShootoutTest, InWarmupEveryMemberGetsABody) {
    ServerShootout f(serverShootoutRules(0, 600), false);
    f.server.tick();
    ASSERT_EQ(f.server.match().phase, MatchPhase::k_warmup);
    ASSERT_TRUE(f.server.killAgent(f.a2));
    f.server.tick();
    ASSERT_FALSE(hasAgent(f.server.state(), f.a2));
    EXPECT_TRUE(f.server.resetAgent(f.a2, makeAgent(1000.0, 0.0)));
    EXPECT_TRUE(hasAgent(f.server.state(), f.a2));
}

TEST(GameServerShootoutTest, DuelLiveStillRespawnsANonEliminatedDuelistButNotAnEliminatedOne) {
    GameServer server(makeFlatMap(), Slice{}, 1024);
    ModeRules rules = instantDuelRules(5);
    rules.team_count = 3;  // three slots, so one elimination does not end the round
    server.setModeRules(rules);
    std::uint64_t const a = server.addAgent(makeDuelist(0.0));
    std::uint64_t const b = server.addAgent(makeDuelist(3000.0));
    std::uint64_t const c = server.addAgent(makeDuelist(6000.0));
    for (std::uint64_t const id : {a, b, c}) server.joinQueue(id);
    server.tick();
    server.resetAgent(a, makeDuelist(0.0));
    server.resetAgent(b, makeDuelist(3000.0));
    server.resetAgent(c, makeDuelist(6000.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 8));
    ASSERT_TRUE(tickUntilKilled(server, a, b, 90));
    ASSERT_TRUE(server.isEliminated(b));
    ASSERT_EQ(server.match().phase, MatchPhase::k_live);

    EXPECT_FALSE(server.resetAgent(b, makeDuelist(3000.0))) << "eliminated";
    EXPECT_FALSE(hasAgent(server.state(), b));
    PlayerState const moved = makeDuelist(7000.0);
    EXPECT_TRUE(server.resetAgent(c, moved));
    PlayerState const* p = findAgent(server.state(), c);
    ASSERT_NE(p, nullptr);
    EXPECT_QUANTITY_EQ(p->live.body.position.x, moved.live.body.position.x);
}

TEST(GameServerTest, ResetAgentOfASpectatorStoresNothingAndSaysSo) {
    GameServer server(makeFlatMap(), Slice{}, 512);
    server.setModeRules(rulesFor(ModeKind::k_tdm));
    std::uint64_t const a = server.addAgent(makeAgent(0.0, 0.0));
    server.assignSpectator(a);
    EXPECT_FALSE(server.resetAgent(a, makeAgent(1000.0, 0.0)));
    EXPECT_FALSE(hasAgent(server.state(), a));
    ASSERT_TRUE(server.assignTeam(a, 1));
    EXPECT_TRUE(server.resetAgent(a, makeAgent(1000.0, 0.0)));
    EXPECT_TRUE(hasAgent(server.state(), a));
}

std::ptrdiff_t queuePlace(GameServer const& server, std::uint64_t id) {
    auto const& q = server.queue();
    return std::find(q.begin(), q.end(), id) - q.begin();
}

TEST(GameServerShootoutTest, WithdrawWaitingBodyTakesALiveNonFightersBodyOnly) {
    ServerShootout f(serverShootoutRules(0, 600), false);
    ASSERT_TRUE(tickUntilPhase(f.server, MatchPhase::k_live, 4));
    std::uint64_t const late = f.server.addAgent(makeAgent(500.0, 0.0));
    f.server.joinQueue(late);
    ASSERT_TRUE(f.server.assignTeam(late, 1));
    ASSERT_TRUE(hasAgent(f.server.state(), late)) << "setup: addAgent has no gate";
    std::ptrdiff_t const place = queuePlace(f.server, late);
    ASSERT_LT(place, static_cast<std::ptrdiff_t>(f.server.queue().size()));

    EXPECT_TRUE(f.server.withdrawWaitingBody(late));
    EXPECT_FALSE(hasAgent(f.server.state(), late));
    EXPECT_EQ(f.server.teamOf(late), 1);
    EXPECT_EQ(queuePlace(f.server, late), place);
    EXPECT_TRUE(f.server.isPresent(late));
    EXPECT_FALSE(f.server.withdrawWaitingBody(late)) << "no body left to withdraw";
}

TEST(GameServerShootoutTest, WithdrawWaitingBodyKeepsAFightersBody) {
    ServerShootout f(serverShootoutRules(0, 600), false);
    ASSERT_TRUE(tickUntilPhase(f.server, MatchPhase::k_live, 4));
    for (std::uint8_t const team : {1, 2}) {
        EXPECT_FALSE(f.server.withdrawWaitingBody(f.fighter(team)));
        EXPECT_TRUE(hasAgent(f.server.state(), f.fighter(team)));
    }
}

TEST(GameServerShootoutTest, WithdrawWaitingBodyIsFalseForABodilessWaitingMember) {
    ServerShootout f(serverShootoutRules(0, 600), false);
    ASSERT_TRUE(tickUntilPhase(f.server, MatchPhase::k_live, 4));
    ASSERT_FALSE(hasAgent(f.server.state(), f.waiting1()));
    EXPECT_FALSE(f.server.withdrawWaitingBody(f.waiting1()));
}

TEST(GameServerShootoutTest, WithdrawWaitingBodyKeepsEveryBodyInShootoutWarmup) {
    ServerShootout f(serverShootoutRules(0, 600), false);
    f.server.tick();
    ASSERT_EQ(f.server.match().phase, MatchPhase::k_warmup);
    for (std::uint64_t const id : {f.a1, f.a2, f.b1}) {
        EXPECT_FALSE(f.server.withdrawWaitingBody(id));
        EXPECT_TRUE(hasAgent(f.server.state(), id));
    }
}

TEST(GameServerShootoutTest, WithdrawWaitingBodyKeepsABodyInDuelLive) {
    GameServer server(makeFlatMap(), Slice{}, 1024);
    server.setModeRules(instantDuelRules(5));
    std::uint64_t const a = server.addAgent(makeDuelist(0.0));
    std::uint64_t const b = server.addAgent(makeDuelist(3000.0));
    server.joinQueue(a);
    server.joinQueue(b);
    server.tick();
    server.resetAgent(a, makeDuelist(0.0));
    server.resetAgent(b, makeDuelist(3000.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 8));
    EXPECT_FALSE(server.withdrawWaitingBody(a));
    EXPECT_TRUE(hasAgent(server.state(), a));
}

TEST(GameServerShootoutTest, NoShootoutEntrantIsADuelist) {
    ServerShootout f(serverShootoutRules(0, 600), false);
    ASSERT_GE(f.server.queue().size(), 2u);
    EXPECT_FALSE(f.server.isDuelist(f.server.queue()[0]));
    EXPECT_FALSE(f.server.isDuelist(f.server.queue()[1]));
    ASSERT_TRUE(tickUntilPhase(f.server, MatchPhase::k_live, 4));
    EXPECT_FALSE(f.server.isDuelist(f.fighter(1)));
    EXPECT_FALSE(f.server.isDuelist(f.fighter(2)));
}

TEST(GameServerShootoutTest, TheFrontTwoDuelEntrantsAreDuelists) {
    GameServer server(makeFlatMap(), Slice{}, 512);
    server.setModeRules(warmDuelRules());
    std::uint64_t const a = server.addAgent(makeDuelist(0.0));
    std::uint64_t const b = server.addAgent(makeDuelist(3000.0));
    server.joinQueue(a);
    server.joinQueue(b);
    EXPECT_TRUE(server.isDuelist(a));
    EXPECT_TRUE(server.isDuelist(b));
}

TEST(GameServerShootoutTest, SkipFighterAcceptsACurrentFighterInLive) {
    ServerShootout f(serverShootoutRules(0, 600), false);
    ASSERT_TRUE(tickUntilPhase(f.server, MatchPhase::k_live, 4));
    std::uint64_t const skipped = f.fighter(1);
    std::uint64_t const next = f.waiting1();
    EXPECT_TRUE(f.server.skipFighter(skipped));
    f.server.tick();
    std::vector<MatchEventData> const& ev = f.server.matchEvents();
    auto const elim = std::find_if(ev.begin(), ev.end(), [&](MatchEventData const& e) {
        return e.kind == MatchEventKind::k_elimination && e.subject_agent == skipped;
    });
    ASSERT_NE(elim, ev.end());
    EXPECT_EQ(elim->other_agent, 0u);
    EXPECT_TRUE(std::any_of(elim, ev.end(), [&](MatchEventData const& e) {
        return e.kind == MatchEventKind::k_up_next && e.subject_agent == next;
    }));
    EXPECT_EQ(f.fighter(1), next);
}

TEST(GameServerShootoutTest, SkipFighterRefusesANonFighter) {
    ServerShootout f(serverShootoutRules(0, 600), false);
    ASSERT_TRUE(tickUntilPhase(f.server, MatchPhase::k_live, 4));
    MatchState const before = f.server.match();
    EXPECT_FALSE(f.server.skipFighter(f.waiting1()));
    EXPECT_EQ(f.server.match(), before);
}

TEST(GameServerShootoutTest, SkipFighterIsRefusedInWarmup) {
    ServerShootout f(serverShootoutRules(0, 600), false);
    f.server.tick();
    ASSERT_EQ(f.server.match().phase, MatchPhase::k_warmup);
    for (std::uint64_t const id : {f.a1, f.a2, f.b1}) EXPECT_FALSE(f.server.skipFighter(id));
    EXPECT_TRUE(hasAgent(f.server.state(), f.a1));
}

TEST(GameServerShootoutTest, SkipFighterIsRefusedInDuel) {
    GameServer server(makeFlatMap(), Slice{}, 1024);
    server.setModeRules(instantDuelRules(5));
    std::uint64_t const a = server.addAgent(makeDuelist(0.0));
    std::uint64_t const b = server.addAgent(makeDuelist(3000.0));
    server.joinQueue(a);
    server.joinQueue(b);
    server.tick();
    server.resetAgent(a, makeDuelist(0.0));
    server.resetAgent(b, makeDuelist(3000.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 8));
    EXPECT_FALSE(server.skipFighter(a));
    EXPECT_TRUE(hasAgent(server.state(), a));
}

// Team 2's fighter downs both team 1 fighters; its teammate never fights, so the next round's
// line (worst match k/d first) opens with that teammate.
TEST(GameServerShootoutTest, TheNextRoundOpensWithTheTeammateOfTheWinningFighter) {
    ServerShootout f(serverShootoutRules(0, 1), true);
    ASSERT_TRUE(tickUntilPhase(f.server, MatchPhase::k_live, 4));
    std::uint64_t const shooter = f.fighter(2);
    std::uint64_t const mate = shooter == f.b1 ? f.b2 : f.b1;
    f.server.resetAgent(shooter, makeDuelist(0.0));
    for (int kill = 0; kill < 2; ++kill) {
        std::uint64_t const victim = f.fighter(1);
        ASSERT_NE(victim, 0u);
        f.server.resetAgent(victim, makeDuelist(3000.0));
        ASSERT_TRUE(hasAgent(f.server.state(), victim));
        ASSERT_TRUE(tickUntilKilled(f.server, shooter, victim, 400)) << "kill " << kill;
        if (kill == 0) {
            ASSERT_EQ(f.server.match().phase, MatchPhase::k_live);
        }
    }
    ASSERT_EQ(f.server.match().phase, MatchPhase::k_intermission);
    StatsTable const& table = f.server.matchStats().match.base;
    ASSERT_TRUE(table.contains(shooter));
    EXPECT_GT(table.at(shooter).kills, 0);
    EXPECT_EQ(table.contains(mate) ? table.at(mate).kills : 0, 0);

    for (int t = 0; t < 400 && f.server.match().phase != MatchPhase::k_live; ++t) {
        f.server.tick();
    }
    ASSERT_EQ(f.server.match().phase, MatchPhase::k_live);
    EXPECT_EQ(f.server.match().round_index, 1u);
    EXPECT_EQ(f.fighter(2), mate) << "worst k/d first";
}

// --- shootoutShownLines and matchStateData ------------------------------------

TEST(GameServerShootoutTest, MatchStateDataCarriesTheShownLinesInLive) {
    ServerShootout f(serverShootoutRules(0, 600), true);
    ASSERT_TRUE(tickUntilPhase(f.server, MatchPhase::k_live, 4));
    auto const lines = f.server.shootoutShownLines();
    EXPECT_EQ(f.server.matchStateData().shootout_lines, lines);
    for (std::uint8_t const t : {std::uint8_t{1}, std::uint8_t{2}}) {
        EXPECT_EQ(lines[t], shootoutLine(f.server.match(), t)) << "team " << int{t};
        ASSERT_FALSE(lines[t].empty());
        EXPECT_EQ(lines[t].front(), f.fighter(t));
    }
    EXPECT_TRUE(lines[0].empty());
    for (std::size_t t = 3; t < lines.size(); ++t) EXPECT_TRUE(lines[t].empty());
}

TEST(GameServerShootoutTest, MatchStateDataCarriesTheShownLinesInTheIntermission) {
    ServerShootout f(serverShootoutRules(0, 600), false);
    ASSERT_TRUE(tickUntilPhase(f.server, MatchPhase::k_live, 4));
    ASSERT_TRUE(f.server.killAgent(f.b1));
    ASSERT_TRUE(tickUntilPhase(f.server, MatchPhase::k_intermission, 10));
    ASSERT_FALSE(f.server.match().match_over);
    auto const lines = f.server.shootoutShownLines();
    EXPECT_EQ(f.server.matchStateData().shootout_lines, lines);
    EXPECT_FALSE(lines[1].empty());
    EXPECT_EQ(lines[2], (std::vector<std::uint64_t>{f.b1})) << "the eliminated member is shown";
}

TEST(GameServerShootoutTest, InDuelEveryShownLineIsEmpty) {
    GameServer server(makeFlatMap(), Slice{}, 1024);
    server.setModeRules(instantDuelRules(5));
    std::uint64_t const a = server.addAgent(makeDuelist(0.0));
    std::uint64_t const b = server.addAgent(makeDuelist(3000.0));
    for (std::uint64_t const id : {a, b}) server.joinQueue(id);
    server.tick();
    server.resetAgent(a, makeDuelist(0.0));
    server.resetAgent(b, makeDuelist(3000.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 8));
    for (auto const& line : server.shootoutShownLines()) EXPECT_TRUE(line.empty());
    for (auto const& line : server.matchStateData().shootout_lines) EXPECT_TRUE(line.empty());
}

// --- GameServer::scoreboardScore -----------------------------------------

// The agent's banked teamless points, or 0 without an entry.
std::int64_t bankedPoints(GameServer const& server, std::uint64_t id) {
    auto const it = server.match().agent_kills.find(id);
    return it == server.match().agent_kills.end() ? 0 : it->second;
}

// scoreFor over the agent's stats() row with the current mode's weights, or 0 without a row.
std::int64_t statsScore(GameServer const& server, std::uint64_t id) {
    auto const it = server.stats().find(id);
    if (it == server.stats().end()) return 0;
    PlayerStats const& st = it->second;
    return scoreFor(st.kills, st.damage_dealt, st.captures, st.returns,
                    scoreWeightsFor(server.modeRules().scoring));
}

// A server whose pre-composed world holds agent 0 (shooter) and agent 5 (victim), live in
// `rules`, with the shooter's kill landed.
struct KilledPair {
    static constexpr std::uint64_t k_shooter = 0;
    static constexpr std::uint64_t k_victim = 5;
    explicit KilledPair(ModeRules const& rules) : server(makeFlatMap(), world(), 1024) {
        server.setModeRules(rules);
        live = tickUntilPhase(server, MatchPhase::k_live, 2000);
        if (live) killed = tickUntilKilled(server, k_shooter, k_victim, 400);
    }
    static WorldState world() {
        WorldState w;
        w.rules.slice = Slice{};
        w.agents = {makeDuelist(0.0), makeDuelist(3000.0)};
        w.agents[0].spawn.agent_id = k_shooter;
        w.agents[1].spawn.agent_id = k_victim;
        return w;
    }
    GameServer server;
    bool live = false;
    bool killed = false;
};

constexpr std::uint64_t k_unknown_id = 999;

TEST(GameServerScoreboardScoreTest, FfaIsTheBankedTallyForTheKillerAgentZero) {
    KilledPair p(rulesFor(ModeKind::k_ffa));
    ASSERT_TRUE(p.live);
    ASSERT_TRUE(p.killed);
    ASSERT_EQ(p.server.match().agent_kills.count(KilledPair::k_shooter), 1u)
        << "a live ffa kill banks points";
    EXPECT_GT(bankedPoints(p.server, KilledPair::k_shooter), 0);
    EXPECT_EQ(p.server.scoreboardScore(KilledPair::k_shooter),
              bankedPoints(p.server, KilledPair::k_shooter));
}

TEST(GameServerScoreboardScoreTest, FfaAgentWithStatsAndNoPointsIsZero) {
    KilledPair p(rulesFor(ModeKind::k_ffa));
    ASSERT_TRUE(p.killed);
    ASSERT_EQ(p.server.stats().count(KilledPair::k_victim), 1u);
    ASSERT_EQ(p.server.match().agent_kills.count(KilledPair::k_victim), 0u);
    EXPECT_EQ(p.server.scoreboardScore(KilledPair::k_victim), 0);
}

TEST(GameServerScoreboardScoreTest, FfaUnknownIdIsZero) {
    KilledPair p(rulesFor(ModeKind::k_ffa));
    ASSERT_TRUE(p.killed);
    EXPECT_EQ(p.server.scoreboardScore(k_unknown_id), 0);
}

TEST(GameServerScoreboardScoreTest, FfaFollowsTheTallyWhenANewMatchEmptiesIt) {
    KilledPair p(rulesFor(ModeKind::k_ffa));
    ASSERT_TRUE(p.killed);
    ASSERT_GT(p.server.scoreboardScore(KilledPair::k_shooter), 0);

    p.server.setModeRules(rulesFor(ModeKind::k_ffa));  // back to warmup, tally emptied
    EXPECT_EQ(p.server.scoreboardScore(KilledPair::k_shooter),
              bankedPoints(p.server, KilledPair::k_shooter));
    ASSERT_TRUE(tickUntilPhase(p.server, MatchPhase::k_live, 2000));
    EXPECT_TRUE(p.server.match().agent_kills.empty()) << "go-live empties the tally";
    EXPECT_EQ(p.server.scoreboardScore(KilledPair::k_shooter), 0);
    EXPECT_EQ(p.server.stats().at(KilledPair::k_shooter).kills, 0)
        << "go-live zeroes the stats row as well";
}

TEST(GameServerScoreboardScoreTest, TeamModeIsTheStatsFormula) {
    KilledPair p(rulesFor(ModeKind::k_tdm));
    ASSERT_TRUE(p.killed);
    ASSERT_GT(statsScore(p.server, KilledPair::k_shooter), 0);
    EXPECT_EQ(p.server.scoreboardScore(KilledPair::k_shooter),
              statsScore(p.server, KilledPair::k_shooter));
    EXPECT_EQ(p.server.scoreboardScore(KilledPair::k_victim),
              statsScore(p.server, KilledPair::k_victim));
    EXPECT_EQ(p.server.scoreboardScore(k_unknown_id), 0);
}

TEST(GameServerScoreboardScoreTest, CtfUsesItsOwnWeights) {
    KilledPair p(rulesFor(ModeKind::k_ctf));
    ASSERT_TRUE(p.killed);
    ASSERT_GT(statsScore(p.server, KilledPair::k_shooter), 0);
    EXPECT_EQ(p.server.scoreboardScore(KilledPair::k_shooter),
              statsScore(p.server, KilledPair::k_shooter));
    EXPECT_EQ(p.server.scoreboardScore(k_unknown_id), 0);
}

TEST(GameServerScoreboardScoreTest, RoamIsTheStatsFormula) {
    KilledPair p(rulesFor(ModeKind::k_roam));
    ASSERT_TRUE(p.killed);
    ASSERT_GT(statsScore(p.server, KilledPair::k_shooter), 0);
    EXPECT_EQ(p.server.scoreboardScore(KilledPair::k_shooter),
              statsScore(p.server, KilledPair::k_shooter));
    EXPECT_EQ(p.server.scoreboardScore(k_unknown_id), 0);
}

TEST(GameServerScoreboardScoreTest, TeamKillsRuleSetIsTheStatsFormulaNotTheTally) {
    ModeRules rules = rulesFor(ModeKind::k_ffa);
    rules.team_count = 2;
    ASSERT_EQ(rules.scoring, ScoringKind::k_kills);
    KilledPair p(rules);
    ASSERT_TRUE(p.killed);
    ASSERT_GT(statsScore(p.server, KilledPair::k_shooter), 0);
    EXPECT_EQ(p.server.scoreboardScore(KilledPair::k_shooter),
              statsScore(p.server, KilledPair::k_shooter));
}

// ---- event distances and the crater detail through tick() ----

enum class DistanceMode { k_live, k_warmup, k_roam };

// A two-agent FFA (or roam) server whose phase is settled before the fight: the shooter stands on
// the floor with an impaler, the victim (one armor point) hangs high above the floor or stands on
// it. Both bodies are reset to the same states in every mode, so the fight is the same.
struct DistanceFight {
    GameServer server{makeFlatMap(), Slice{}, 512};
    std::uint64_t shooter = 0;
    std::uint64_t victim = 0;

    DistanceFight(DistanceMode mode, bool victim_airborne) {
        ModeRules rules =
            rulesFor(mode == DistanceMode::k_roam ? ModeKind::k_roam : ModeKind::k_ffa);
        rules.warmup_s = mode == DistanceMode::k_warmup ? 600 : 0;
        rules.time_limit_s = 0;
        server.setModeRules(rules);
        shooter = server.addAgent(makeDuelist(0.0));
        victim = server.addAgent(makeDuelist(6000.0));
        if (mode == DistanceMode::k_live) {
            EXPECT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 50)) << "test setup";
        }
        for (int t = 0; t < 5; ++t) server.tick();
        PlayerState s = makeDuelist(0.0);
        s.spawn = agentById(server, shooter)->spawn;
        s.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
            weapon::WeaponType::k_impaler_m;
        EXPECT_TRUE(server.resetAgent(shooter, s));
        PlayerState v = makeDuelist(6000.0);
        v.spawn = agentById(server, victim)->spawn;
        if (victim_airborne) {
            v.live.body.position.z = exactLengthFromMm(30000);
            v.live.body.prev_position = v.live.body.position;
        }
        EXPECT_TRUE(server.resetAgent(victim, v));
    }

    // Fires at the victim's current body until it dies; the k_kill of the death tick, if any.
    std::optional<MatchEventData> fightToTheKill(int max_ticks = 400) {
        PlayerInputState in;
        in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        in.controls.fire_held = true;
        for (int t = 0; t < max_ticks; ++t) {
            PlayerState const* v = agentById(server, victim);
            if (v == nullptr) return std::nullopt;
            in.controls.aim_target = v->live.body.position;
            in.controls.tick = server.state().tick;
            server.setInput(shooter, in);
            server.tick();
            for (MatchEventData const& e : server.matchEvents()) {
                if (e.kind == MatchEventKind::k_kill && e.subject_agent == victim) return e;
            }
        }
        return std::nullopt;
    }
};

TEST(GameServerDistanceTest, AMidairKillsDistanceEqualsTheLongestMidairKillStat) {
    DistanceFight f(DistanceMode::k_live, true);
    std::optional<MatchEventData> const kill = f.fightToTheKill();
    ASSERT_TRUE(kill.has_value()) << "test setup: the airborne victim must die";
    ASSERT_EQ(kill->value, k_kill_value_midair) << "test setup: the kill must be a midair";
    EXPECT_GT(kill->distance_mm, 0);
    auto const row = f.server.matchStats().match.rows.find(f.shooter);
    ASSERT_NE(row, f.server.matchStats().match.rows.end());
    ASSERT_TRUE(row->second.longest_midair_kill.set);
    EXPECT_EQ(kill->distance_mm, row->second.longest_midair_kill.value);
}

TEST(GameServerDistanceTest, AMidairKillsDistanceIsTheSameInWarmupAndRoam) {
    DistanceFight live(DistanceMode::k_live, true);
    std::optional<MatchEventData> const reference = live.fightToTheKill();
    ASSERT_TRUE(reference.has_value() && reference->value == k_kill_value_midair)
        << "test setup: a live midair kill";
    for (DistanceMode const mode : {DistanceMode::k_warmup, DistanceMode::k_roam}) {
        DistanceFight f(mode, true);
        std::optional<MatchEventData> const kill = f.fightToTheKill();
        ASSERT_TRUE(kill.has_value()) << static_cast<int>(mode);
        EXPECT_EQ(kill->value, k_kill_value_midair) << static_cast<int>(mode);
        EXPECT_EQ(kill->distance_mm, reference->distance_mm) << static_cast<int>(mode);
    }
}

TEST(GameServerDistanceTest, AGroundedKillCarriesNoDistance) {
    DistanceFight f(DistanceMode::k_live, false);
    std::optional<MatchEventData> const kill = f.fightToTheKill();
    ASSERT_TRUE(kill.has_value()) << "test setup: the grounded victim must die";
    ASSERT_EQ(kill->value, 0) << "test setup: not a midair";
    EXPECT_EQ(kill->distance_mm, 0);
}

TEST(GameServerDistanceTest, AnOwnBlastSelfKillReadsEnvironment) {
    GameServer server{makeFlatMap(), Slice{}, 512};
    ModeRules rules = rulesFor(ModeKind::k_ffa);
    rules.warmup_s = 0;
    rules.time_limit_s = 0;
    server.setModeRules(rules);
    std::uint64_t const id = server.addAgent(makeDuelist(0.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 50)) << "test setup";
    for (int t = 0; t < 5; ++t) server.tick();
    PlayerState self = makeDuelist(0.0);
    self.spawn = agentById(server, id)->spawn;
    self.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_imploder_m;
    ASSERT_TRUE(server.resetAgent(id, self));

    PlayerInputState in;
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    in.controls.fire_held = true;
    in.controls.aim_target =
        Vec3Point<ExactLength>{exactLengthFromMm(100), 0 * mm, exactLengthFromMm(-2000)};
    std::optional<MatchEventData> kill;
    for (int t = 0; t < 400 && !kill; ++t) {
        in.controls.tick = server.state().tick;
        server.setInput(id, in);
        server.tick();
        for (MatchEventData const& e : server.matchEvents()) {
            if (e.kind == MatchEventKind::k_kill && e.subject_agent == id) kill = e;
        }
    }
    ASSERT_TRUE(kill.has_value()) << "test setup: the own blast must kill";
    EXPECT_EQ(kill->other_agent, id);
    EXPECT_EQ(kill->detail, k_kill_detail_environment);
}

// --- GameServer::matchSummaries row score -------------------------------------------

// What one summary tick left behind: the summaries and the teamless tally read on that tick.
struct SummaryTick {
    std::vector<MatchSummary> summaries;
    std::map<std::uint64_t, std::int64_t> agent_kills;
};

// Ticks (with `shooter`, when set, firing at the (3000, 0, 1500) point) until a tick leaves a
// summary; returns that tick's summaries and agent_kills, or no summaries.
SummaryTick tickUntilSummary(GameServer& server, int max_ticks,
                             std::optional<std::uint64_t> shooter = std::nullopt) {
    PlayerInputState in;
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    in.controls.fire_held = true;
    in.controls.aim_target = Vec3Point<ExactLength>{3000 * mm, 0 * mm, 1500 * mm};
    for (int t = 0; t < max_ticks; ++t) {
        if (shooter) {
            in.controls.tick = server.state().tick;
            server.setInput(*shooter, in);
        }
        server.tick();
        if (!server.matchSummaries().empty()) {
            if (shooter) server.setInput(*shooter, PlayerInputState{});
            return {server.matchSummaries(), server.match().agent_kills};
        }
    }
    return {};
}

std::int64_t tallyOf(std::map<std::uint64_t, std::int64_t> const& tally, std::uint64_t id) {
    auto const it = tally.find(id);
    return it == tally.end() ? 0 : it->second;
}

SummaryRow const* summaryRowOf(MatchSummary const& s, std::uint64_t id) {
    auto const it = std::find_if(s.rows.begin(), s.rows.end(),
                                 [&](SummaryRow const& r) { return r.agent_id == id; });
    return it == s.rows.end() ? nullptr : &*it;
}

std::int64_t baseScore(SummaryRow const& row, ScoringKind scoring) {
    return scoreFor(row.base.kills, row.base.damage_dealt, row.base.captures, row.base.returns,
                    scoreWeightsFor(scoring));
}

// A tdm server with two duelists on opposing teams, `shooter` at x = 0 facing `target` at 3000.
struct TdmPair {
    explicit TdmPair(ModeRules const& rules) {
        server.setModeRules(rules);
        shooter = server.addAgent(makeDuelist(0.0));
        target = server.addAgent(makeDuelist(3000.0));
        EXPECT_TRUE(server.assignTeam(shooter, 1));
        EXPECT_TRUE(server.assignTeam(target, 2));
    }
    GameServer server{makeFlatMap(), Slice{}, 1024};
    std::uint64_t shooter = 0;
    std::uint64_t target = 0;
};

ModeRules teamlessKillRules() {
    ModeRules rules = rulesFor(ModeKind::k_ffa);
    rules.scoring = ScoringKind::k_kills;
    rules.life = LifeKind::k_continuous;
    rules.warmup_s = 0;
    rules.intermission_s = 5;
    return rules;
}

TEST(GameServerSummaryScoreTest, TeamlessKillScoringRowsCarryTheTallyForAgentZeroAndNoEntry) {
    ModeRules rules = teamlessKillRules();
    rules.score_limit = 1;
    rules.time_limit_s = 0;
    GameServer server(makeFlatMap(), KilledPair::world(), 1024);
    server.setModeRules(rules);
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 2000));
    SummaryTick const end = tickUntilSummary(server, 400, KilledPair::k_shooter);
    ASSERT_FALSE(end.summaries.empty()) << "agent 0's kill reaches the score limit";
    ASSERT_GT(tallyOf(end.agent_kills, KilledPair::k_shooter), 0) << "setup: agent 0 banked";
    ASSERT_EQ(end.agent_kills.count(KilledPair::k_victim), 0u) << "setup: no entry";
    for (MatchSummary const& s : end.summaries) {
        SummaryRow const* shooter = summaryRowOf(s, KilledPair::k_shooter);
        SummaryRow const* victim = summaryRowOf(s, KilledPair::k_victim);
        ASSERT_NE(shooter, nullptr);
        ASSERT_NE(victim, nullptr);
        EXPECT_EQ(shooter->score, tallyOf(end.agent_kills, KilledPair::k_shooter));
        EXPECT_EQ(victim->score, 0);
        for (SummaryRow const& row : s.rows) {
            EXPECT_EQ(row.score, tallyOf(end.agent_kills, row.agent_id)) << row.agent_id;
        }
    }
}

TEST(GameServerSummaryScoreTest, TeamlessKillsThatBankNothingScoreTheTallyNotTheKills) {
    ModeRules rules = teamlessKillRules();
    rules.flag_kill_others = 0;  // a kill without a flag banks nothing
    rules.score_limit = 0;
    rules.time_limit_s = 2;
    KilledPair p(rules);
    ASSERT_TRUE(p.live);
    ASSERT_TRUE(p.killed);
    SummaryTick const end = tickUntilSummary(p.server, 600);
    ASSERT_FALSE(end.summaries.empty()) << "the time limit ends the match";
    ASSERT_EQ(tallyOf(end.agent_kills, KilledPair::k_shooter), 0) << "setup: nothing banked";
    for (MatchSummary const& s : end.summaries) {
        SummaryRow const* shooter = summaryRowOf(s, KilledPair::k_shooter);
        ASSERT_NE(shooter, nullptr);
        ASSERT_GT(shooter->base.kills, 0) << "setup: the kill is in the row";
        EXPECT_EQ(shooter->score, tallyOf(end.agent_kills, KilledPair::k_shooter));
        EXPECT_NE(shooter->score, baseScore(*shooter, ScoringKind::k_kills));
    }
}

TEST(GameServerSummaryScoreTest, TeamModeRowsScoreTheirBaseWithTheModeWeights) {
    ModeRules rules = rulesFor(ModeKind::k_tdm);
    rules.warmup_s = 0;
    rules.score_limit = 0;
    rules.time_limit_s = 2;
    TdmPair p(rules);
    ASSERT_TRUE(tickUntilPhase(p.server, MatchPhase::k_live, 2000));
    SummaryTick const end = tickUntilSummary(p.server, 600, p.shooter);
    ASSERT_FALSE(end.summaries.empty());
    ScoringKind const scoring = p.server.modeRules().scoring;
    bool any_positive = false;
    for (MatchSummary const& s : end.summaries) {
        for (SummaryRow const& row : s.rows) {
            EXPECT_EQ(row.score, baseScore(row, scoring)) << row.agent_id;
            any_positive = any_positive || row.score > 0;
        }
    }
    EXPECT_TRUE(any_positive) << "setup: the kill scores";
}

TEST(GameServerSummaryScoreTest, RoundBasedRowsScoreTheirBaseWithTheModeWeights) {
    GameServer server(makeFlatMap(), Slice{}, 512);
    server.setModeRules(instantDuelRules(1));
    std::uint64_t const a = server.addAgent(makeDuelist(0.0));
    std::uint64_t const b = server.addAgent(makeDuelist(3000.0));
    server.joinQueue(a);
    server.joinQueue(b);
    server.tick();
    server.resetAgent(a, makeDuelist(0.0));
    server.resetAgent(b, makeDuelist(3000.0));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 4));
    SummaryTick const end = tickUntilSummary(server, 400, a);
    ASSERT_FALSE(end.summaries.empty());
    ScoringKind const scoring = server.modeRules().scoring;
    bool any_positive = false;
    for (MatchSummary const& s : end.summaries) {
        ASSERT_EQ(s.mode, ModeKind::k_duel);
        for (SummaryRow const& row : s.rows) {
            EXPECT_EQ(row.score, baseScore(row, scoring)) << row.agent_id;
            any_positive = any_positive || row.score > 0;
        }
    }
    EXPECT_TRUE(any_positive) << "setup: the winning kill scores";
}

// --- setAgentRole / agentRole ------------------------------------------------------

constexpr std::array<PlayerRole, k_player_role_count> k_every_role{
    PlayerRole::k_flex, PlayerRole::k_capper, PlayerRole::k_offense, PlayerRole::k_defense,
    PlayerRole::k_on_flag};

// A flat map with a flag stand per team, for a CTF server.
GameMap ctfMap(double far_stand_x_mm = 20000.0) {
    GameMap map = makeFlatMap();
    map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, 0.0, 0.0, 0.0});
    map.objectives.push_back(
        MapObjective{ObjectiveKind::k_flag_stand, 2, far_stand_x_mm, 0.0, 0.0});
    return map;
}

ModeRules ctfRules() {
    ModeRules rules = rulesFor(ModeKind::k_ctf);
    rules.kind = ModeKind::k_ctf;
    rules.team_count = 2;
    return rules;
}

TEST(AgentRoleTest, AnAgentOnEitherTeamRecordsEveryRole) {
    GameServer server(ctfMap(), Slice{}, 64);
    server.setModeRules(ctfRules());
    std::uint64_t const red = server.addAgent(makeAgent(5000.0, 1000.0));
    std::uint64_t const blue = server.addAgent(makeAgent(8000.0, 1000.0));
    ASSERT_TRUE(server.assignTeam(red, 1));
    ASSERT_TRUE(server.assignTeam(blue, 2));
    for (PlayerRole const role : k_every_role) {
        EXPECT_TRUE(server.setAgentRole(red, role));
        EXPECT_EQ(server.agentRole(red), role);
        EXPECT_TRUE(server.setAgentRole(blue, role));
        EXPECT_EQ(server.agentRole(blue), role);
    }
}

TEST(AgentRoleTest, ASpectatorATeamlessAgentAndAnUnknownIdAreRefused) {
    GameServer server(ctfMap(), Slice{}, 64);
    server.setModeRules(ctfRules());
    std::uint64_t const watcher = server.addAgent(makeAgent(5000.0, 1000.0));
    std::uint64_t const teamless = server.addAgent(makeAgent(8000.0, 1000.0));
    server.assignSpectator(watcher);
    ASSERT_EQ(server.teamOf(teamless), 0);

    EXPECT_FALSE(server.setAgentRole(watcher, PlayerRole::k_defense));
    EXPECT_EQ(server.agentRole(watcher), PlayerRole::k_flex);
    EXPECT_FALSE(server.setAgentRole(teamless, PlayerRole::k_defense));
    EXPECT_EQ(server.agentRole(teamless), PlayerRole::k_flex);
    EXPECT_FALSE(server.setAgentRole(9999, PlayerRole::k_defense));
    EXPECT_EQ(server.agentRole(9999), PlayerRole::k_flex);
}

TEST(AgentRoleTest, AModeWithoutRolesRefusesAndReadsNullopt) {
    GameServer server(makeFlatMap(), Slice{}, 64);
    std::uint64_t const id = server.addAgent(makeAgent(0.0, 1000.0));

    server.setModeRules(rulesFor(ModeKind::k_ffa));
    EXPECT_FALSE(server.setAgentRole(id, PlayerRole::k_capper)) << "team 0 in a teamless mode";
    EXPECT_EQ(server.agentRole(id), std::nullopt);

    server.setModeRules(rulesFor(ModeKind::k_tdm));
    ASSERT_TRUE(server.assignTeam(id, 1));
    EXPECT_FALSE(server.setAgentRole(id, PlayerRole::k_capper)) << "a numbered team in TDM";
    EXPECT_EQ(server.agentRole(id), std::nullopt);
}

TEST(AgentRoleTest, AnAgentThatNeverPickedAndABotReadFlex) {
    GameServer server(ctfMap(), Slice{}, 64);
    server.setModeRules(ctfRules());
    // A bot is a body the host composes into the world with its own team (resetWorld records it).
    std::uint64_t const bot_id = 50;
    WorldState world;
    world.agents = {makeAgent(8000.0, 1000.0, bot_id)};
    world.agents.back().spawn.team_id = 2;
    server.resetWorld(ctfMap(), world);
    ASSERT_EQ(server.teamOf(bot_id), 2) << "test setup: the bot is on a numbered team";
    std::uint64_t const player = server.addAgent(makeAgent(5000.0, 1000.0));
    ASSERT_TRUE(server.assignTeam(player, 1));
    EXPECT_EQ(server.agentRole(player), PlayerRole::k_flex);
    EXPECT_EQ(server.agentRole(bot_id), PlayerRole::k_flex);
}

TEST(AgentRoleTest, AssigningTheSameTeamAgainKeepsTheRole) {
    GameServer server(ctfMap(), Slice{}, 64);
    server.setModeRules(ctfRules());
    std::uint64_t const id = server.addAgent(makeAgent(5000.0, 1000.0));
    ASSERT_TRUE(server.assignTeam(id, 1));
    ASSERT_TRUE(server.setAgentRole(id, PlayerRole::k_defense));
    ASSERT_TRUE(server.assignTeam(id, 1));
    EXPECT_EQ(server.agentRole(id), PlayerRole::k_defense);
}

TEST(AgentRoleTest, DeathAndRespawnKeepTheRole) {
    GameServer server(ctfMap(), Slice{}, 64);
    server.setModeRules(ctfRules());
    std::uint64_t const id = server.addAgent(makeAgent(5000.0, 1000.0));
    ASSERT_TRUE(server.assignTeam(id, 1));
    ASSERT_TRUE(server.setAgentRole(id, PlayerRole::k_on_flag));
    ASSERT_TRUE(server.killAgent(id));
    server.tick();
    ASSERT_FALSE(hasAgent(server.state(), id));
    EXPECT_EQ(server.agentRole(id), PlayerRole::k_on_flag) << "dead";
    PlayerState respawned = makeAgent(5000.0, 1000.0);
    respawned.spawn.team_id = 1;
    server.resetAgent(id, respawned);
    server.tick();
    EXPECT_EQ(server.agentRole(id), PlayerRole::k_on_flag) << "respawned";
}

TEST(AgentRoleTest, ResetWorldKeepsTheRoleOfAnAgentOnTheSameTeam) {
    GameServer server(ctfMap(), Slice{}, 64);
    server.setModeRules(ctfRules());
    std::uint64_t const bodied = server.addAgent(makeAgent(5000.0, 1000.0));
    std::uint64_t const bodiless = server.addAgent(makeAgent(8000.0, 1000.0));
    ASSERT_TRUE(server.assignTeam(bodied, 1));
    ASSERT_TRUE(server.assignTeam(bodiless, 2));
    ASSERT_TRUE(server.setAgentRole(bodied, PlayerRole::k_capper));
    ASSERT_TRUE(server.setAgentRole(bodiless, PlayerRole::k_defense));

    WorldState fresh;
    fresh.agents = {makeAgent(5000.0, 1000.0, bodied)};
    fresh.agents.back().spawn.team_id = 1;
    server.resetWorld(ctfMap(), fresh);
    EXPECT_EQ(server.agentRole(bodied), PlayerRole::k_capper);
    EXPECT_EQ(server.agentRole(bodiless), PlayerRole::k_defense);
}

TEST(AgentRoleTest, ResetWorldOntoAnotherCtfMapKeepsTheRole) {
    GameServer server(ctfMap(), Slice{}, 64);
    server.setModeRules(ctfRules());
    std::uint64_t const id = server.addAgent(makeAgent(5000.0, 1000.0));
    ASSERT_TRUE(server.assignTeam(id, 2));
    ASSERT_TRUE(server.setAgentRole(id, PlayerRole::k_offense));
    server.resetWorld(ctfMap(14000.0), WorldState{});
    ASSERT_EQ(server.modeRules().kind, ModeKind::k_ctf);
    EXPECT_EQ(server.agentRole(id), PlayerRole::k_offense);
}

TEST(AgentRoleTest, SetModeRulesWithTheSameCtfRulesKeepsTheRole) {
    GameServer server(ctfMap(), Slice{}, 64);
    server.setModeRules(ctfRules());
    std::uint64_t const id = server.addAgent(makeAgent(5000.0, 1000.0));
    ASSERT_TRUE(server.assignTeam(id, 1));
    ASSERT_TRUE(server.setAgentRole(id, PlayerRole::k_offense));
    server.setModeRules(ctfRules());
    EXPECT_EQ(server.agentRole(id), PlayerRole::k_offense);
}

TEST(AgentRoleTest, AssignTeamOntoTheOtherTeamResetsTheRole) {
    GameServer server(ctfMap(), Slice{}, 64);
    server.setModeRules(ctfRules());
    std::uint64_t const id = server.addAgent(makeAgent(5000.0, 1000.0));
    ASSERT_TRUE(server.assignTeam(id, 1));
    ASSERT_TRUE(server.setAgentRole(id, PlayerRole::k_capper));
    ASSERT_TRUE(server.assignTeam(id, 2));
    EXPECT_EQ(server.agentRole(id), PlayerRole::k_flex);
}

TEST(AgentRoleTest, AssignAutoTeamOntoTheOtherTeamResetsTheRole) {
    GameServer server(ctfMap(), Slice{}, 64);
    server.setModeRules(ctfRules());
    std::uint64_t const a = server.addAgent(makeAgent(3000.0, 1000.0));
    std::uint64_t const b = server.addAgent(makeAgent(5000.0, 1000.0));
    ASSERT_TRUE(server.assignTeam(a, 1));
    ASSERT_TRUE(server.assignTeam(b, 1));
    ASSERT_TRUE(server.setAgentRole(b, PlayerRole::k_capper));
    ASSERT_EQ(server.assignAutoTeam(b), 2) << "test setup: team 2 is empty";
    EXPECT_EQ(server.agentRole(b), PlayerRole::k_flex);
}

TEST(AgentRoleTest, AssignSpectatorResetsTheRole) {
    GameServer server(ctfMap(), Slice{}, 64);
    server.setModeRules(ctfRules());
    std::uint64_t const id = server.addAgent(makeAgent(5000.0, 1000.0));
    ASSERT_TRUE(server.assignTeam(id, 1));
    ASSERT_TRUE(server.setAgentRole(id, PlayerRole::k_capper));
    server.assignSpectator(id);
    ASSERT_TRUE(server.assignTeam(id, 1));
    EXPECT_EQ(server.agentRole(id), PlayerRole::k_flex) << "back on the same team, no record";
}

TEST(AgentRoleTest, RemoveAgentErasesTheRole) {
    GameServer server(ctfMap(), Slice{}, 64);
    server.setModeRules(ctfRules());
    std::uint64_t const id = server.addAgent(makeAgent(5000.0, 1000.0));
    ASSERT_TRUE(server.assignTeam(id, 1));
    ASSERT_TRUE(server.setAgentRole(id, PlayerRole::k_capper));
    server.removeAgent(id);
    EXPECT_EQ(server.agentRole(id), PlayerRole::k_flex);
}

TEST(AgentRoleTest, SwitchingToTdmAndBackErasesTheRole) {
    GameServer server(ctfMap(), Slice{}, 64);
    server.setModeRules(ctfRules());
    std::uint64_t const id = server.addAgent(makeAgent(5000.0, 1000.0));
    ASSERT_TRUE(server.assignTeam(id, 1));
    ASSERT_TRUE(server.setAgentRole(id, PlayerRole::k_capper));
    server.setModeRules(rulesFor(ModeKind::k_tdm));
    EXPECT_EQ(server.agentRole(id), std::nullopt);
    server.setModeRules(ctfRules());
    ASSERT_EQ(server.teamOf(id), 1);
    EXPECT_EQ(server.agentRole(id), PlayerRole::k_flex);
}

TEST(AgentRoleTest, SetModeRulesKeepsTeamsEvenWhenTheTeamCountDrops) {
    GameServer server(ctfMap(), Slice{}, 64);
    ModeRules four = rulesFor(ModeKind::k_tdm);
    four.team_count = 4;
    server.setModeRules(four);
    std::uint64_t const low = server.addAgent(makeAgent(3000.0, 1000.0));
    std::uint64_t const high = server.addAgent(makeAgent(5000.0, 1000.0));
    ASSERT_TRUE(server.assignTeam(low, 1));
    ASSERT_TRUE(server.assignTeam(high, 4));

    ModeRules two = four;
    two.team_count = 2;
    server.setModeRules(two);
    EXPECT_EQ(server.teamOf(low), 1);
    EXPECT_EQ(server.teamOf(high), 4) << "a team above the new count is kept";

    server.setModeRules(ctfRules());
    EXPECT_EQ(server.teamOf(low), 1) << "a kind change keeps teams too";
    EXPECT_EQ(server.teamOf(high), 4);
}

// ============================================================================
// The verdict's winner in matchEvents and matchSummaries
// ============================================================================

TEST(GameServerVerdictTest, TheEgoLeadingTheTallyAtATeamlessTimeLimitWinsOverAHigherTopScorer) {
    WorldState initial;
    initial.agents = {makeDuelist(-3000.0)};
    initial.agents[0].spawn.agent_id = k_ego_agent_id;
    GameServer server{makeFlatMap(), initial, 512};
    ModeRules rules = teamlessKillRules();
    rules.score_limit = 0;
    rules.time_limit_s = 600;
    rules.overtime_min = 0;
    server.setModeRules(rules);
    std::uint64_t const damager = server.addAgent(makeDuelist(0.0));
    PlayerState sponge = makeDuelist(3000.0);
    sponge.live.vitals.armor = 1'000'000'000;
    std::uint64_t const target = server.addAgent(sponge);
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 50));
    server.tick();

    for (int round = 0; round < 200 && ffaScoreOf(server, damager) <= 300; ++round) {
        fireAt(server, damager, 3000.0, 100);
    }
    ASSERT_GT(ffaScoreOf(server, damager), 300);
    ASSERT_TRUE(hasAgent(server.state(), target));
    ASSERT_TRUE(tickUntilKilled(server, k_ego_agent_id, damager, 400));
    ASSERT_EQ(server.match().phase, MatchPhase::k_live) << "setup: the clock has not run out";

    constexpr int k_ticks = static_cast<int>(700'000'000'000LL / k_physics_tick_ns);
    std::optional<MatchEventData> end;
    std::vector<MatchSummary> summaries;
    for (int t = 0; t < k_ticks && !end; ++t) {
        server.tick();
        end = matchEndOf(server);
        summaries = server.matchSummaries();
    }
    ASSERT_TRUE(end.has_value()) << "the time limit ends the match";
    ASSERT_GT(tallyOf(server.match().agent_kills, k_ego_agent_id),
              tallyOf(server.match().agent_kills, damager))
        << "setup: the ego leads the tally";
    ASSERT_GT(ffaScoreOf(server, damager), ffaScoreOf(server, k_ego_agent_id))
        << "setup: the top scorer alone would name the damager";
    EXPECT_EQ(end->subject_agent, k_ego_agent_id);
    EXPECT_EQ(end->detail, k_verdict_detail_winner);
    ASSERT_EQ(summaries.size(), 1u);
    EXPECT_EQ(summaries[0].winner_agent, std::optional<std::uint64_t>{k_ego_agent_id});
}

ModeRules teamlessLivesRules(std::int32_t time_limit_s) {
    ModeRules rules = rulesFor(ModeKind::k_ffa);
    rules.scoring = ScoringKind::k_lives;
    rules.life = LifeKind::k_continuous;
    rules.score_limit = 3;
    rules.time_limit_s = time_limit_s;
    rules.overtime_min = 0;
    rules.warmup_s = 0;
    rules.intermission_s = 5;
    return rules;
}

TEST(GameServerVerdictTest, ATeamlessLivesEndNamesTheStatsTopScorer) {
    KilledPair p(teamlessLivesRules(2));
    ASSERT_TRUE(p.live);
    ASSERT_TRUE(p.killed);
    SummaryTick const end = tickUntilSummary(p.server, 600);
    ASSERT_EQ(end.summaries.size(), 1u) << "the time limit ends the match";
    std::optional<MatchEventData> const e = matchEndOf(p.server);
    ASSERT_TRUE(e.has_value());
    SummaryRow const* shooter = summaryRowOf(end.summaries[0], KilledPair::k_shooter);
    SummaryRow const* victim = summaryRowOf(end.summaries[0], KilledPair::k_victim);
    ASSERT_NE(shooter, nullptr);
    ASSERT_NE(victim, nullptr);
    ASSERT_GT(baseScore(*shooter, ScoringKind::k_lives), baseScore(*victim, ScoringKind::k_lives))
        << "setup: the kill makes the shooter the top scorer";
    EXPECT_EQ(e->subject_agent, KilledPair::k_shooter);
    EXPECT_EQ(e->detail, k_verdict_detail_winner);
    EXPECT_EQ(end.summaries[0].winner_agent, std::optional<std::uint64_t>{KilledPair::k_shooter});
    EXPECT_EQ(end.summaries[0].winner_team, 0);
}

TEST(GameServerVerdictTest, ATeamlessLivesEndWithASharedTopScoreHasNoWinner) {
    GameServer server(makeFlatMap(), KilledPair::world(), 1024);
    server.setModeRules(teamlessLivesRules(1));
    ASSERT_TRUE(tickUntilPhase(server, MatchPhase::k_live, 2000));
    SummaryTick const end = tickUntilSummary(server, 600);
    ASSERT_EQ(end.summaries.size(), 1u) << "the time limit ends the match";
    std::optional<MatchEventData> const e = matchEndOf(server);
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(e->subject_agent, 0u);
    EXPECT_EQ(e->detail, 0);
    EXPECT_FALSE(end.summaries[0].winner_agent.has_value());
}

TEST(GameServerVerdictTest, ATeamModeEndHasATeamWinnerAndNoAgentWinner) {
    ModeRules rules = rulesFor(ModeKind::k_tdm);
    rules.warmup_s = 0;
    rules.score_limit = 0;
    rules.time_limit_s = 10;
    rules.overtime_min = 0;
    TdmPair p(rules);
    ASSERT_TRUE(tickUntilPhase(p.server, MatchPhase::k_live, 2000));
    SummaryTick const end = tickUntilSummary(p.server, 5000, p.shooter);
    ASSERT_EQ(end.summaries.size(), 1u) << "the shooter's kill or the clock ends the match";
    EXPECT_FALSE(end.summaries[0].winner_agent.has_value());
    EXPECT_EQ(end.summaries[0].winner_team, p.server.teamOf(p.shooter))
        << "setup: the shooter's team leads";
    std::optional<MatchEventData> const e = matchEndOf(p.server);
    ASSERT_TRUE(e.has_value());
    EXPECT_EQ(e->subject_agent, 0u);
    EXPECT_EQ(e->detail, 0);
}

// --- Going live from warmup zeroes the stats ------------------------------------

// Tdm (the preset's team lives) with a warmup long enough for a warmup fight and no time limit.
ModeRules longWarmupTdmRules() {
    ModeRules rules = rulesFor(ModeKind::k_tdm);
    rules.warmup_s = 10;
    rules.time_limit_s = 0;
    return rules;
}

// Forces the warmup ready and ticks until the phase turns live, within the warmup's own length
// plus `extra_ticks`; returns whether it did.
bool tickToGoLive(GameServer& server, int extra_ticks) {
    std::int64_t const warmup_ticks =
        std::int64_t{server.modeRules().warmup_s} * k_second_ns / k_tick_ns;
    return tickUntilPhase(server, MatchPhase::k_live, static_cast<int>(warmup_ticks) + extra_ticks);
}

PlayerState respawnedTarget() {
    PlayerState p = makeDuelist(3000.0);
    p.spawn.team_id = 2;
    return p;
}

TEST(GameServerGoLiveStatsTest, TheGoLiveTickZeroesEveryRowAndKeepsTheIds) {
    TdmPair p(longWarmupTdmRules());
    ASSERT_EQ(p.server.match().phase, MatchPhase::k_warmup);
    ASSERT_TRUE(tickUntilKilled(p.server, p.shooter, p.target, 400));
    ASSERT_EQ(p.server.match().phase, MatchPhase::k_warmup) << "setup: a warmup kill";
    ASSERT_EQ(p.server.stats().count(p.shooter), 1u);
    ASSERT_EQ(p.server.stats().count(p.target), 1u);
    ASSERT_GT(p.server.stats().at(p.shooter).kills, 0) << "setup: warmup kills count";
    ASSERT_GT(p.server.stats().at(p.shooter).damage_dealt, 0) << "setup: warmup damage counts";

    ASSERT_TRUE(tickToGoLive(p.server, 50));
    EXPECT_EQ(p.server.stats().size(), 2u) << "the ids stay";
    ASSERT_EQ(p.server.stats().count(p.shooter), 1u);
    ASSERT_EQ(p.server.stats().count(p.target), 1u);
    for (auto const& [id, row] : p.server.stats()) {
        EXPECT_EQ(row, PlayerStats{}) << "row of agent " << id << " on the go-live tick";
    }
}

TEST(GameServerGoLiveStatsTest, AKillAfterGoLiveCountsOne) {
    TdmPair p(longWarmupTdmRules());
    ASSERT_TRUE(tickUntilKilled(p.server, p.shooter, p.target, 400));
    ASSERT_TRUE(tickToGoLive(p.server, 50));
    ASSERT_TRUE(p.server.resetAgent(p.target, respawnedTarget()));
    ASSERT_TRUE(tickUntilKilled(p.server, p.shooter, p.target, 400));
    ASSERT_EQ(p.server.match().phase, MatchPhase::k_live);
    EXPECT_EQ(p.server.stats().at(p.shooter).kills, 1);
    EXPECT_EQ(p.server.stats().at(p.target).deaths, 1);
}

TEST(GameServerGoLiveStatsTest, ADepartedPlayerKeepsARowOfZeros) {
    TdmPair p(longWarmupTdmRules());
    ASSERT_TRUE(tickUntilKilled(p.server, p.shooter, p.target, 400));
    p.server.removeAgent(p.target);
    ASSERT_FALSE(p.server.isPresent(p.target));
    ASSERT_EQ(p.server.stats().count(p.target), 1u);
    ASSERT_TRUE(tickToGoLive(p.server, 50));
    ASSERT_EQ(p.server.stats().count(p.target), 1u) << "a departed id keeps its row";
    EXPECT_EQ(p.server.stats().at(p.target), PlayerStats{});
}

TEST(GameServerGoLiveStatsTest, OnlyWarmupToLiveZeroesNotTheWayBackToWarmup) {
    ModeRules rules = longWarmupTdmRules();
    rules.score_limit = 1;  // one life per team: the first live kill ends the match
    rules.intermission_s = 1;
    TdmPair p(rules);
    ASSERT_TRUE(tickToGoLive(p.server, 50));
    ASSERT_TRUE(tickUntilKilled(p.server, p.shooter, p.target, 400));
    ASSERT_EQ(p.server.match().phase, MatchPhase::k_intermission) << "setup: the kill ends it";
    StatsTable const ended = p.server.stats();
    ASSERT_GT(ended.at(p.shooter).kills, 0);

    ASSERT_TRUE(tickUntilPhase(p.server, MatchPhase::k_warmup, 400));
    EXPECT_EQ(p.server.stats(), ended) << "live -> intermission -> warmup keeps the rows";

    ASSERT_TRUE(tickToGoLive(p.server, 50));
    ASSERT_EQ(p.server.stats().size(), ended.size());
    for (auto const& [id, row] : p.server.stats()) {
        EXPECT_EQ(row, PlayerStats{}) << "row of agent " << id << " after the next go-live";
    }
}

TEST(GameServerScoreboardScoreTest, ATdmAgentScoresZeroRightAfterGoLive) {
    TdmPair p(longWarmupTdmRules());
    ASSERT_TRUE(tickUntilKilled(p.server, p.shooter, p.target, 400));
    ASSERT_GT(p.server.scoreboardScore(p.shooter), 0) << "setup: the warmup kill scores";
    ASSERT_TRUE(tickToGoLive(p.server, 50));
    EXPECT_EQ(p.server.scoreboardScore(p.shooter), 0);
}

}  // namespace
}  // namespace unbound
