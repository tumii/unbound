#include "src/unbound/app/session.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <exception>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <unordered_set>
#include <variant>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/app/session_view.hpp"
#include "src/unbound/client/game_client.hpp"
#include "src/unbound/client/remote_explosion_feed.hpp"
#include "src/unbound/client/remote_projectile_reconstructor.hpp"
#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/peer.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/profile/profile_data.hpp"
#include "unbound/profile/thread_profile.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The look-ahead sound lead's one pure part: step a copy of the authoritative
// world forward, collect the explosions it predicts, dedup by projectile id.
// The session-thread wiring around it (scheduling at play_at_ns, pruning) is
// glue.
namespace unbound {
namespace {

/// \brief The game events `stream` delivers from every datagram `channel` received (each
///   through the stream, which owes the acks), with the stream's outgoing datagrams sent back out
///   through `channel` at stream time `now_ticks` -- a joining client's k_game_events path.
std::vector<NetGameEvent> receiveGameEvents(Channel& channel, ReliableStream& stream,
                                            std::int64_t now_ticks) {
    std::vector<std::vector<std::byte>> inner;
    for (auto& [from, dg] : channel.receive()) {
        if (!dg.empty()) stream.unwrap(std::move(dg), &inner);
    }
    std::vector<NetGameEvent> delivered;
    for (std::vector<std::byte> const& dg : inner) {
        if (messageType(dg) != MessageType::k_game_events) continue;
        std::vector<NetGameEvent> const events = decodeGameEvents(dg);
        delivered.insert(delivered.end(), events.begin(), events.end());
    }
    for (std::vector<std::byte>& out : stream.drainOutgoing(now_ticks)) {
        channel.send(std::move(out));
    }
    return delivered;
}

/// \brief Predicts one tick of `client` from `input` and sends what a joining client sends for it
///   through `channel`: the stamped controls (k_inputs) and, when the tick acted, its actions
///   (k_actions).
void sendPredicted(GameClient& client, PlayerInputState const& input, Channel& channel) {
    PredictedTick const predicted = client.predict(input);
    channel.send(encodeInputs({predicted.controls}));
    if (!predicted.actions.empty()) channel.send(encodeActions(predicted.actions));
}

// A default-constructed agent with the Light suit's own energy/armor maxima and a full arm pouch
// -- what a spawn factory gives a fresh body (PlayerState itself defaults all three to 0).
PlayerState freshAgent() {
    PlayerState state;
    state.live.vitals.energy = suit::describe(state.spawn.suit_type).energy;
    state.live.vitals.armor = suit::describe(state.spawn.suit_type).armor;
    state.live.arm.items_ready = armCapacity(state.spawn.suit_type, state.live.arm.item);
    return state;
}

using namespace mp_units::si::unit_symbols;

// Flat ground at z=0, up-normal everywhere -- no on-disk asset needed.
GameMap makeFlatMap() {
    GameMap map;
    map.width_m = 2000.0;
    map.depth_m = 2000.0;
    map.cell_size_m = 2000.0;
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {0.0F, 0.0F, 0.0F, 0.0F};
    layer.normals_xyz_m = {0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F};
    map.layers.push_back(layer);
    return map;
}

// A disc a hair above the ground, driven straight down: stepProjectile clamps
// it to the surface next tick and despawns it (non-bouncing), spawning its
// explosion -- so the look-ahead sees a detonation one tick out.
WorldState worldWithImminentDisc(std::uint64_t disc_id) {
    WorldState world;
    world.tick = tickFromNanos(0);
    world.rules.slice = Slice{};
    ProjectileState disc;
    disc.spawn.id = disc_id;
    disc.spawn.owner = 7;
    disc.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    disc.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 200 * mm};
    disc.live.prev_position = disc.live.position;
    disc.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -50'000 * mm / s};
    world.projectiles.push_back(disc);
    return world;
}

TEST(LookAheadExplosionsTest, EmptyWhenNothingIsAloft) {
    GameMap const map = makeFlatMap();
    WorldState world;
    world.tick = tickFromNanos(0);
    std::unordered_set<std::uint64_t> scheduled;
    EXPECT_TRUE(lookAheadExplosions(world, WorldInput{}, map, 3, &scheduled).empty());
    EXPECT_TRUE(scheduled.empty());
}

TEST(LookAheadExplosionsTest, PredictsAnImminentDetonationTaggedWithItsIdAndOffset) {
    GameMap const map = makeFlatMap();
    WorldState const world = worldWithImminentDisc(12345);
    std::unordered_set<std::uint64_t> scheduled;

    std::vector<PredictedExplosion> const predicted =
        lookAheadExplosions(world, WorldInput{}, map, 3, &scheduled);

    ASSERT_EQ(predicted.size(), 1u);
    EXPECT_EQ(predicted[0].projectile_id, 12345u);
    EXPECT_EQ(predicted[0].ticks_ahead, 1);    // ground impact on the first look-ahead step
    EXPECT_TRUE(scheduled.count(12345u) > 0);  // recorded in the dedup set
}

TEST(LookAheadExplosionsTest, AlreadyScheduledIdIsNotReported) {
    GameMap const map = makeFlatMap();
    WorldState const world = worldWithImminentDisc(12345);
    std::unordered_set<std::uint64_t> scheduled = {12345u};  // as if a prior tick scheduled it

    EXPECT_TRUE(lookAheadExplosions(world, WorldInput{}, map, 3, &scheduled).empty());
}

TEST(LookAheadExplosionsTest, DoesNotMutateTheCallersWorld) {
    GameMap const map = makeFlatMap();
    WorldState world = worldWithImminentDisc(12345);
    std::unordered_set<std::uint64_t> scheduled;

    lookAheadExplosions(world, WorldInput{}, map, 3, &scheduled);

    // The look-ahead runs on a copy; the caller's world is untouched.
    ASSERT_EQ(world.projectiles.size(), 1u);
    EXPECT_EQ(world.projectiles[0].live.position.z, 200 * mm);
    EXPECT_FALSE(world.projectiles[0].live.should_despawn);
}

// heldInputForEgo's own doc contract: the entry whose AgentSpawn::agent_id matches ego_agent_id
// carries ego_input, matched BY ID -- here the ego sits at index 1, not the vector's front, so a
// by-position implementation would misapply the input.
TEST(HeldInputForEgoTest, EgoInputLandsOnTheMatchingAgentIdRegardlessOfPosition) {
    std::vector<PlayerState> agents(3);
    agents[0].spawn.agent_id = 5;
    agents[0].live.slots.current = 2;
    agents[1].spawn.agent_id = 0;  // the ego, deliberately not at index 0
    agents[2].spawn.agent_id = 9;
    agents[2].live.slots.current = 4;

    PlayerInputState ego_input;
    ego_input.controls.fire_held = true;
    ego_input.intents.select_slot = 3;
    ego_input.controls.view_yaw = 1234;

    WorldInput const result = heldInputForEgo(agents, /*ego_agent_id=*/0, ego_input);

    ASSERT_EQ(result.agent_inputs.size(), 3u);
    EXPECT_TRUE(result.agent_inputs[1].controls.fire_held);
    EXPECT_EQ(std::get<PlayerIntents>(result.agent_inputs[1].decisions).select_slot, 3);
    EXPECT_EQ(result.agent_inputs[1].controls.view_yaw, 1234);

    // Every other agent gets a no-op input: no command and no slot selection, so it never
    // switches.
    EXPECT_FALSE(result.agent_inputs[0].controls.fire_held);
    EXPECT_FALSE(std::get<PlayerIntents>(result.agent_inputs[0].decisions).select_slot.has_value());
    EXPECT_EQ(result.agent_inputs[0].controls.view_yaw, 0);
    EXPECT_FALSE(result.agent_inputs[2].controls.fire_held);
    EXPECT_FALSE(std::get<PlayerIntents>(result.agent_inputs[2].decisions).select_slot.has_value());
    EXPECT_EQ(result.agent_inputs[2].controls.view_yaw, 0);
}

TEST(HeldInputForEgoTest, ResultSizeAlwaysEqualsTheAgentSpanSize) {
    PlayerInputState const ego_input;

    EXPECT_EQ(heldInputForEgo({}, /*ego_agent_id=*/0, ego_input).agent_inputs.size(), 0u);

    std::vector<PlayerState> agents(5);
    for (std::size_t i = 0; i < agents.size(); ++i) agents[i].spawn.agent_id = i + 100;
    EXPECT_EQ(heldInputForEgo(agents, /*ego_agent_id=*/0, ego_input).agent_inputs.size(), 5u);
}

TEST(HeldInputForEgoTest, NoMatchingAgentIdYieldsAllDefaultInputs) {
    std::vector<PlayerState> agents(3);
    agents[0].spawn.agent_id = 1;
    agents[1].spawn.agent_id = 2;
    agents[2].spawn.agent_id = 3;

    PlayerInputState ego_input;
    ego_input.controls.fire_held = true;
    ego_input.intents.select_slot = 7;

    WorldInput const result = heldInputForEgo(agents, /*ego_agent_id=*/99, ego_input);

    ASSERT_EQ(result.agent_inputs.size(), 3u);
    for (std::size_t i = 0; i < result.agent_inputs.size(); ++i) {
        EXPECT_FALSE(result.agent_inputs[i].controls.fire_held) << "index " << i;
        EXPECT_FALSE(
            std::get<PlayerIntents>(result.agent_inputs[i].decisions).select_slot.has_value())
            << "index " << i;
    }
}

TEST(IsLocalConfirmedHitTest, TrueWhenTheLocalAgentDamagedSomeoneElse) {
    EXPECT_TRUE(isLocalConfirmedHit(DamageEvent{/*source_owner=*/0, /*target_agent=*/3, 10}, 0));
}

TEST(IsLocalConfirmedHitTest, FalseWhenTheDamageSourceIsSomeoneElse) {
    EXPECT_FALSE(isLocalConfirmedHit(DamageEvent{/*source_owner=*/3, /*target_agent=*/0, 10}, 0));
}

TEST(IsLocalConfirmedHitTest, FalseForSelfDamage) {
    // A disc jump catching its own blast: source_owner == target_agent.
    EXPECT_FALSE(isLocalConfirmedHit(DamageEvent{/*source_owner=*/0, /*target_agent=*/0, 5}, 0));
}

// A landing shock hit that forces a flag drop on an
// empty-energy target emits a real (non-self, non-sentinel) DamageEvent with amount == 0 --
// isLocalConfirmedHit's own doc requires amount > 0, so this must still confirm no hit even though
// source_owner != target_agent (the local agent's own shot did land on someone else, just for 0
// hitpoints).
TEST(IsLocalConfirmedHitTest, FalseForAZeroAmountHitOnSomeoneElse) {
    DamageEvent event;
    event.source_owner = 0;
    event.target_agent = 3;
    event.amount = 0;
    EXPECT_FALSE(isLocalConfirmedHit(event, /*local_agent_id=*/0))
        << "a zero-amount event (e.g. a shock hit forcing a drop on an empty-energy target) "
           "confirms no hit";
}

// makeSpawnState's own doc contract: the loadout's suit/weapons are copied in verbatim,
// current_slot starts on the occupied non-melee slot holding the LARGEST-category weapon
// (defaultSpawnSlot, unbound/game/loadout.hpp) -- the heavy default's largest is the mortar in the
// large slot (index 4), not the shotgun in the sidearm slot -- and every slot's cooldown starts
// at zero.
TEST(MakeSpawnStateTest, CopiesTheLoadoutSetsTheLargestWeaponsSlotAndZerosEveryCooldown) {
    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_heavy);

    PlayerState const spawn = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);

    EXPECT_EQ(spawn.spawn.suit_type, loadout.suit);
    EXPECT_EQ(spawn.spawn.loadout.weapons, loadout.weapons);
    EXPECT_EQ(spawn.live.slots.current, static_cast<std::uint8_t>(InventorySlot::k_weapon_4));
    for (NanosecondI64 const& cooldown : spawn.live.slots.cooldown_remaining) {
        EXPECT_EQ(cooldown, 0 * ns);
    }
}

// makeSpawnState's own doc comment also says it "copies loadout.grenade
// (the arm's modular grenade), sets arm.items_ready to suit::describe(loadout.suit).grenades (a
// full pouch), and zeros arm.refill_remaining_ns" -- a NON-default grenade spec here, so a spawn
// that merely defaulted the field (instead of actually copying it) would be caught.
TEST(MakeSpawnStateTest, CopiesTheLoadoutsGrenadeFillsAFullPouchAndZerosTheReloadTimer) {
    GameMap const map = makeFlatMap();
    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    setGrenade(loadout, weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover,
                                               weapon::PayloadType::k_impulse));

    PlayerState const spawn = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);

    EXPECT_EQ(weapon::behavior(spawn.spawn.arm_weapon), weapon::ImpactBehavior::k_hover);
    EXPECT_EQ(weapon::payload(spawn.spawn.arm_weapon), weapon::PayloadType::k_impulse);
    EXPECT_EQ(spawn.live.arm.items_ready, suit::describe(suit::SuitType::k_heavy).grenades);
    EXPECT_EQ(spawn.live.arm.refill_remaining_ns, 0 * ns);
}

// arm.items_ready == suit::describe(loadout.suit).grenades per suit
// (spawn gives arm.items_ready == grenadeCount(suit)), 3/4/5 for light/medium/heavy.
TEST(MakeSpawnStateTest, GrenadesReadyMatchesGrenadeCountForSuitForEverySuit) {
    GameMap const map = makeFlatMap();
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        PlayerState const spawn = makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit), 0 * ns);
        EXPECT_EQ(spawn.live.arm.items_ready, suit::describe(suit).grenades)
            << "suit " << static_cast<int>(suit);
    }
}

// Energy and armor start full for the loadout's own suit.
TEST(MakeSpawnStateTest, EnergyAndArmorAreTheSuitsOwnMaximaForEverySuit) {
    GameMap const map = makeFlatMap();
    for (auto i = 0U; i < toUnderlying(suit::SuitType::k_count); ++i) {
        auto const suit = static_cast<suit::SuitType>(i);
        PlayerState const spawn = makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit), 0 * ns);
        EXPECT_EQ(spawn.live.vitals.energy, suit::describe(suit).energy) << "suit " << i;
        EXPECT_EQ(spawn.live.vitals.armor, suit::describe(suit).armor) << "suit " << i;
    }
}

// makeSpawnState's own doc contract -- `spawn_hold_remaining_ns = spawn_hold`
// verbatim, whatever the caller passes.
TEST(MakeSpawnStateTest, SpawnHoldArgumentLandsInTheField) {
    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_light);

    PlayerState const held = makeSpawnState(map, 0.0, 0.0, loadout, 250'000'000 * ns);
    EXPECT_EQ(held.live.vitals.spawn_hold_remaining_ns, 250'000'000 * ns);

    PlayerState const live = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    EXPECT_EQ(live.live.vitals.spawn_hold_remaining_ns, 0 * ns);
}

// makeSpawnState's own doc contract -- magazine_rounds[i] stamped to
// magazineRounds(loadout.weapons[i]) (0 for a non-magazine weapon) and
// magazine_reload_remaining all-zero.
TEST(MakeSpawnStateTest, StampsMagazineRoundsFromTheLoadoutAndLeavesReloadTimersZero) {
    GameMap const map = makeFlatMap();
    Loadout loadout = defaultLoadout(suit::SuitType::k_light);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_impaler_s;

    PlayerState const spawn = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);

    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        EXPECT_EQ(spawn.live.slots.magazine_rounds[i], magazineRounds(loadout.weapons[i]))
            << "slot " << i;
        EXPECT_EQ(spawn.live.slots.magazine_reload_remaining[i], 0 * ns) << "slot " << i;
    }
    EXPECT_GT(spawn.live.slots.magazine_rounds[static_cast<std::size_t>(InventorySlot::k_weapon_2)],
              0)
        << "test setup: the impaler row must actually carry a magazine";
}

// makeSpawnStateOnSurface's own doc contract: z == surface_z + k_spawn_height_above_ground_mm,
// no map lookup at all.
TEST(MakeSpawnStateOnSurfaceTest, PlacesTheBodyAboveTheGivenSurfaceHeightWithNoMapLookup) {
    Loadout const loadout = defaultLoadout(suit::SuitType::k_light);

    PlayerState const spawn = makeSpawnStateOnSurface(0.0, 0.0, 5000.0, loadout, 0 * ns);

    EXPECT_NEAR(static_cast<double>(toMillimeters(spawn.live.body.position.z)),
                5000.0 + k_spawn_height_above_ground_mm, 1.0);
}

// makeSpawnState's own contract: the spawned arm carries the
// loadout's arm weapon and armItemForWeapon of it -- every throwable, the protector, the grapple
// and a fired arm weapon (the railgun, which also stays in weapons[k_arm]).
TEST(MakeSpawnStateOnSurfaceTest, TheArmCarriesTheLoadoutsArmWeaponAndItsItem) {
    std::vector<weapon::WeaponType> arm_weapons = {weapon::WeaponType::k_protector,
                                                   weapon::WeaponType::k_grapple};
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (weapon::isArmThrowable(d.type)) arm_weapons.push_back(d.type);
    }
    for (weapon::WeaponType const w : arm_weapons) {
        Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
        loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = w;
        ASSERT_TRUE(validateLoadout(loadout)) << weapon::name(w);

        PlayerState const spawn = makeSpawnStateOnSurface(0.0, 0.0, 0.0, loadout, 0 * ns);
        EXPECT_EQ(spawn.spawn.arm_weapon, w) << weapon::name(w);
        EXPECT_EQ(spawn.live.arm.item, armItemForWeapon(w)) << weapon::name(w);
    }

    Loadout loadout = defaultLoadout(suit::SuitType::k_heavy);
    setArmChoices(loadout, ArmItem::k_weapon, weapon::ImpactBehavior::k_bouncy,
                  weapon::PayloadType::k_explosive, weapon::WeaponType::k_railgun);
    PlayerState const spawn = makeSpawnStateOnSurface(0.0, 0.0, 0.0, loadout, 0 * ns);
    EXPECT_EQ(spawn.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)],
              weapon::WeaponType::k_railgun);
    EXPECT_EQ(spawn.live.arm.item, ArmItem::k_weapon);
}

// makeSpawnState(map, x, y, loadout, hold) delegates to makeSpawnStateOnSurface with surface_z =
// spawnSurfaceHeight(map, x, y) -- the doc contract, checked as equality of the two
// calls' own results (position, suit/weapons, current_slot) rather than any one field, since the
// whole point of "delegates" is that nothing else about the spawn differs either.
TEST(MakeSpawnStateOnSurfaceTest, MakeSpawnStateDelegatesToItWithSpawnSurfaceHeight) {
    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_heavy);
    double const surface_mm = spawnSurfaceHeight(map, 0.0 * mm, 0.0 * mm).numerical_value_in(mm);

    PlayerState const via_map = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    PlayerState const via_surface = makeSpawnStateOnSurface(0.0, 0.0, surface_mm, loadout, 0 * ns);

    EXPECT_EQ(via_map.live.body.position.x, via_surface.live.body.position.x);
    EXPECT_EQ(via_map.live.body.position.y, via_surface.live.body.position.y);
    EXPECT_EQ(via_map.live.body.position.z, via_surface.live.body.position.z);
    EXPECT_EQ(via_map.spawn.suit_type, via_surface.spawn.suit_type);
    EXPECT_EQ(via_map.spawn.loadout.weapons, via_surface.spawn.loadout.weapons);
    EXPECT_EQ(via_map.live.slots.current, via_surface.live.slots.current);
}

// spawnHoldFromDelay's own doc contract -- llround(s * 1e9) ns, 0 for a
// non-positive delay. 0.0049 is deliberately not a tick multiple: the rounding to nanoseconds
// happens here, never a floor to the nearest 10ms tick (that floor is step()'s job, not this
// function's).
TEST(SpawnHoldFromDelayTest, ZeroAndNegativeYieldZero) {
    EXPECT_EQ(spawnHoldFromDelay(0.0), 0 * ns);
    EXPECT_EQ(spawnHoldFromDelay(-1.0), 0 * ns);
}

TEST(SpawnHoldFromDelayTest, OneSecondIsOneBillionNanoseconds) {
    EXPECT_EQ(spawnHoldFromDelay(1.0), 1'000'000'000 * ns);
}

TEST(SpawnHoldFromDelayTest, SubTickDelayRoundsToTheNanosecondNotTheTick) {
    EXPECT_EQ(spawnHoldFromDelay(0.0049), 4'900'000 * ns);
}

// GameConfig::bots (bot count).
TEST(MakeWorldTest, ZeroBotsYieldsJustTheEgo) {
    GameMap const map = makeFlatMap();
    Slice const slice;
    PlayerState const ego =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
    std::mt19937 rng(0xB0715EEDu);

    WorldState const world = makeWorld(ego, slice, clampedTo(slice), map, rng,
                                       seedBotRoster(0, 0, k_ego_agent_id + 1), 0 * ns);

    ASSERT_EQ(world.agents.size(), 1u);
    EXPECT_EQ(world.agents[0].spawn.agent_id, k_ego_agent_id);
}

TEST(MakeWorldTest, DefaultThreeBotsAreUntagged) {
    GameMap const map = makeFlatMap();
    Slice const slice;
    PlayerState const ego =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
    std::mt19937 rng(0xB0715EEDu);

    WorldState const world = makeWorld(ego, slice, clampedTo(slice), map, rng,
                                       seedBotRoster(3, 0, k_ego_agent_id + 1), 0 * ns);

    ASSERT_EQ(world.agents.size(), 4u);  // ego + 3 bots
    EXPECT_EQ(world.agents[0].spawn.team_id, 0);
    for (std::size_t i = 1; i < world.agents.size(); ++i) {
        EXPECT_EQ(world.agents[i].spawn.team_id, 0);
    }
}

TEST(SpawnBotsTest, CountPastThreeCyclesSuits) {
    GameMap const map = makeFlatMap();
    Slice const slice;
    std::mt19937 rng(0xB0715EEDu);

    std::vector<PlayerState> const bots = spawnBots(
        map, slice, clampedTo(slice), rng, seedBotRoster(5, 0, k_ego_agent_id + 1), 0 * ns);

    ASSERT_EQ(bots.size(), 5u);
    std::vector<suit::SuitType> const expected = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                                  suit::SuitType::k_heavy, suit::SuitType::k_light,
                                                  suit::SuitType::k_medium};
    for (std::size_t i = 0; i < bots.size(); ++i) {
        EXPECT_EQ(bots[i].spawn.suit_type, expected[i]);
        EXPECT_EQ(bots[i].spawn.agent_id, k_ego_agent_id + 1 + i);
    }
}

// Both counters are published at once and survive a later setWorld, which
// otherwise rebuilds `local` from the world alone.
TEST(SessionViewBuilderTest, ForcedTeamMovesAndModeChangesSurviveSetWorld) {
    SessionViewBuilder builder;
    builder.setForcedTeamMoves(3);
    builder.setModeChanges(5);
    EXPECT_EQ(builder.current().local.forced_team_moves, 3u);
    EXPECT_EQ(builder.current().local.mode_changes, 5u);

    WorldState world;
    PlayerState ego;
    ego.spawn.agent_id = k_ego_agent_id;
    world.agents = {ego};
    builder.setWorld(world, k_ego_agent_id, Vec3i{}, ui::BodilessKind{}, 0);
    EXPECT_EQ(builder.current().local.forced_team_moves, 3u);
    EXPECT_EQ(builder.current().local.mode_changes, 5u);

    SnapshotBuffer<SessionView> buffer;
    builder.setModeChanges(6);
    builder.publish(&buffer);
    EXPECT_EQ(buffer.read().local.mode_changes, 6u);
    EXPECT_EQ(buffer.read().local.forced_team_moves, 3u);
}

// local.agent_id names the local player with or without a body; 0 is a real id.
TEST(SessionViewBuilderSetWorldTest, TheUnspawnedSentinelPublishesNoAgentId) {
    WorldState world;
    PlayerState other;
    other.spawn.agent_id = 0;
    world.agents = {other};
    SessionViewBuilder builder;
    builder.setWorld(world, k_unspawned_agent_id, Vec3i{}, ui::BodilessKind::k_owed, 1);
    EXPECT_EQ(builder.current().local.agent_id, std::nullopt);
    EXPECT_FALSE(builder.current().local.has_body);
}

TEST(SessionViewBuilderSetWorldTest, AnAbsentAgentKeepsItsIdWithoutABody) {
    WorldState world;
    PlayerState other;
    other.spawn.agent_id = 0;
    world.agents = {other};
    SessionViewBuilder builder;
    builder.setWorld(world, 7, Vec3i{}, ui::BodilessKind::k_owed, 2);
    EXPECT_EQ(builder.current().local.agent_id, std::optional<std::uint64_t>{7});
    EXPECT_FALSE(builder.current().local.has_body);
}

TEST(SessionViewBuilderSetWorldTest, AgentZeroPresentIsTheLocalBodyWithIdZero) {
    WorldState world;
    PlayerState ego;
    ego.spawn.agent_id = 0;
    world.agents = {ego};
    SessionViewBuilder builder;
    builder.setWorld(world, 0, Vec3i{}, ui::BodilessKind::k_owed, 0);
    EXPECT_EQ(builder.current().local.agent_id, std::optional<std::uint64_t>{0});
    EXPECT_TRUE(builder.current().local.has_body);
}

TEST(SessionViewBuilderTest, SetLocalPlayerCarriesTheAgentId) {
    SessionViewBuilder builder;
    for (std::optional<std::uint64_t> id :
         {std::optional<std::uint64_t>{0}, std::optional<std::uint64_t>{9},
          std::optional<std::uint64_t>{}}) {
        LocalPlayerView local;
        local.agent_id = id;
        builder.setLocalPlayer(local);
        EXPECT_EQ(builder.current().local.agent_id, id);
    }
}

// One body per roster entry, carrying that entry's own id, team and suit
// (a roster mixes /bot spawn batches, so neither ids nor teams need be uniform).
TEST(SpawnBotsTest, EachBodyTakesItsEntrysIdTeamAndSuit) {
    GameMap const map = makeFlatMap();
    Slice const slice;
    std::mt19937 rng(0xB0715EEDu);
    std::vector<BotEntry> const roster = {
        BotEntry{.agent_id = 40, .team = 1, .suit = suit::SuitType::k_heavy},
        BotEntry{.agent_id = 7, .team = 2, .suit = suit::SuitType::k_heavy},
        BotEntry{.agent_id = 91, .team = 2, .suit = suit::SuitType::k_medium},
    };

    std::vector<PlayerState> const bots =
        spawnBots(map, slice, clampedTo(slice), rng, roster, 0 * ns);

    ASSERT_EQ(bots.size(), roster.size());
    for (std::size_t i = 0; i < bots.size(); ++i) {
        EXPECT_EQ(bots[i].spawn.agent_id, roster[i].agent_id);
        EXPECT_EQ(bots[i].spawn.team_id, roster[i].team);
        EXPECT_EQ(bots[i].spawn.suit_type, roster[i].suit);
    }
}

TEST(SpawnBotsTest, AllBotsTakeTheGivenTeamId) {
    GameMap const map = makeFlatMap();
    Slice const slice;
    std::mt19937 rng(0xB0715EEDu);

    std::vector<PlayerState> const bots = spawnBots(
        map, slice, clampedTo(slice), rng, seedBotRoster(3, 2, k_ego_agent_id + 1), 0 * ns);

    for (PlayerState const& bot : bots) EXPECT_EQ(bot.spawn.team_id, 2);
}

// makeFlatMap's own extent plus one circular spawn zone bound to team 1, mirroring
// rules/spawn_select_test.cc's twoTeamZoneMap fixture shape.
GameMap makeFlatMapWithTeamZone(std::uint8_t team_id, double radius_mm) {
    GameMap map = makeFlatMap();
    SpawnZone zone;
    zone.footprint.shape = RegionShape::k_circle;
    zone.footprint.center_x_mm = 0.0;
    zone.footprint.center_y_mm = 0.0;
    zone.footprint.radius_mm = radius_mm;
    zone.team_id = team_id;
    map.spawn_zones.push_back(zone);
    return map;
}

// spawnBots' own doc contract: placement is fed to rules/spawn_select.hpp's selectSpawn, "which
// pulls it inside the team's spawn zone ... when the map declares one" -- every bot placed for a
// team with a declared zone must land inside that zone's own footprint.
TEST(SpawnBotsTest, EveryBotLandsInsideItsTeamsSpawnZoneOnAZonedMap) {
    GameMap const map = makeFlatMapWithTeamZone(/*team_id=*/1, /*radius_mm=*/3000.0);
    Slice const slice;
    std::mt19937 rng(0xB0715EEDu);

    std::vector<PlayerState> const bots = spawnBots(
        map, slice, clampedTo(slice), rng, seedBotRoster(4, 1, k_ego_agent_id + 1), 0 * ns);

    ASSERT_EQ(bots.size(), 4u);
    for (PlayerState const& bot : bots) {
        double const x_mm = static_cast<double>(toMillimeters(bot.live.body.position.x));
        double const y_mm = static_cast<double>(toMillimeters(bot.live.body.position.y));
        EXPECT_TRUE(pointInPlanShape(map, map.spawn_zones[0].footprint, x_mm, y_mm))
            << "bot at (" << x_mm << ", " << y_mm << ") landed outside its team's zone";
    }
}

// A map tiny enough (1mm half-extent) that the "random offset along slice" every bot's request
// starts from is certain to land well outside it: selectSpawn's own doc says an out-of-zone
// request "is first clamped to the map extent", and -- with no zone declared here at all -- that
// clamp is the WHOLE placement rule, so every returned bot must stay within it.
TEST(SpawnBotsTest, BotsAreClampedToTheMapExtentWhenNoZoneApplies) {
    GameMap map = makeFlatMap();
    map.width_m = 0.002;
    map.depth_m = 0.002;
    map.cell_size_m = 0.002;
    double const half_w_mm = map.width_m * 1000.0 / 2.0;
    double const half_d_mm = map.depth_m * 1000.0 / 2.0;
    Slice const slice;
    std::mt19937 rng(0xB0715EEDu);

    std::vector<PlayerState> const bots = spawnBots(
        map, slice, clampedTo(slice), rng, seedBotRoster(4, 0, k_ego_agent_id + 1), 0 * ns);

    ASSERT_EQ(bots.size(), 4u);
    for (PlayerState const& bot : bots) {
        double const x_mm = static_cast<double>(toMillimeters(bot.live.body.position.x));
        double const y_mm = static_cast<double>(toMillimeters(bot.live.body.position.y));
        EXPECT_LE(x_mm, half_w_mm + 1.0) << "x escaped the map extent";
        EXPECT_GE(x_mm, -half_w_mm - 1.0) << "x escaped the map extent";
        EXPECT_LE(y_mm, half_d_mm + 1.0) << "y escaped the map extent";
        EXPECT_GE(y_mm, -half_d_mm - 1.0) << "y escaped the map extent";
    }
}

// spawnBots' own doc contract's last clause: every pair placed in one batch stays at least
// k_bot_spawn_separation_mm apart in plan view. A non-zero, non-teamless team id (as
// AllBotsTakeTheGivenTeamId above also uses) so sameSide reads every earlier bot as a TEAMMATE, the
// case this separation applies to.
TEST(SpawnBotsTest, BotsInOneBatchClearMinBodyOverlapFromEachOther) {
    GameMap const map = makeFlatMap();
    Slice const slice;
    std::mt19937 rng(0xB0715EEDu);

    std::vector<PlayerState> const bots = spawnBots(
        map, slice, clampedTo(slice), rng, seedBotRoster(6, 1, k_ego_agent_id + 1), 0 * ns);

    ASSERT_EQ(bots.size(), 6u);
    for (std::size_t i = 0; i < bots.size(); ++i) {
        for (std::size_t j = i + 1; j < bots.size(); ++j) {
            double const dx_mm = static_cast<double>(toMillimeters(bots[i].live.body.position.x) -
                                                     toMillimeters(bots[j].live.body.position.x));
            double const dy_mm = static_cast<double>(toMillimeters(bots[i].live.body.position.y) -
                                                     toMillimeters(bots[j].live.body.position.y));
            EXPECT_GE(dx_mm * dx_mm + dy_mm * dy_mm,
                      k_bot_spawn_separation_mm * k_bot_spawn_separation_mm)
                << "bots " << i << " and " << j << " are too close";
        }
    }
}

// spawnBots' own doc contract: `constraint` is forwarded to selectSpawn as its clamp plane
// (rules/spawn_select.hpp), which -- when present -- walks a colliding bot's relocation only
// along that plane's own direction. A diagonal slice (never axis-aligned) so a bot that
// happened to land on an axis wouldn't hide a real off-slice escape, and enough bots (20, on a
// map this size) that some of them are certain to need relocating to clear each other's
// separation -- every one of them, including those, must still lie exactly on the line.
TEST(SpawnBotsTest, ClampedBotsLandExactlyOnTheSlice) {
    GameMap const map = makeFlatMap();
    Slice const slice{Vec3d{0.0, 0.0, 0.0}, normalized(Vec3d{1.0, 1.0, 0.0})};
    std::mt19937 rng(0xB0715EEDu);

    std::vector<PlayerState> const bots = spawnBots(
        map, slice, clampedTo(slice), rng, seedBotRoster(20, 1, k_ego_agent_id + 1), 0 * ns);

    ASSERT_EQ(bots.size(), 20u);
    for (PlayerState const& bot : bots) {
        double const x_mm = static_cast<double>(toMillimeters(bot.live.body.position.x));
        double const y_mm = static_cast<double>(toMillimeters(bot.live.body.position.y));
        double const cross = (x_mm - slice.origin.x) * slice.direction.y -
                             (y_mm - slice.origin.y) * slice.direction.x;
        EXPECT_NEAR(cross, 0.0, 1.0) << "bot at (" << x_mm << ", " << y_mm << ") left the slice";
    }
}

// Every bot spawnBots places carries the hold passed in, exactly like
// makeSpawnState's own ego-facing field.
TEST(SpawnBotsTest, EveryBotCarriesTheGivenHold) {
    GameMap const map = makeFlatMap();
    Slice const slice;
    std::mt19937 rng(0xB0715EEDu);

    std::vector<PlayerState> const bots =
        spawnBots(map, slice, clampedTo(slice), rng, seedBotRoster(3, 0, k_ego_agent_id + 1),
                  333'000'000 * ns);

    ASSERT_EQ(bots.size(), 3u);
    for (PlayerState const& bot : bots)
        EXPECT_EQ(bot.live.vitals.spawn_hold_remaining_ns, 333'000'000 * ns);
}

// makeSpawnState's own doc contract, checked as a relation rather than pinned to one suit's
// literal weapon list (MakeSpawnStateTest above already pins the heavy default concretely): for
// ANY loadout, current_slot is exactly unbound/game/loadout.hpp's own
// defaultSpawnSlot(loadout.weapons)
// -- here a medium suit deliberately built with a tie (sidearm-category pistols in both the
// sidearm AND small slots), so a spawn that used the wrong slot (e.g. the first occupied one
// rather than the highest-index tied one) would be caught.
TEST(MakeSpawnStateTest, CurrentSlotAlwaysMatchesDefaultSpawnSlotForTheLoadout) {
    GameMap const map = makeFlatMap();
    Loadout loadout = defaultLoadout(suit::SuitType::k_medium);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_pistol;

    PlayerState const spawn = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);

    EXPECT_EQ(spawn.live.slots.current, defaultSpawnSlot(loadout.weapons));
}

// GameConfig::bot_team resolved against ModeRules::team_count (runPhysicsThread/
// runHostThread/runDedicatedServer's call-site rule): in range -> that team,
// otherwise teamless.
TEST(ResolveBotTeamTest, InRangeTeamResolvesToItself) {
    EXPECT_EQ(resolveBotTeam(/*bot_team=*/2, /*team_count=*/2), 2);
    EXPECT_EQ(resolveBotTeam(/*bot_team=*/1, /*team_count=*/4), 1);
}

TEST(ResolveBotTeamTest, OutOfRangeTeamResolvesToTeamless) {
    EXPECT_EQ(resolveBotTeam(/*bot_team=*/3, /*team_count=*/2), 0);  // mode has no team 3
    EXPECT_EQ(resolveBotTeam(/*bot_team=*/1, /*team_count=*/0), 0);  // roam: no teams at all
    EXPECT_EQ(resolveBotTeam(/*bot_team=*/0, /*team_count=*/2), 0);  // 0 always means teamless
}

// SessionViewBuilder::setWorld is the one seam that turns "no body in the world" into what the
// render loop sees. A spectator has no body at all, so it must arrive as
// has_body=false AND bodiless_kind=k_watching -- the app keys its death check
// (which would otherwise shove a spectator into the respawn picker forever)
// and its camera fallback on exactly that pair. A funnel step still owed is
// bodiless too, but tagged k_owed instead -- the OTHER case the app must never
// confuse with a deliberate watch (see ui/join_flow.hpp's usesSpectatorCameras).
TEST(SessionViewBuilderSetWorldTest, ASpectatorArrivesBodilessAndFlaggedAsOne) {
    GameMap const map = makeFlatMap();
    WorldState world;
    world.tick = tickFromNanos(0);
    world.rules.slice = Slice{};
    PlayerState other =
        makeSpawnState(map, 100.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
    other.spawn.agent_id = 7;
    world.agents.push_back(other);

    SessionViewBuilder builder;

    builder.setWorld(world, k_ego_agent_id, Vec3i{}, ui::BodilessKind::k_watching,
                     k_spectator_team);
    LocalPlayerView const spectator = builder.current().local;
    EXPECT_FALSE(spectator.has_body);
    EXPECT_EQ(spectator.bodiless_kind, ui::BodilessKind::k_watching);
    EXPECT_EQ(spectator.state.live.vitals.armor, 0);
    EXPECT_EQ(builder.current().others->size(), 1u) << "everyone else is still published";

    // The same bodiless view with the default kind is a death/funnel step
    // owed, not a deliberate spectate.
    builder.setWorld(world, k_ego_agent_id, Vec3i{}, ui::BodilessKind::k_owed, k_spectator_team);
    LocalPlayerView const dead = builder.current().local;
    EXPECT_FALSE(dead.has_body);
    EXPECT_EQ(dead.bodiless_kind, ui::BodilessKind::k_owed);

    // And a live ego has a body, whatever kind was passed. world.tick is
    // pushed nonzero here (was 0 above), so the clock check below isn't
    // 0 == 0 by accident.
    world.tick = tickFromNanos(5'000'000'000);
    PlayerState const live =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
    world.agents.push_back(live);
    builder.setWorld(world, k_ego_agent_id, Vec3i{}, ui::BodilessKind::k_watching,
                     k_spectator_team);
    LocalPlayerView const alive = builder.current().local;
    EXPECT_TRUE(alive.has_body);
    // The world tick is the one clock a published view carries.
    EXPECT_EQ(toNanos(alive.world_tick), toNanos(world.tick));
}

// Before world_tick existed, a spectator's render clock was sourced from
// the agent state's own timestamp (since removed) -- default-constructed at tick 0 forever, since
// setWorld never gives a bodiless view an agent to read a timestamp
// from. That froze projectile trails (updateTrails gates on the tick
// changing) and skipped every explosion (age_ns went negative). world_tick
// reads the world's own tick instead, so it advances with zero agents.
TEST(SessionViewBuilderSetWorldTest, BodilessWorldTickTracksTheWorldNotAFrozenBody) {
    WorldState world;
    world.tick = tickFromNanos(1'000'000'000);
    world.rules.slice = Slice{};

    SessionViewBuilder builder;

    builder.setWorld(world, k_ego_agent_id, Vec3i{}, ui::BodilessKind::k_watching,
                     k_spectator_team);
    LocalPlayerView const first = builder.current().local;
    EXPECT_FALSE(first.has_body);
    EXPECT_EQ(toNanos(first.world_tick), toNanos(world.tick));

    world.tick = tickFromNanos(2'000'000'000);
    builder.setWorld(world, k_ego_agent_id, Vec3i{}, ui::BodilessKind::k_watching,
                     k_spectator_team);
    LocalPlayerView const second = builder.current().local;
    EXPECT_FALSE(second.has_body);
    EXPECT_EQ(toNanos(second.world_tick), toNanos(world.tick));
    EXPECT_NE(toNanos(second.world_tick), toNanos(first.world_tick));
}

// setWorld's spawn_hold_left mirrors the body's hold and spawn_release_ready is
// true exactly for a flagged body whose hold is in (0, one tick].
LocalPlayerView localWithHold(std::int64_t hold_ns, bool flag, bool with_body = true) {
    GameMap const map = makeFlatMap();
    WorldState world;
    world.rules.slice = Slice{};
    if (with_body) {
        PlayerState ego =
            makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
        ego.spawn.agent_id = k_ego_agent_id;
        ego.live.vitals.spawn_hold_remaining_ns = hold_ns * ns;
        ego.spawn.hold_until_release = flag;
        world.agents.push_back(ego);
    }
    SessionViewBuilder builder;
    builder.setWorld(world, k_ego_agent_id, Vec3i{}, ui::BodilessKind::k_owed, 0);
    return builder.current().local;
}

TEST(SessionViewBuilderSetWorldTest, SpawnReleaseReadyOnlyForAFlaggedBodyHeldAtOneTick) {
    EXPECT_TRUE(localWithHold(k_physics_tick_ns, true).spawn_release_ready);
    EXPECT_TRUE(localWithHold(1, true).spawn_release_ready);
    EXPECT_FALSE(localWithHold(k_physics_tick_ns + 1, true).spawn_release_ready)
        << "the hold has not run yet";
    EXPECT_FALSE(localWithHold(0, true).spawn_release_ready) << "already live";
    EXPECT_FALSE(localWithHold(k_physics_tick_ns, false).spawn_release_ready) << "no flag";
    EXPECT_FALSE(localWithHold(k_physics_tick_ns, true, /*with_body=*/false).spawn_release_ready);
}

TEST(SessionViewBuilderSetWorldTest, SpawnHoldLeftIsTheBodysHoldAndZeroWithoutABody) {
    EXPECT_QUANTITY_EQ(localWithHold(2'430'000'000, true).spawn_hold_left,
                       NanosecondI64{2'430'000'000 * ns});
    EXPECT_QUANTITY_EQ(localWithHold(0, false).spawn_hold_left, NanosecondI64{0 * ns});
    EXPECT_QUANTITY_EQ(localWithHold(2'430'000'000, true, /*with_body=*/false).spawn_hold_left,
                       NanosecondI64{0 * ns});
}

// setLocalPlayer replaces the local player but keeps the published world's tick;
// setKillCam replaces the kill-cam view.
TEST(SessionViewBuilderSetLocalPlayerTest, ReplacesTheLocalPlayerButKeepsTheWorldTick) {
    WorldState world;
    world.tick = tickFromNanos(3'000'000'000);
    world.rules.slice = Slice{};
    SessionViewBuilder builder;
    builder.setWorld(world, k_ego_agent_id, Vec3i{}, ui::BodilessKind::k_owed, 0);

    LocalPlayerView live = localWithHold(k_physics_tick_ns, true);
    live.world_tick = tickFromNanos(9'000'000'000);
    builder.setLocalPlayer(live);
    LocalPlayerView const got = builder.current().local;
    EXPECT_TRUE(got.has_body);
    EXPECT_TRUE(got.spawn_release_ready);
    EXPECT_QUANTITY_EQ(got.spawn_hold_left, live.spawn_hold_left);
    EXPECT_EQ(toNanos(got.world_tick), toNanos(world.tick));
}

TEST(SessionViewBuilderSetKillCamTest, ReplacesTheKillCamView) {
    SessionViewBuilder builder;
    EXPECT_FALSE(builder.current().killcam.active);
    KillCamView view;
    view.active = true;
    view.viewer_id = 12;
    view.death_time_ns = 5;
    view.end_ns = 7;
    view.ends = 3;
    builder.setKillCam(view);
    KillCamView const got = builder.current().killcam;
    EXPECT_TRUE(got.active);
    EXPECT_EQ(got.viewer_id, 12u);
    EXPECT_EQ(got.death_time_ns, 5);
    EXPECT_EQ(got.end_ns, 7);
    EXPECT_EQ(got.ends, 3u);
    builder.setKillCam(KillCamView{});
    EXPECT_FALSE(builder.current().killcam.active);
}

TEST(SessionViewBuilderSetKillCamTest, KeepsTheCause) {
    SessionViewBuilder builder;
    KillCamView view;
    view.active = true;
    view.cause = app::DeathCause::k_crater;
    builder.setKillCam(view);
    EXPECT_EQ(builder.current().killcam.cause, app::DeathCause::k_crater);
}

TEST(SessionViewBuilderSetLocalDeathTest, ReplacesTheLocalDeathView) {
    SessionViewBuilder builder;
    EXPECT_EQ(builder.current().local_death.count, 0u);
    builder.setLocalDeath(LocalDeathView{3, app::DeathCause::k_suicide});
    EXPECT_EQ(builder.current().local_death.count, 3u);
    EXPECT_EQ(builder.current().local_death.cause, app::DeathCause::k_suicide);
    builder.setLocalDeath(LocalDeathView{});
    EXPECT_EQ(builder.current().local_death.count, 0u);
}

// SessionView's own doc contract: every pointer member is non-null (and empty) even before the
// first setWorld/setRoster/etc. call, thanks to its own default member initializers -- a
// default-constructed view must never hand a caller a null vector to dereference.
TEST(SessionViewTest, EveryPointerMemberIsNonNullAndEmptyBeforeAnyBuilderCall) {
    SessionView const view;
    ASSERT_NE(view.others, nullptr);
    EXPECT_TRUE(view.others->empty());
    ASSERT_NE(view.projectiles, nullptr);
    EXPECT_TRUE(view.projectiles->empty());
    ASSERT_NE(view.explosions, nullptr);
    EXPECT_TRUE(view.explosions->empty());
    ASSERT_NE(view.deployables, nullptr);
    EXPECT_TRUE(view.deployables->empty());
    ASSERT_NE(view.flags, nullptr);
    EXPECT_TRUE(view.flags->empty());
    ASSERT_NE(view.roster, nullptr);
    EXPECT_TRUE(view.roster->empty());
    ASSERT_NE(view.stats, nullptr);
    EXPECT_TRUE(view.stats->empty());
    ASSERT_NE(view.spawn_markers, nullptr);
    EXPECT_TRUE(view.spawn_markers->empty());
    ASSERT_NE(view.chat, nullptr);
    EXPECT_TRUE(view.chat->empty());
}

// SessionViewBuilder::setWorld's own doc contract: offset_mm is added to the published LOCAL
// copy's position only (the correction smoother's residual) -- every other agent's own published
// position must be untouched by it.
TEST(SessionViewBuilderSetWorldTest, OffsetIsAddedToTheLocalCopyOnlyNotToOthers) {
    GameMap const map = makeFlatMap();
    WorldState world;
    world.tick = tickFromNanos(0);
    world.rules.slice = Slice{};
    PlayerState other =
        makeSpawnState(map, 5000.0, 6000.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
    other.spawn.agent_id = k_ego_agent_id + 1;
    PlayerState local =
        makeSpawnState(map, 1000.0, 2000.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
    local.spawn.agent_id = k_ego_agent_id;
    // The local agent deliberately sits AFTER the other one, mirroring setWorld's own "never the
    // vector front" rule tested above.
    world.agents.push_back(other);
    world.agents.push_back(local);

    Vec3i const offset{500, -300, 100};
    SessionViewBuilder builder;
    builder.setWorld(world, k_ego_agent_id, offset, ui::BodilessKind::k_watching, 0);

    LocalPlayerView const view = builder.current().local;
    ASSERT_TRUE(view.has_body);
    EXPECT_EQ(
        toMillimeters(view.state.live.body.position.x) - toMillimeters(local.live.body.position.x),
        offset.x);
    EXPECT_EQ(
        toMillimeters(view.state.live.body.position.y) - toMillimeters(local.live.body.position.y),
        offset.y);
    EXPECT_EQ(
        toMillimeters(view.state.live.body.position.z) - toMillimeters(local.live.body.position.z),
        offset.z);

    ASSERT_EQ(builder.current().others->size(), 1u);
    PlayerState const& other_out = builder.current().others->front();
    EXPECT_EQ(other_out.live.body.position.x, other.live.body.position.x)
        << "the offset leaked into an agent OTHER than the local one";
    EXPECT_EQ(other_out.live.body.position.y, other.live.body.position.y);
    EXPECT_EQ(other_out.live.body.position.z, other.live.body.position.z);
}

// SessionViewBuilder's own doc contract: "the rarely-changing vectors keep their previous
// shared_ptr until set again" -- roster/stats/spawn_markers/chat alike. A publish with no setter
// call in between must hand out the SAME shared_ptr each of the four fields already held; calling
// exactly one setter again must swap only that one field's pointer, leaving the other three alone.
TEST(SessionViewBuilderPublishTest, RarelyChangingVectorPointersPersistUntilSetAgain) {
    SnapshotBuffer<SessionView> buffer;
    SessionViewBuilder builder;
    builder.setRoster({AgentIdentity{.agent_id = 1, .name = "a"}});
    builder.setStats({PlayerScore{.agent_id = 1}});
    builder.setSpawnMarkers({SpawnMarkerTag{.agent_id = 1}});
    builder.setChat({ChatLineTag{.from_agent = 1, .text = "hi"}});
    builder.publish(&buffer);
    std::shared_ptr<SessionView const> const first = buffer.readShared();

    // No setter touched at all before this second publish.
    builder.publish(&buffer);
    std::shared_ptr<SessionView const> const second = buffer.readShared();
    EXPECT_EQ(first->roster, second->roster);
    EXPECT_EQ(first->stats, second->stats);
    EXPECT_EQ(first->spawn_markers, second->spawn_markers);
    EXPECT_EQ(first->chat, second->chat);

    builder.setRoster({AgentIdentity{.agent_id = 2, .name = "b"}});
    builder.publish(&buffer);
    std::shared_ptr<SessionView const> const third = buffer.readShared();
    EXPECT_NE(third->roster, second->roster) << "setRoster must mint a fresh shared_ptr";
    EXPECT_EQ(third->stats, second->stats) << "an untouched setter's pointer must not move";
    EXPECT_EQ(third->spawn_markers, second->spawn_markers);
    EXPECT_EQ(third->chat, second->chat);
}

// THE join-funnel-bypass regression net: drives the REAL session
// threads (not just the pure funnel logic) in DUEL mode -- round-based, the one life kind where a
// promotion can auto-spawn a client -- and asserts has_body stays false for a session
// that never sends a single TeamRequest/RespawnRequest. Any path that lets
// the ladder's own queue bookkeeping (or a stale placeholder spawn) hand the
// ego a body before the funnel confirms one fails this test.
constexpr int k_regression_net_wait_ms = 300;  // ~30 ticks at 100Hz: warmup never elapses (10s)

TEST(JoinFunnelBypassRegressionTest, LocalPlayIsBodilessUntilAConfirmedSpawn) {
    GameMap const map = makeFlatMap();
    PlayerState const initial_state =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
    Slice const slice;
    ModeRules const duel = rulesFor(ModeKind::k_duel);

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<ConstraintRequest> constraint_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;

    {
        // k_simulated_ping_ms is currently 60 (session.cpp), so this exercises
        // the client-predicted "simulated-ping local" path -- the only local
        // behavior actually compiled in today (see the report accompanying
        // this test for why "local, zero latency" is not separately
        // reachable).
        std::jthread physics(runPhysicsThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                             &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer,
                             &chat_buffer, &sound_queue, &scene_queue, &map, std::string("test"),
                             initial_state, slice, identity, duel, /*ctf_overtime_min=*/0,
                             /*respawn_delay_s=*/1.0, /*bots=*/0, /*bot_team=*/0,
                             app::TutorialChannels{}, nullptr,
                             /*spawn_release_buffer=*/nullptr, nullptr, nullptr);
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
    }  // jthread's destructor requests stop and joins

    LocalPlayerView const view = session_view_buffer.read().local;
    EXPECT_FALSE(view.has_body)
        << "no TeamRequest/RespawnRequest was ever sent -- the funnel was never walked";
}

// The time-scale smoke scenario through runPhysicsThread itself: a paused time scale stops
// the published world tick, resuming lets it advance again. Only equality and ordering are
// asserted, never a tick count per wall time.
TEST(RunPhysicsThreadTimeScaleTest, PauseFreezesTheWorldTickAndResumeAdvancesIt) {
    GameMap const map = makeFlatMap();
    PlayerState const initial_state =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
    Slice const slice;
    ModeRules const duel = rulesFor(ModeKind::k_duel);

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<ConstraintRequest> constraint_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SnapshotBuffer<app::TimeScale> time_scale_buffer;
    time_scale_buffer.publish(app::TimeScale{});
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;

    TickPoint paused_a;
    TickPoint paused_b;
    TickPoint resumed;
    SoundScene live_scene;
    SoundScene paused_scene;
    SoundScene resumed_scene;
    {
        std::jthread physics(runPhysicsThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                             &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer,
                             &chat_buffer, &sound_queue, &scene_queue, &map, std::string("test"),
                             initial_state, slice, identity, duel,
                             /*ctf_overtime_min=*/0, /*respawn_delay_s=*/1.0, /*bots=*/0,
                             /*bot_team=*/0, app::TutorialChannels{}, &time_scale_buffer,
                             /*spawn_release_buffer=*/nullptr, nullptr, nullptr);
        // Deadline polling (5 s cap) instead of fixed waits, so a loaded machine cannot flake it.
        auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        auto const tick_now = [&] { return toNanos(session_view_buffer.read().world_tick); };
        auto const poll = [&](auto const& done) {
            while (!done() && std::chrono::steady_clock::now() < deadline) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            return done();
        };
        // The session runs: its tick advances and a live scene is out.
        std::int64_t const first = tick_now();
        ASSERT_TRUE(poll([&] { return tick_now() > first && scene_queue.read().tape.rate == 1.0; }))
            << "the session never started ticking";
        live_scene = scene_queue.read();

        time_scale_buffer.publish(app::TimeScale{100, true});
        // The pause has taken hold once the tick is stable across two reads 20 ms apart.
        ASSERT_TRUE(poll([&] {
            std::int64_t const before = tick_now();
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            return tick_now() == before && scene_queue.read().tape.rate == 0.0;
        })) << "the pause never took hold";
        paused_a = session_view_buffer.read().world_tick;
        paused_scene = scene_queue.read();
        // A freeze check can only miss, never flake, so it stays a plain sleep.
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        paused_b = session_view_buffer.read().world_tick;

        time_scale_buffer.publish(app::TimeScale{100, false});
        std::int64_t const paused_tick = toNanos(paused_b);
        EXPECT_TRUE(poll([&] {
            return tick_now() > paused_tick && scene_queue.read().tape.rate == 1.0;
        })) << "the session never resumed";
        resumed = session_view_buffer.read().world_tick;
        resumed_scene = scene_queue.read();
    }  // jthread's destructor requests stop and joins

    EXPECT_EQ(toNanos(paused_b), toNanos(paused_a)) << "no tick may run while paused";
    EXPECT_GT(toNanos(resumed), toNanos(paused_b)) << "ticks must resume after unpausing";
    EXPECT_EQ(live_scene.tape.rate, 1.0);
    EXPECT_EQ(paused_scene.tape.rate, 0.0);
    EXPECT_TRUE(paused_scene.loops.empty());
    EXPECT_EQ(paused_scene.tape.epoch_ns, live_scene.tape.epoch_ns);
    EXPECT_EQ(resumed_scene.tape.rate, 1.0);
    EXPECT_EQ(resumed_scene.tape.epoch_ns, live_scene.tape.epoch_ns);
}

// A paused local session still records frames (holding only session.requests) and keeps
// republishing its live profile, while the world tick stays frozen.
// ISSUE 26-10-21-07 Profiling tests lean on wall clock and scene assumptions
TEST(RunPhysicsThreadProfileTest, PausedIterationsKeepPublishingTheLiveProfile) {
    GameMap const map = makeFlatMap();
    PlayerState const initial_state =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
    Slice const slice;
    ModeRules const duel = rulesFor(ModeKind::k_duel);

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<ConstraintRequest> constraint_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SnapshotBuffer<app::TimeScale> time_scale_buffer;
    time_scale_buffer.publish(app::TimeScale{});
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;
    profile::ThreadProfile session_profile(profile::ThreadProfileSettings{"session", {}, 0, {}});

    TickPoint paused_a;
    TickPoint paused_b;
    std::shared_ptr<profile::LiveProfile const> profile_a;
    std::shared_ptr<profile::LiveProfile const> profile_b;
    {
        std::jthread physics(runPhysicsThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                             &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer,
                             &chat_buffer, &sound_queue, &scene_queue, &map, std::string("test"),
                             initial_state, slice, identity, duel,
                             /*ctf_overtime_min=*/0, /*respawn_delay_s=*/1.0, /*bots=*/0,
                             /*bot_team=*/0, app::TutorialChannels{}, &time_scale_buffer,
                             /*spawn_release_buffer=*/nullptr, &session_profile, nullptr);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        time_scale_buffer.publish(app::TimeScale{100, true});
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        SessionView const a = session_view_buffer.read();
        paused_a = a.world_tick;
        profile_a = a.session_profile;
        // Longer than k_live_publish_period_ns of wall time, all of it paused.
        std::this_thread::sleep_for(std::chrono::milliseconds(800));
        SessionView const b = session_view_buffer.read();
        paused_b = b.world_tick;
        profile_b = b.session_profile;
    }

    EXPECT_EQ(toNanos(paused_b), toNanos(paused_a)) << "no tick may run while paused";
    ASSERT_NE(profile_a, nullptr);
    ASSERT_NE(profile_b, nullptr);
    EXPECT_NE(profile_b, profile_a) << "the live profile must be republished while paused";

    profile::ThreadCapture const capture = session_profile.capture();
    ASSERT_FALSE(capture.frames.empty());
    profile::FrameRecord const& last = capture.frames.back();
    ASSERT_EQ(last.scopes.size(), 1u);
    EXPECT_EQ(last.scopes[0].name, "session.requests");
}

// The concrete trigger behind the join-funnel bypass: "picking a TEAM
// spawns you immediately -- the loadout and spawn-point steps are skipped
// entirely." A team pick alone (no RespawnRequest -- loadout/spawn-point
// never confirmed) must leave the session bodiless.
TEST(JoinFunnelBypassRegressionTest, LocalPlayIsBodilessAfterATeamPickAloneInDuelMode) {
    GameMap const map = makeFlatMap();
    PlayerState const initial_state =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
    Slice const slice;
    ModeRules const duel = rulesFor(ModeKind::k_duel);

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<ConstraintRequest> constraint_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;

    {
        std::jthread physics(runPhysicsThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                             &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer,
                             &chat_buffer, &sound_queue, &scene_queue, &map, std::string("test"),
                             initial_state, slice, identity, duel, /*ctf_overtime_min=*/0,
                             /*respawn_delay_s=*/1.0, /*bots=*/0, /*bot_team=*/0,
                             app::TutorialChannels{}, nullptr,
                             /*spawn_release_buffer=*/nullptr, nullptr, nullptr);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));  // let the session settle
        // The funnel's team step alone -- the exact click reported in (b),
        // with no loadout/spawn-point confirm following it.
        team_buffer.publish(TeamRequest{/*request_id=*/1, /*team_id=*/1, /*spectate=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
    }  // jthread's destructor requests stop and joins

    LocalPlayerView const view = session_view_buffer.read().local;
    EXPECT_FALSE(view.has_body) << "a team pick alone must not skip loadout and spawn-point";
}

TEST(JoinFunnelBypassRegressionTest, ListenHostIsBodilessUntilAConfirmedSpawn) {
    GameMap const map = makeFlatMap();
    PlayerState const initial_state =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
    Slice const slice;
    ModeRules const duel = rulesFor(ModeKind::k_duel);

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<ConstraintRequest> constraint_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;

    {
        // Port 0: the OS picks a free ephemeral port, so this never collides
        // with a parallel test run or an actual server on the machine.
        std::jthread host(runHostThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                          &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer,
                          &chat_buffer, &sound_queue, &scene_queue, &map, initial_state, slice,
                          identity, ServeSettings{"test", "test", 8},
                          /*port=*/0, MovementConstraint{}, duel, /*ctf_overtime_min=*/0,
                          /*respawn_delay_s=*/1.0, /*spawn_reservation_distance_m=*/5.0, /*bots=*/0,
                          /*bot_team=*/0, /*upnp_enabled=*/false,
                          /*replay_buffer=*/nullptr, /*playback_commands=*/nullptr,
                          /*spawn_release_buffer=*/nullptr,
                          /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr);
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
    }  // jthread's destructor requests stop and joins

    LocalPlayerView const view = session_view_buffer.read().local;
    EXPECT_FALSE(view.has_body)
        << "--host must land on the map/spawn picker, not straight into play";
}

// Regression for "we still spawn with melee equipped, always": nothing is ever published to
// input_buffer, mirroring a render
// thread that has not run a single frame since the spawn -- so the input runPhysicsThread
// consumes on the spawn's own tick is LatchedInputBuffer's untouched default. Its select_slot is
// an empty edge, so it can never read as a switch to melee.
TEST(JoinFunnelBypassRegressionTest, LocalPlaySpawnsOnTheLoadoutsDefaultSlotNotMelee) {
    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    PlayerState const initial_state = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    ASSERT_NE(initial_state.live.slots.current, static_cast<std::uint8_t>(InventorySlot::k_melee))
        << "test setup: the default loadout must not itself default to melee";
    Slice const slice;
    ModeRules const duel = rulesFor(ModeKind::k_duel);

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<ConstraintRequest> constraint_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;

    {
        std::jthread physics(runPhysicsThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                             &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer,
                             &chat_buffer, &sound_queue, &scene_queue, &map, std::string("test"),
                             initial_state, slice, identity, duel, /*ctf_overtime_min=*/0,
                             /*respawn_delay_s=*/1.0, /*bots=*/0, /*bot_team=*/0,
                             app::TutorialChannels{}, nullptr,
                             /*spawn_release_buffer=*/nullptr, nullptr, nullptr);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));  // let the session settle
        team_buffer.publish(TeamRequest{/*request_id=*/1, /*team_id=*/1, /*spectate=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        // The funnel's own confirm: no input_buffer publish ever happens, so runPhysicsThread's
        // very own render-side mirror stays at its all-default (bodiless) value throughout.
        respawn_buffer.publish(RespawnRequest{
            /*request_id=*/1, initial_state,
            Loadout{initial_state.spawn.suit_type, initial_state.spawn.loadout.weapons}, slice,
            Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
    }  // jthread's destructor requests stop and joins

    LocalPlayerView const view = session_view_buffer.read().local;
    ASSERT_TRUE(view.has_body);
    EXPECT_EQ(view.state.live.slots.current, defaultSpawnSlot(loadout.weapons))
        << "a stale bodiless-ego input mirror must not re-equip melee on spawn";
}

// Same scenario, on the listen-host's own ego (runHostThread's setLocalInput path).
TEST(JoinFunnelBypassRegressionTest, ListenHostSpawnsOnTheLoadoutsDefaultSlotNotMelee) {
    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    PlayerState const initial_state = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    Slice const slice;
    ModeRules const duel = rulesFor(ModeKind::k_duel);

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<ConstraintRequest> constraint_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;

    {
        std::jthread host(runHostThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                          &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer,
                          &chat_buffer, &sound_queue, &scene_queue, &map, initial_state, slice,
                          identity, ServeSettings{"test", "test", 8},
                          /*port=*/0, MovementConstraint{}, duel, /*ctf_overtime_min=*/0,
                          /*respawn_delay_s=*/1.0, /*spawn_reservation_distance_m=*/5.0, /*bots=*/0,
                          /*bot_team=*/0, /*upnp_enabled=*/false,
                          /*replay_buffer=*/nullptr, /*playback_commands=*/nullptr,
                          /*spawn_release_buffer=*/nullptr,
                          /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));  // let the session settle
        team_buffer.publish(TeamRequest{/*request_id=*/1, /*team_id=*/1, /*spectate=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        respawn_buffer.publish(RespawnRequest{
            /*request_id=*/1, initial_state,
            Loadout{initial_state.spawn.suit_type, initial_state.spawn.loadout.weapons}, slice,
            Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
    }  // jthread's destructor requests stop and joins

    LocalPlayerView const view = session_view_buffer.read().local;
    ASSERT_TRUE(view.has_body);
    EXPECT_EQ(view.state.live.slots.current, defaultSpawnSlot(loadout.weapons))
        << "a stale bodiless-ego input mirror must not re-equip melee on the host's own spawn";
}

// The contract is "EVERY spawn", not just the first one a session ever
// sees: a second RespawnRequest (still with input_buffer never touched) must land on ITS OWN
// loadout's default slot too, not stick at the first spawn's slot nor fall back to melee. The two
// loadouts are picked to have provably different default slots, so a fix that merely reused
// whatever slot the first spawn armed the override with would be caught.
TEST(JoinFunnelBypassRegressionTest, LocalPlaySpawnsOnTheLoadoutsDefaultSlotOnASecondSpawnToo) {
    GameMap const map = makeFlatMap();
    Loadout const loadout_a = defaultLoadout(suit::SuitType::k_light);
    Loadout const loadout_b = defaultLoadout(suit::SuitType::k_heavy);
    ASSERT_NE(defaultSpawnSlot(loadout_a.weapons), defaultSpawnSlot(loadout_b.weapons))
        << "test setup: the two loadouts must default to different slots";
    PlayerState const spawn_a = makeSpawnState(map, 0.0, 0.0, loadout_a, 0 * ns);
    PlayerState const spawn_b = makeSpawnState(map, 10.0, 0.0, loadout_b, 0 * ns);
    Slice const slice;
    ModeRules const duel = rulesFor(ModeKind::k_duel);

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<ConstraintRequest> constraint_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;

    {
        std::jthread physics(runPhysicsThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                             &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer,
                             &chat_buffer, &sound_queue, &scene_queue, &map, std::string("test"),
                             spawn_a, slice, identity, duel, /*ctf_overtime_min=*/0,
                             /*respawn_delay_s=*/1.0, /*bots=*/0, /*bot_team=*/0,
                             app::TutorialChannels{}, nullptr,
                             /*spawn_release_buffer=*/nullptr, nullptr, nullptr);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));  // let the session settle
        team_buffer.publish(TeamRequest{/*request_id=*/1, /*team_id=*/1, /*spectate=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        respawn_buffer.publish(
            RespawnRequest{/*request_id=*/1, spawn_a,
                           Loadout{spawn_a.spawn.suit_type, spawn_a.spawn.loadout.weapons}, slice,
                           Vec3d{1.0, 0.0, 0.0},
                           /*reserve_only=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));

        LocalPlayerView const first = session_view_buffer.read().local;
        ASSERT_TRUE(first.has_body);
        EXPECT_EQ(first.state.live.slots.current, defaultSpawnSlot(loadout_a.weapons));

        // A second respawn (e.g. died and re-picked) -- a distinct request_id, still no
        // input_buffer publish at all.
        respawn_buffer.publish(
            RespawnRequest{/*request_id=*/2, spawn_b,
                           Loadout{spawn_b.spawn.suit_type, spawn_b.spawn.loadout.weapons}, slice,
                           Vec3d{1.0, 0.0, 0.0},
                           /*reserve_only=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
    }  // jthread's destructor requests stop and joins

    LocalPlayerView const second = session_view_buffer.read().local;
    ASSERT_TRUE(second.has_body);
    EXPECT_EQ(second.state.live.slots.current, defaultSpawnSlot(loadout_b.weapons))
        << "the SECOND spawn must also draw its own loadout's default slot, not the first "
           "spawn's slot nor melee";
}

// Same as above, on the listen-host's own ego (runHostThread's setLocalInput path).
TEST(JoinFunnelBypassRegressionTest, ListenHostSpawnsOnTheLoadoutsDefaultSlotOnASecondSpawnToo) {
    GameMap const map = makeFlatMap();
    Loadout const loadout_a = defaultLoadout(suit::SuitType::k_light);
    Loadout const loadout_b = defaultLoadout(suit::SuitType::k_heavy);
    ASSERT_NE(defaultSpawnSlot(loadout_a.weapons), defaultSpawnSlot(loadout_b.weapons))
        << "test setup: the two loadouts must default to different slots";
    PlayerState const spawn_a = makeSpawnState(map, 0.0, 0.0, loadout_a, 0 * ns);
    PlayerState const spawn_b = makeSpawnState(map, 10.0, 0.0, loadout_b, 0 * ns);
    Slice const slice;
    ModeRules const duel = rulesFor(ModeKind::k_duel);

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<ConstraintRequest> constraint_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;

    {
        std::jthread host(runHostThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                          &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer,
                          &chat_buffer, &sound_queue, &scene_queue, &map, spawn_a, slice, identity,
                          ServeSettings{"test", "test", 8},
                          /*port=*/0, MovementConstraint{}, duel, /*ctf_overtime_min=*/0,
                          /*respawn_delay_s=*/1.0, /*spawn_reservation_distance_m=*/5.0, /*bots=*/0,
                          /*bot_team=*/0, /*upnp_enabled=*/false,
                          /*replay_buffer=*/nullptr, /*playback_commands=*/nullptr,
                          /*spawn_release_buffer=*/nullptr,
                          /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));  // let the session settle
        team_buffer.publish(TeamRequest{/*request_id=*/1, /*team_id=*/1, /*spectate=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        respawn_buffer.publish(
            RespawnRequest{/*request_id=*/1, spawn_a,
                           Loadout{spawn_a.spawn.suit_type, spawn_a.spawn.loadout.weapons}, slice,
                           Vec3d{1.0, 0.0, 0.0},
                           /*reserve_only=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));

        LocalPlayerView const first = session_view_buffer.read().local;
        ASSERT_TRUE(first.has_body);
        EXPECT_EQ(first.state.live.slots.current, defaultSpawnSlot(loadout_a.weapons));

        respawn_buffer.publish(
            RespawnRequest{/*request_id=*/2, spawn_b,
                           Loadout{spawn_b.spawn.suit_type, spawn_b.spawn.loadout.weapons}, slice,
                           Vec3d{1.0, 0.0, 0.0},
                           /*reserve_only=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
    }  // jthread's destructor requests stop and joins

    LocalPlayerView const second = session_view_buffer.read().local;
    ASSERT_TRUE(second.has_body);
    EXPECT_EQ(second.state.live.slots.current, defaultSpawnSlot(loadout_b.weapons))
        << "the SECOND spawn must also draw its own loadout's default slot on the host's own "
           "ego, not the first spawn's slot nor melee";
}

// Same scenario, on a REMOTE joiner's own predicted ego: a --connect client's very first stamped
// input after its spawning Welcome is input_buffer's untouched (never-published-to) default --
// its select_slot is empty, so it never re-equips melee, this time over a real
// UDP socket. Drives the REAL runClientThread against a REAL GameHost
// (over loopback UDP, like net/udp_session_test.cc), with input_buffer never touched.
TEST(JoinFunnelBypassRegressionTest, RemoteJoinerSpawnsOnTheLoadoutsDefaultSlotNotMelee) {
    std::optional<UdpChannel> host_link;
    try {
        host_link.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    PlayerState const initial_state = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    WorldState const initial_world;  // no host ego needed for this test
    // ISSUE 26-09-02-03 App main.cpp comments, session-test literals and tidy include path
    GameHost host(
        map, initial_world, &*host_link,
        [&map](Loadout const& l, double x, double y) {
            return makeSpawnState(map, x, y, l, 0 * ns);
        },
        256, 5);

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;

    // Published before the client thread's own loop ever reads it (SnapshotBuffer is latest-wins,
    // not a queue) -- picked up as soon as the handshake's pre-loop Welcome hands it a body to
    // spawn into. input_buffer is never touched, matching the local/host regressions above.
    respawn_buffer.publish(
        RespawnRequest{/*request_id=*/1, initial_state,
                       Loadout{initial_state.spawn.suit_type, initial_state.spawn.loadout.weapons},
                       Slice{}, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});

    {
        std::jthread client(runClientThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                            &identity_buffer, &team_buffer, &suicide_buffer, &chat_buffer,
                            &sound_queue, &scene_queue, &map, std::string("test"),
                            std::string("127.0.0.1"), host_link->localPort(), identity,
                            /*replay_buffer=*/nullptr, replay::Settings{},
                            /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
                            /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr);

        // Pumps the host (nothing else drives it) while the client thread handshakes and spawns.
        auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (std::chrono::steady_clock::now() < deadline) {
            host.poll();
            host.tick();
            if (session_view_buffer.read().local.has_body) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
    }  // jthread's destructor requests stop and joins

    LocalPlayerView const view = session_view_buffer.read().local;
    ASSERT_TRUE(view.has_body) << "the joiner never spawned";
    EXPECT_EQ(view.state.live.slots.current, defaultSpawnSlot(loadout.weapons))
        << "a stale bodiless-ego input mirror must not re-equip melee on a remote joiner's spawn";
}

// A server-administered map change (GameHost::changeMap) re-Welcomes a
// connected joiner over its KEPT id but with no body. The client thread must notice the announced
// SessionInfo::map_name change, drop its predicting GameClient (publishing a bodiless
// LocalPlayerView immediately), and rebuild it from the fresh k_welcome on the newly reloaded
// map -- after which a fresh spawn request must still work. Drives a REAL runClientThread against
// a REAL GameHost over loopback UDP, like the test above.
TEST(JoinFunnelBypassRegressionTest, AServerMapChangeDropsThenRebuildsThePredictingClientBodiless) {
    std::optional<UdpChannel> host_link;
    try {
        host_link.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    PlayerState const initial_state = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    WorldState const initial_world;
    GameHost host(
        map, initial_world, &*host_link,
        [&map](Loadout const& l, double x, double y) {
            return makeSpawnState(map, x, y, l, 0 * ns);
        },
        256, 5);
    // Matches the client's own initial_map_name below, so the very first announcement is not
    // itself a "map changed" edge -- only the changeMap call further down is.
    host.configureServerInfo("test", "maps/testbed.fpsmap", 8, false);

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;

    respawn_buffer.publish(
        RespawnRequest{/*request_id=*/1, initial_state,
                       Loadout{initial_state.spawn.suit_type, initial_state.spawn.loadout.weapons},
                       Slice{}, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});

    std::jthread client(runClientThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                        &identity_buffer, &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue,
                        &scene_queue, &map, std::string("maps/testbed.fpsmap"),
                        std::string("127.0.0.1"), host_link->localPort(), identity,
                        /*replay_buffer=*/nullptr, replay::Settings{},
                        /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
                        /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr);

    // Pump the host until the joiner has spawned once on the original map.
    auto const pump_until = [&](auto&& done, std::chrono::seconds budget) {
        auto const deadline = std::chrono::steady_clock::now() + budget;
        while (std::chrono::steady_clock::now() < deadline) {
            host.poll();
            host.tick();
            if (done()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    };
    ASSERT_TRUE(pump_until([&] { return session_view_buffer.read().local.has_body; },
                           std::chrono::seconds(2)))
        << "the joiner never spawned on the original map";

    // A server-administered map change: every joiner (this one included) goes bodiless, keeping
    // its own id, and is re-Welcomed on the freshly loaded map.
    GameMap const cave = loadMap("maps/cave.fpsmap");
    host.changeMap("cave", cave, WorldState{});

    EXPECT_TRUE(pump_until([&] { return !session_view_buffer.read().local.has_body; },
                           std::chrono::seconds(2)))
        << "the client never dropped its old body after the announced map change";

    // Back at the picker on the new map: a fresh spawn request must still work.
    respawn_buffer.publish(
        RespawnRequest{/*request_id=*/2, initial_state,
                       Loadout{initial_state.spawn.suit_type, initial_state.spawn.loadout.weapons},
                       Slice{}, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});
    EXPECT_TRUE(pump_until([&] { return session_view_buffer.read().local.has_body; },
                           std::chrono::seconds(2)))
        << "the rebuilt client never spawned again on the new map";

    std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
}

// Drives one client's Hello -> Welcome -> SpawnRequest -> spawned Welcome and
// returns the agent id it was given (k_unspawned_agent_id on timeout).
// Mirrors server/game_host_test.cc's handshakeOn -- duplicated here (not
// shared) since this is the one wire-protocol test in an otherwise pure-logic
// file.
std::uint64_t handshakeOn(GameHost& host, LoopbackLink& link, Channel& client) {
    client.send(encodeHello());
    std::uint64_t my_id = k_unspawned_agent_id;
    for (int t = 0; t < 200 && my_id == k_unspawned_agent_id; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : client.receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id == k_unspawned_agent_id) {
                // Medium's small slot holds a chaingun (automatic, ~67ms cooldown) -- these
                // tests need the same fast, held-fire pacing a single chaingun
                // weapon::WeaponType gave every suit.
                client.send(encodeSpawnRequest(
                    SpawnRequestData{defaultLoadout(suit::SuitType::k_medium), 0, 0}));
            } else {
                my_id = id;
            }
        }
    }
    return my_id;
}

// Projectiles must be rendered on a CLIENT:
// a real GameHost serving two real joiners over a LoopbackLink. Joiner A
// fires; joiner B -- who never fires -- must reconstruct A's shot as a remote
// projectile through its reliable stream and decodeGameEvents, the EXACT path
// runClientThread takes for a k_game_events datagram. The datagram is decoded
// with its leading MessageType byte stripped; keeping it would desync the wire-format parse and
// every batch would silently decode to nothing, so b_reconstructor would stay empty for the whole
// run.
TEST(SessionNetTest, AJoinersFireReachesAnotherJoinersRemoteReconstructor) {
    GameMap const map = makeFlatMap();
    WorldState initial;  // no host ego: two pure joiners is the whole scenario
    LoopbackLink link;
    Channel& second_link = link.addClient();
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const& loadout, double x, double y) {
            PlayerState p = freshAgent();
            p.spawn.agent_id = 0;
            p.live.body.position = Vec3Point<ExactLength>{
                exactLengthFromMm(std::llround(x)), 0 * mm, exactLengthFromMm(std::llround(y))};
            p.live.body.prev_position = p.live.body.position;
            p.spawn.suit_type = loadout.suit;
            p.spawn.loadout.weapons = loadout.weapons;
            return p;
        },
        256, 5);

    std::uint64_t const a_id = handshakeOn(host, link, link.client());
    std::uint64_t const b_id = handshakeOn(host, link, second_link);
    ASSERT_NE(a_id, k_unspawned_agent_id);
    ASSERT_NE(b_id, k_unspawned_agent_id);
    ASSERT_NE(a_id, b_id);

    ReliableStream b_stream;
    RemoteProjectileReconstructor b_reconstructor(b_id);
    bool b_ever_saw_a_remote_projectile = false;

    std::int64_t const base_ns = toNanos(host.state().tick);
    GameClient shooter_client(map, a_id, host.state(), 256);
    constexpr std::int64_t k_tick_ns = 10'000'000;  // 100 Hz, matches the sim
    for (int t = 1; t <= 150; ++t) {
        link.advance();

        // A fires continuously (a chaingun held down); B sends nothing -- it
        // only ever watches.
        PlayerInputState a_in;
        a_in.controls.tick = tickFromNanos(base_ns + static_cast<std::int64_t>(t) * k_tick_ns);
        a_in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        a_in.controls.fire_held = true;
        a_in.intents.fire_pressed = true;  // medium's small-slot weapon (a chaingun) is automatic
                                           // and only reads fire_held, but setting the edge too is
                                           // harmless and keeps this input shape uniform with the
                                           // semi-auto fixtures below.
        a_in.controls.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 5000 * mm};
        sendPredicted(shooter_client, a_in, link.client());

        host.poll();
        host.tick();

        // B's own view of the wire -- exactly what runClientThread does for
        // every arriving datagram: unwrap it through its reliable stream, and
        // for k_game_events, hand the decoded events to the reconstructor.
        b_reconstructor.ingest(receiveGameEvents(second_link, b_stream, t), MovementConstraint{});
        b_reconstructor.step(host.state().tick, map, MovementConstraint{}, {}, {});
        if (!b_reconstructor.projectiles().empty()) b_ever_saw_a_remote_projectile = true;
    }

    EXPECT_TRUE(b_ever_saw_a_remote_projectile)
        << "B never reconstructed A's shot -- the k_game_events wire path is broken again";
}

// A joiner that spawns a body and gives GameHost's spawn factory below.
PlayerState makeSessionTestAgent(Loadout const& loadout, double x_mm, double y_mm) {
    PlayerState p = freshAgent();
    p.spawn.agent_id = 0;
    p.live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)), 0 * mm,
                                                  exactLengthFromMm(std::llround(y_mm))};
    p.live.body.prev_position = p.live.body.position;
    p.spawn.suit_type = loadout.suit;
    p.spawn.loadout.weapons = loadout.weapons;
    return p;
}

// A SPECTATING joiner sees projectiles and explosions: GameHost::tick() feeds every joiner's
// reliable event backlog (sent as k_game_events) regardless of body. A joiner
// that picks "spectate" before ever spawning (server/game_host.cpp's
// k_team_request case holds the pick in `pending_team` and returns before
// ever calling addAgent) keeps agent_id == nullopt for the rest of the
// session, so the feed must not be gated on `joiner.agent_id`; the client's
// RemoteProjectileReconstructor is fed by the event stream, while the ordinary snapshot loop
// (agent positions) isn't agent_id-gated.
TEST(SessionNetTest, ABodilessSpectatorStillReceivesReliableGameEvents) {
    GameMap const map = makeFlatMap();
    WorldState initial;  // two pure joiners: a shooter and a spectator
    LoopbackLink link;
    Channel& spectator_link = link.addClient();
    GameHost host(map, initial, &link.server(), &makeSessionTestAgent, 256, 5);

    std::uint64_t const shooter_id = handshakeOn(host, link, link.client());
    ASSERT_NE(shooter_id, k_unspawned_agent_id);

    // The spectator connects and picks "watch" -- never a SpawnRequest, so it
    // never gets an agent_id.
    spectator_link.send(encodeHello());
    bool spectate_sent = false;
    for (int t = 0; t < 50 && !spectate_sent; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : spectator_link.receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            spectator_link.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_spectate, 0}));
            spectate_sent = true;
        }
    }
    ASSERT_TRUE(spectate_sent);

    ReliableStream spectator_stream;
    bool spectator_saw_a_fire_event = false;
    std::int64_t const base_ns = toNanos(host.state().tick);
    GameClient shooter_client(map, shooter_id, host.state(), 256);
    constexpr std::int64_t k_tick_ns = 10'000'000;  // 100 Hz, matches the sim
    for (int t = 1; t <= 100 && !spectator_saw_a_fire_event; ++t) {
        link.advance();
        PlayerInputState shooter_in;
        shooter_in.controls.tick =
            tickFromNanos(base_ns + static_cast<std::int64_t>(t) * k_tick_ns);
        shooter_in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        shooter_in.controls.fire_held = true;
        shooter_in.intents.fire_pressed = true;  // medium's small-slot weapon (a chaingun) is
                                                 // automatic and only reads fire_held, but setting
                                                 // the edge too is harmless here.
        shooter_in.controls.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 5000 * mm};
        sendPredicted(shooter_client, shooter_in, link.client());

        host.poll();
        host.tick();

        for (NetGameEvent const& e : receiveGameEvents(spectator_link, spectator_stream, t)) {
            if (e.kind == NetEventKind::k_fire) spectator_saw_a_fire_event = true;
        }
    }

    EXPECT_TRUE(spectator_saw_a_fire_event)
        << "a bodiless spectator never received a single reliable game event";
}

// Explosions do not blink: GameHost's two-tier snapshot cadence (server/game_host.cpp's
// k_full_snapshot_period) sends a FULL snapshot at only ~5 Hz -- too sparse
// to drive a delayed playback buffer sized for the 20 Hz lean cadence, so remote
// explosions ride the reliable k_explosion event stream (client/
// proves the explosion stays renderable across a long stretch where no
// snapshot (full or lean) ever arrives.
TEST(SessionNetTest, EventDeliveredExplosionStaysRenderableWithNoSnapshots) {
    constexpr std::int64_t k_tick_ns = 10'000'000;  // 100 Hz, matches the sim

    NetGameEvent boom;
    boom.kind = NetEventKind::k_explosion;
    boom.tick = tickFromNanos(0);
    boom.owner = 1;
    boom.projectile_id = 1;
    boom.weapon = referenceWeapon(weapon::ProjectileType::k_grenade);
    boom.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};

    RemoteExplosionFeed feed;
    feed.ingest({boom});
    ASSERT_EQ(feed.explosions().size(), 1u)
        << "test setup: the explosion event never reached the feed";

    // Many ticks pass -- no snapshot of any kind is ever applied here --
    // and the explosion stays renderable the whole way.
    for (int t = 1; t <= 20; ++t) {
        feed.prune(tickFromNanos(t * k_tick_ns));
        EXPECT_EQ(feed.explosions().size(), 1u)
            << "explosion vanished with no snapshot ever touching the feed";
    }
}

// Remote shots are not re-inserted over and over: app/session.cpp does not rebuild the event
// receiver (and RemoteProjectileReconstructor) on an ordinary respawn's Welcome, only on a
// reconnect. An ordinary respawn also sends a fresh Welcome (same agent
// id, server/game_host.cpp's k_spawn_request case), and the host's reliable
// stream for that joiner is keyed by a seq counter that only resets on Hello
// (GameHost::onHello), never on respawn. Resetting the client's delivered seq
// on every such Welcome would desync it from the host's still-advancing (and
// ack-retired) counter and permanently stall the stream for the rest of the
// session. Demonstrated here against a REAL GameHost: a
// stream reset at the moment of an ordinary respawn
// never delivers another game event again, even though the host keeps sending;
// a stream kept across the respawn keeps receiving normally.
TEST(SessionNetTest, RespawnMustNotResetTheReliableStream) {
    GameMap const map = makeFlatMap();
    WorldState initial;  // two pure joiners: a shooter and a watcher
    LoopbackLink link;
    Channel& watcher_link = link.addClient();
    GameHost host(map, initial, &link.server(), &makeSessionTestAgent, 256, 5);

    std::uint64_t const shooter_id = handshakeOn(host, link, link.client());
    std::uint64_t const watcher_id = handshakeOn(host, link, watcher_link);
    ASSERT_NE(shooter_id, k_unspawned_agent_id);
    ASSERT_NE(watcher_id, k_unspawned_agent_id);

    ReliableStream kept_stream;  // never reset
    std::int64_t stream_ticks = 0;
    std::int64_t const base_ns = toNanos(host.state().tick);
    GameClient shooter_client(map, shooter_id, host.state(), 256);
    constexpr std::int64_t k_tick_ns = 10'000'000;  // 100 Hz, matches the sim
    int t = 1;  // matches AJoinersFireReachesAnotherJoinersRemoteReconstructor's convention:
                // base_ns is the tick BEFORE this loop starts, so the first tagged input must
                // be base_ns + 1 tick (the next tick about to be produced), not base_ns itself
                // (already past by the time host.tick() below runs).
    auto const fire_one_tick = [&] {
        link.advance();
        PlayerInputState shooter_in;
        shooter_in.controls.tick =
            tickFromNanos(base_ns + static_cast<std::int64_t>(t) * k_tick_ns);
        shooter_in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        shooter_in.controls.fire_held = true;
        shooter_in.intents.fire_pressed = true;  // medium's small-slot weapon (a chaingun) is
                                                 // automatic and only reads fire_held, but setting
                                                 // the edge too is harmless here.
        shooter_in.controls.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 5000 * mm};
        sendPredicted(shooter_client, shooter_in, link.client());
        host.poll();
        host.tick();
        ++t;
    };

    // Phase 1: the shooter fires; the watcher ingests and ACKs every message --
    // acking is what lets the host retire its stream's outbox, which is what
    // makes a delivered-seq reset actually fatal below (an un-acked outbox
    // would still resend seq 1 for a reset stream to re-find).
    // The chaingun spins up (its fire rate ramps rather than firing at full
    // rate immediately), so this needs real time to accumulate a healthy
    // seq count -- otherwise the respawn below lands too early for the ring
    // to have actually pruned anything, and the differential check at the
    // bottom would pass FOR THE WRONG REASON.
    for (int i = 0; i < 400; ++i) {
        fire_one_tick();
        (void)receiveGameEvents(watcher_link, kept_stream, ++stream_ticks);
    }
    ASSERT_GT(kept_stream.deliveredSeq(), 20u)
        << "test setup: too few game-event messages delivered before the respawn to stress the "
           "stream";

    // Phase 2: the watcher suicides and respawns -- a SECOND Welcome, same
    // agent id, an ordinary in-session respawn (not a reconnect).
    watcher_link.send(encodeSuicideRequest());
    bool respawned = false;
    for (int i = 0; i < 50 && !respawned; ++i) {
        fire_one_tick();
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : watcher_link.receive()) {
            if (!dg.empty()) kept_stream.unwrap(std::move(dg), &inner);
        }
        for (std::vector<std::byte>& out : kept_stream.drainOutgoing(++stream_ticks)) {
            watcher_link.send(std::move(out));
        }
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) == MessageType::k_welcome &&
                decodeWelcomeAgentId(dg) == watcher_id) {
                respawned = true;
            }
        }
        if (!respawned) {
            watcher_link.send(encodeSpawnRequest(
                SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 500, 0}));
        }
    }
    ASSERT_TRUE(respawned) << "test setup: the watcher never got a second (respawn) Welcome";

    // A stream freshly reset at the exact
    // moment of that second Welcome.
    ReliableStream reset_at_respawn_stream;

    // Phase 3: the shooter keeps firing; feed BOTH receivers the same
    // subsequent datagrams.
    std::uint64_t const kept_seq_before = kept_stream.deliveredSeq();
    bool reset_stream_ever_delivered_again = false;
    for (int i = 0; i < 150; ++i) {
        fire_one_tick();
        std::vector<std::vector<std::byte>> kept_inner;
        std::vector<std::vector<std::byte>> reset_inner;
        for (auto& [from, dg] : watcher_link.receive()) {
            if (dg.empty()) continue;
            reset_at_respawn_stream.unwrap(dg, &reset_inner);
            kept_stream.unwrap(std::move(dg), &kept_inner);
        }
        for (std::vector<std::byte>& out : kept_stream.drainOutgoing(++stream_ticks)) {
            watcher_link.send(std::move(out));
        }
        for (std::vector<std::byte> const& dg : reset_inner) {
            if (messageType(dg) == MessageType::k_game_events) {
                reset_stream_ever_delivered_again = true;
            }
        }
    }

    EXPECT_GT(kept_stream.deliveredSeq(), kept_seq_before)
        << "a stream kept across an ordinary respawn must keep receiving events";
    EXPECT_FALSE(reset_stream_ever_delivered_again)
        << "a stream reset at respawn should stay stuck (proves the desync is real) -- if this "
           "fails, the acked-outbox setup above no longer reproduces it "
           "and this differential check should be revisited";
}

// Smoke test: a real runClientThread against a real GameHost over loopback
// UDP -- the same entry points main.cpp uses -- ends up publishing a SessionView that carries the
// roster, the scoreboard stats and a chat line the host posted, exactly what the render thread
// reads every frame.
TEST(SessionViewSmokeTest, AJoinedClientsViewCarriesRosterStatsAndAHostPostedChatLine) {
    std::optional<UdpChannel> host_link;
    try {
        host_link.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_light);
    PlayerState const initial_state = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    WorldState const initial_world;
    GameHost host(
        map, initial_world, &*host_link,
        [&map](Loadout const& l, double x, double y) {
            return makeSpawnState(map, x, y, l, 0 * ns);
        },
        256, 5);

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity identity;
    identity.name = "tester";

    // Published before the client thread's own loop ever reads it (SnapshotBuffer is
    // latest-wins), picked up as soon as the handshake's pre-loop Welcome hands it a body.
    respawn_buffer.publish(
        RespawnRequest{/*request_id=*/1, initial_state,
                       Loadout{initial_state.spawn.suit_type, initial_state.spawn.loadout.weapons},
                       Slice{}, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});

    {
        std::jthread client(runClientThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                            &identity_buffer, &team_buffer, &suicide_buffer, &chat_buffer,
                            &sound_queue, &scene_queue, &map, std::string("test"),
                            std::string("127.0.0.1"), host_link->localPort(), identity,
                            /*replay_buffer=*/nullptr, replay::Settings{},
                            /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
                            /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr);

        // Pumps the host while the client thread handshakes, announces its identity and spawns.
        auto const spawn_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (std::chrono::steady_clock::now() < spawn_deadline) {
            host.poll();
            host.tick();
            if (session_view_buffer.read().local.has_body) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ASSERT_TRUE(session_view_buffer.read().local.has_body) << "the joiner never spawned";

        // The host's own roster/stats bookkeeping needs a few more ticks (set the tick the
        // joiner's id and identity are BOTH known) before either broadcasts -- pump until this
        // client's published view actually carries both, rather than a fixed tick count.
        auto const roster_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (std::chrono::steady_clock::now() < roster_deadline) {
            host.poll();
            host.tick();
            std::shared_ptr<SessionView const> const view = session_view_buffer.readShared();
            if (!view->roster->empty() && !view->stats->empty()) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        host.postLocalChat(ChatScope::k_all, "hello from host");

        auto const chat_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (std::chrono::steady_clock::now() < chat_deadline) {
            host.poll();
            host.tick();
            if (!session_view_buffer.readShared()->chat->empty()) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }  // jthread's destructor requests stop and joins

    std::shared_ptr<SessionView const> const view = session_view_buffer.readShared();
    EXPECT_FALSE(view->roster->empty()) << "the joiner's own roster entry never arrived";
    EXPECT_FALSE(view->stats->empty()) << "the joiner's own scoreboard row never arrived";
    ASSERT_FALSE(view->chat->empty()) << "the host's chat line never reached the joiner";
    EXPECT_EQ(view->chat->back().text, "hello from host");
}

// Test contract: the joining client's own ConnectProgress,
// published on SessionView::connect, must say "not yet" while its retry-Hello loop (session.hpp's
// runClientThread, 500ms cadence) is answered by nobody, and "yes" once a real host appears on
// the very same port -- the data the connecting box's checklist keys off. Drives a REAL
// runClientThread against a bound-but-unpolled UdpChannel first (no GameHost ever reads it, so no
// Welcome can arrive), then a real GameHost on that same socket.
TEST(ConnectProgressSmokeTest, ReportsNotConnectedThenConnectedAsAHostAppears) {
    std::optional<UdpChannel> host_link;
    try {
        host_link.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }
    std::uint16_t const port = host_link->localPort();
    GameMap const map = makeFlatMap();

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;

    std::jthread client(runClientThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                        &identity_buffer, &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue,
                        &scene_queue, &map, std::string("test"), std::string("127.0.0.1"), port,
                        identity,
                        /*replay_buffer=*/nullptr, replay::Settings{},
                        /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
                        /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr);

    // host_link is bound but nothing polls it: every Hello the client sends goes unanswered --
    // exactly "no host exists" from the joiner's own point of view.
    std::this_thread::sleep_for(std::chrono::milliseconds(1200));
    ConnectProgress const before = session_view_buffer.read().connect;
    EXPECT_FALSE(before.connected) << "connected before any host ever answered";
    EXPECT_GE(before.hellos_sent, 2U) << "fewer than the ~2.4 Hellos a 500ms cadence sends by 1.2s";

    // A real host now answers on the exact same socket.
    WorldState const initial_world;  // no host ego needed for this test
    GameHost host(
        map, initial_world, &*host_link,
        [&map](Loadout const& l, double x, double y) {
            return makeSpawnState(map, x, y, l, 0 * ns);
        },
        256, 5);

    bool connected = false;
    auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (std::chrono::steady_clock::now() < deadline) {
        host.poll();
        host.tick();
        if (session_view_buffer.read().connect.connected) {
            connected = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_TRUE(connected) << "ConnectProgress never reported connected after a host appeared";
}  // jthread's destructor requests stop and joins

// Publish carries the ledger's ended rounds; resetRounds bumps the epoch by
// exactly one and the next publish carries empty ended_rounds with that new epoch.
TEST(SessionViewBuilderRoundsTest, ResetRoundsBumpsTheEpochAndPublishesNoEndedRounds) {
    ProjectileState p;
    p.spawn.id = 11;
    p.live.prev_position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    p.live.position = Vec3Point<ExactLength>{100 * mm, 0 * mm, 0 * mm};
    WorldState with_round;
    with_round.tick = tickFromNanos(0);
    with_round.projectiles = {p};
    WorldState without_round;
    without_round.tick = tickFromNanos(k_physics_tick_ns);

    SessionViewBuilder builder;
    SnapshotBuffer<SessionView> buffer;
    EXPECT_EQ(builder.current().round_epoch, 0u);
    builder.observeRounds(with_round);
    builder.observeRounds(without_round);
    builder.publish(&buffer);
    SessionView const before = buffer.read();
    ASSERT_EQ(before.ended_rounds->size(), 1u);
    EXPECT_EQ(before.ended_rounds->front().id, 11u);
    EXPECT_EQ(before.round_epoch, 0u);

    builder.resetRounds();
    builder.publish(&buffer);
    SessionView const after = buffer.read();
    EXPECT_TRUE(after.ended_rounds->empty());
    EXPECT_EQ(after.round_epoch, before.round_epoch + 1);

    builder.resetRounds();
    builder.publish(&buffer);
    EXPECT_EQ(buffer.read().round_epoch, before.round_epoch + 2);
}

// --- spawnRequestFor ----------------------------

// A respawn for `loadout` at (x, y) mm, built the way the spawn screen builds one.
RespawnRequest respawnFor(Loadout const& loadout, double x_mm, double y_mm) {
    RespawnRequest respawn;
    respawn.request_id = 1;
    respawn.initial_state = makeSpawnState(makeFlatMap(), x_mm, y_mm, loadout, 0 * ns);
    respawn.loadout = loadout;
    return respawn;
}

// `defaultLoadout(suit)` with `arm` in the arm slot.
Loadout withArm(suit::SuitType suit, weapon::WeaponType arm) {
    Loadout loadout = defaultLoadout(suit);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = arm;
    return loadout;
}

TEST(SpawnRequestForTest, CarriesThePickedArmWeaponForEveryLegalArmOnEverySuit) {
    int checked = 0;
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (d.type == weapon::WeaponType::k_none || !fitsArmSlot(d.type)) continue;
        for (int s = 0; s < static_cast<int>(suit::SuitType::k_count); ++s) {
            Loadout const loadout = withArm(static_cast<suit::SuitType>(s), d.type);
            if (!validateLoadout(loadout)) continue;
            SpawnRequestData const result =
                spawnRequestFor(respawnFor(loadout, 0.0, 0.0), /*clamped=*/false);
            EXPECT_EQ(result.loadout.suit, loadout.suit) << weapon::describe(d.type).name;
            EXPECT_EQ(result.loadout.weapons, loadout.weapons) << weapon::describe(d.type).name;
            EXPECT_EQ(armWeapon(result.loadout), d.type) << weapon::describe(d.type).name;
            ++checked;
        }
    }
    EXPECT_GT(checked, 0) << "no legal arm weapon found";
}

TEST(SpawnRequestForTest, ArmSlotComesFromTheLoadoutNotTheSpawnedStatesClearedSlot) {
    Loadout const loadout = withArm(suit::SuitType::k_light, weapon::WeaponType::k_grapple);
    ASSERT_TRUE(validateLoadout(loadout));
    RespawnRequest respawn = respawnFor(loadout, 0.0, 0.0);
    respawn.initial_state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_none;
    SpawnRequestData const result = spawnRequestFor(respawn, /*clamped=*/false);
    EXPECT_EQ(armWeapon(result.loadout), weapon::WeaponType::k_grapple);
}

TEST(SpawnRequestForTest, ClampedZeroesYAndUnclampedKeepsTheStatesPosition) {
    RespawnRequest const respawn =
        respawnFor(defaultLoadout(suit::SuitType::k_light), 1234.0, -567.0);
    SpawnRequestData const clamped = spawnRequestFor(respawn, /*clamped=*/true);
    SpawnRequestData const free = spawnRequestFor(respawn, /*clamped=*/false);
    std::int64_t const x = toMillimeters(respawn.initial_state.live.body.position.x);
    std::int64_t const y = toMillimeters(respawn.initial_state.live.body.position.y);
    ASSERT_NE(y, 0) << "test setup: pick a non-zero y";
    EXPECT_EQ(clamped.x_mm, x);
    EXPECT_EQ(clamped.y_mm, 0);
    EXPECT_EQ(free.x_mm, x);
    EXPECT_EQ(free.y_mm, y);
}

TEST(SpawnRequestForTest, DirectionIsQuantizedToThousandths) {
    RespawnRequest respawn = respawnFor(defaultLoadout(suit::SuitType::k_light), 0.0, 0.0);
    respawn.direction = Vec3d{0.6, 0.8, 0.0};
    SpawnRequestData const diagonal = spawnRequestFor(respawn, /*clamped=*/false);
    EXPECT_EQ(diagonal.dir_x_milli, 600);
    EXPECT_EQ(diagonal.dir_y_milli, 800);
    respawn.direction = Vec3d{-1.0, 0.0, 0.0};
    SpawnRequestData const back = spawnRequestFor(respawn, /*clamped=*/false);
    EXPECT_EQ(back.dir_x_milli, -1000);
    EXPECT_EQ(back.dir_y_milli, 0);
}

TEST(SpawnRequestForTest, CopiesReserveOnlyBothWays) {
    RespawnRequest respawn = respawnFor(defaultLoadout(suit::SuitType::k_light), 0.0, 0.0);
    respawn.reserve_only = true;
    EXPECT_TRUE(spawnRequestFor(respawn, /*clamped=*/false).reserve_only);
    respawn.reserve_only = false;
    EXPECT_FALSE(spawnRequestFor(respawn, /*clamped=*/false).reserve_only);
}

// Smoke: a joiner whose k_spawn_request is spawnRequestFor of its respawn spawns on the host with
// the arm it picked, through a host whose spawn factory is makeSpawnState (what the session
// threads' host uses).
PlayerState joinerBodyOnHost(Loadout const& loadout) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns)};
    initial.agents.front().spawn.agent_id = k_ego_agent_id;
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [&map](Loadout const& l, double x, double y) {
            return makeSpawnState(map, x, y, l, 0 * ns);
        },
        256, 5);
    SpawnRequestData const request =
        spawnRequestFor(respawnFor(loadout, 1000.0, 0.0), /*clamped=*/true);
    Channel& client = link.client();
    client.send(encodeHello());
    std::uint64_t my_id = k_unspawned_agent_id;
    for (int t = 0; t < 200 && my_id == k_unspawned_agent_id; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : client.receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id == k_unspawned_agent_id) {
                client.send(encodeSpawnRequest(request));
            } else {
                my_id = id;
            }
        }
    }
    for (PlayerState const& a : host.state().agents) {
        if (my_id != k_unspawned_agent_id && a.spawn.agent_id == my_id) return a;
    }
    ADD_FAILURE() << "the joiner never got a body";
    return PlayerState{};
}

// The joiner's body on a real GameHost after a real runClientThread published `loadout` as
// `RespawnRequest::loadout` with an initial_state whose arm slot is empty (runClientThread's doc:
// the loadout comes from respawn.loadout, never initial_state). nullopt without loopback UDP.
std::optional<PlayerState> clientThreadJoinerBody(Loadout const& loadout) {
    std::optional<UdpChannel> host_link;
    try {
        host_link.emplace(0);
    } catch (std::exception const&) {
        return std::nullopt;
    }
    GameMap const map = makeFlatMap();
    PlayerState initial_state = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    initial_state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_none;
    WorldState const initial_world;
    GameHost host(
        map, initial_world, &*host_link,
        [&map](Loadout const& l, double x, double y) {
            return makeSpawnState(map, x, y, l, 0 * ns);
        },
        256, 5);
    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;
    respawn_buffer.publish(RespawnRequest{/*request_id=*/1, initial_state, loadout, Slice{},
                                          Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});
    {
        std::jthread client(runClientThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                            &identity_buffer, &team_buffer, &suicide_buffer, &chat_buffer,
                            &sound_queue, &scene_queue, &map, std::string("test"),
                            std::string("127.0.0.1"), host_link->localPort(), identity,
                            /*replay_buffer=*/nullptr, replay::Settings{},
                            /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
                            /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr);
        auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (std::chrono::steady_clock::now() < deadline && host.state().agents.empty()) {
            host.poll();
            host.tick();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    if (host.state().agents.empty()) {
        ADD_FAILURE() << "the joiner never got a body on the host";
        return PlayerState{};
    }
    return host.state().agents.front();
}

TEST(RunClientThreadSpawnTest, JoinerGetsThePickedGrappleEvenWithAClearedInitialStateArm) {
    Loadout const loadout = withArm(suit::SuitType::k_light, weapon::WeaponType::k_grapple);
    ASSERT_TRUE(validateLoadout(loadout));
    std::optional<PlayerState> const body = clientThreadJoinerBody(loadout);
    if (!body) GTEST_SKIP() << "no loopback UDP here";
    EXPECT_EQ(body->spawn.arm_weapon, weapon::WeaponType::k_grapple);
    EXPECT_EQ(body->live.arm.item, ArmItem::k_grapple);
}

TEST(RunClientThreadSpawnTest, JoinerGetsThePickedNonDefaultThrowable) {
    weapon::WeaponType const sticky_shock =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_sticky, weapon::PayloadType::k_shock);
    ASSERT_NE(sticky_shock, weapon::k_default_arm_throw);
    Loadout const loadout = withArm(suit::SuitType::k_light, sticky_shock);
    ASSERT_TRUE(validateLoadout(loadout));
    std::optional<PlayerState> const body = clientThreadJoinerBody(loadout);
    if (!body) GTEST_SKIP() << "no loopback UDP here";
    EXPECT_EQ(body->spawn.arm_weapon, sticky_shock);
    EXPECT_EQ(body->live.arm.item, ArmItem::k_grenade);
}

TEST(SpawnRequestForSmokeTest, JoinerSpawnsOnTheHostWithTheGrappleArm) {
    Loadout const loadout = withArm(suit::SuitType::k_light, weapon::WeaponType::k_grapple);
    ASSERT_TRUE(validateLoadout(loadout));
    PlayerState const body = joinerBodyOnHost(loadout);
    EXPECT_EQ(body.spawn.arm_weapon, weapon::WeaponType::k_grapple);
    EXPECT_EQ(body.live.arm.item, ArmItem::k_grapple);
}

TEST(SpawnRequestForSmokeTest, JoinerSpawnsOnTheHostWithANonDefaultThrowable) {
    weapon::WeaponType const sticky_shock =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_sticky, weapon::PayloadType::k_shock);
    ASSERT_NE(sticky_shock, weapon::WeaponType::k_none);
    ASSERT_NE(sticky_shock, weapon::k_default_arm_throw);
    Loadout const loadout = withArm(suit::SuitType::k_light, sticky_shock);
    ASSERT_TRUE(validateLoadout(loadout));
    PlayerState const body = joinerBodyOnHost(loadout);
    EXPECT_EQ(body.spawn.arm_weapon, sticky_shock);
    EXPECT_EQ(body.live.arm.item, ArmItem::k_grenade);
}

// The published view carries the constraint the world steps under.
TEST(SessionViewBuilderTest, SetWorldPublishesTheWorldsEffectiveConstraint) {
    WorldState world;
    world.rules.slice = Slice{Vec3d{100.0, 200.0, 0.0}, Vec3d{0.0, 1.0, 0.0}};
    world.rules.constraint = clampedTo(Slice{});
    SessionViewBuilder builder;
    builder.setWorld(world, k_ego_agent_id, Vec3i{}, ui::BodilessKind{}, 0);
    ASSERT_TRUE(builder.current().constraint.clamped());
    EXPECT_EQ(builder.current().constraint.slice().origin.x, 100.0);
    EXPECT_EQ(builder.current().constraint.slice().origin.y, 200.0);
    EXPECT_EQ(builder.current().constraint.slice().direction.y, 1.0);

    world.rules.constraint = freeHeading();
    builder.setWorld(world, k_ego_agent_id, Vec3i{}, ui::BodilessKind{}, 0);
    EXPECT_FALSE(builder.current().constraint.clamped());
}

// In local play the ego throws a grenade, suicides and
// respawns; the respawned ego's pouch is still short (dying does not refill it).
TEST(RunPhysicsThreadPouchTest, RespawnAfterASuicideKeepsTheSpentPouch) {
    GameMap const map = makeFlatMap();
    PlayerState const spawn =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_heavy), 0 * ns);
    std::uint8_t const capacity = armCapacity(spawn.spawn.suit_type, spawn.live.arm.item);
    Slice const slice;
    ModeRules const roam = rulesFor(ModeKind::k_roam);

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<ConstraintRequest> constraint_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;
    auto const request_spawn = [&](std::uint64_t request_id) {
        respawn_buffer.publish(RespawnRequest{
            request_id, spawn, Loadout{spawn.spawn.suit_type, spawn.spawn.loadout.weapons}, slice,
            Vec3d{1.0, 0.0, 0.0},
            /*reserve_only=*/false});
    };

    std::uint8_t after_throw = capacity;
    bool died = false;
    {
        std::jthread physics(runPhysicsThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                             &identity_buffer, &constraint_buffer, &team_buffer, &suicide_buffer,
                             &chat_buffer, &sound_queue, &scene_queue, &map, std::string("test"),
                             spawn, slice, identity, roam, /*ctf_overtime_min=*/0,
                             /*respawn_delay_s=*/0.0, /*bots=*/0, /*bot_team=*/0,
                             app::TutorialChannels{}, nullptr,
                             /*spawn_release_buffer=*/nullptr, nullptr, nullptr);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        team_buffer.publish(TeamRequest{/*request_id=*/1, /*team_id=*/0, /*spectate=*/false});
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        request_spawn(1);
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
        ASSERT_TRUE(session_view_buffer.read().local.has_body);

        // Hold the throw key past the arm's spin-up, then release it.
        PlayerInputState in;
        in.intents.throw_held = true;
        in.controls.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 3000 * mm};
        for (int i = 0; i < 100; ++i) {
            input_buffer.publish(in);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        in.intents.throw_held = false;
        input_buffer.publish(in);
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        after_throw = session_view_buffer.read().local.state.live.arm.items_ready;

        suicide_buffer.publish(SuicideRequest{/*request_id=*/1});
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
        died = !session_view_buffer.read().local.has_body;
        request_spawn(2);
        std::this_thread::sleep_for(std::chrono::milliseconds(k_regression_net_wait_ms));
    }  // jthread's destructor requests stop and joins

    ASSERT_LT(after_throw, capacity) << "test setup: the throw must spend a grenade";
    EXPECT_TRUE(died) << "test setup: the suicide must kill the ego";
    LocalPlayerView const respawned = session_view_buffer.read().local;
    ASSERT_TRUE(respawned.has_body);
    EXPECT_LT(respawned.state.live.arm.items_ready, capacity) << "dying must not refill the pouch";
}

// Marker reproduction: the host's own ego places a marker while a REAL
// runClientThread joiner (over loopback UDP) is alive, spawn-held after a death, bodiless on the
// spawn screen, or spectating. From the placement on, the host's link withholds every FULL
// snapshot (raw or delta) from the joiner, so only lean snapshots can carry the marker; its id
// must reach the joiner's PUBLISHED SessionView::deployables (what it renders) within
// 2 x GameHost::k_full_snapshot_period snapshots. A lean apply must not restore the
// joiner's predicted deployables, or the marker would not show until a full snapshot (or a
// respawn's Welcome) arrived.
enum class JoinerState { k_alive, k_spawn_held, k_no_body, k_spectating };

/// \brief A server Channel that forwards everything except, while `withhold_full` is set, every
///   full snapshot (a k_snapshot carrying every section, and every k_delta_snapshot, which only
///   ever carries a full one).
class FullSnapshotWithholdingChannel final : public Channel {
   public:
    explicit FullSnapshotWithholdingChannel(Channel& inner) : m_inner(inner) {}
    bool withhold_full = false;

    void sendTo(PeerId peer, std::vector<std::byte> payload) override {
        if (withhold_full && isFullSnapshot(payload)) return;
        m_inner.sendTo(peer, std::move(payload));
    }
    void broadcast(std::vector<std::byte> payload) override {
        if (withhold_full && isFullSnapshot(payload)) return;
        m_inner.broadcast(std::move(payload));
    }
    std::vector<Datagram> receive() override { return m_inner.receive(); }
    void disconnect(PeerId peer) override { m_inner.disconnect(peer); }

   private:
    static bool isFullSnapshot(std::vector<std::byte> const& payload) {
        MessageType const type = messageType(payload);
        if (type == MessageType::k_delta_snapshot) return true;
        if (type != MessageType::k_snapshot) return false;
        SnapshotSections sections{};
        (void)decodeSnapshot(payload, &sections);
        return hasSection(sections, SnapshotSections::k_projectiles);
    }
    Channel& m_inner;
};

void expectJoinerSeesHostMarker(JoinerState joiner_state) {
    std::optional<UdpChannel> udp;
    try {
        udp.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }
    FullSnapshotWithholdingChannel host_link(*udp);

    GameMap const map = makeFlatMap();
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    PlayerState const joiner_spawn = makeSpawnState(map, -20'000.0, 0.0, loadout, 0 * ns);
    WorldState initial_world;
    PlayerState ego = makeSpawnState(map, 0.0, 0.0, loadout, 0 * ns);
    ego.spawn.agent_id = k_ego_agent_id;
    ego.live.arm.item = ArmItem::k_marker_turret;
    ego.spawn.arm_weapon = weapon::WeaponType::k_marker;
    ego.live.arm.items_ready = armCapacity(ego.spawn.suit_type, ArmItem::k_marker_turret);
    initial_world.agents = {ego};
    constexpr int k_snapshot_period_ticks = 5;
    GameHost host(
        map, initial_world, &host_link,
        [&map](Loadout const& l, double x, double y) {
            return makeSpawnState(map, x, y, l, 0 * ns);
        },
        256, k_snapshot_period_ticks);

    LatchedInputBuffer input_buffer;
    SnapshotBuffer<SessionView> session_view_buffer;
    SnapshotBuffer<RespawnRequest> respawn_buffer;
    SnapshotBuffer<IdentityRequest> identity_buffer;
    SnapshotBuffer<TeamRequest> team_buffer;
    SnapshotBuffer<SuicideRequest> suicide_buffer;
    SnapshotBuffer<ChatRequest> chat_buffer;
    SoundQueue sound_queue;
    SoundSceneQueue scene_queue;
    PlayerIdentity const identity;
    RespawnRequest const spawn{
        /*request_id=*/1,
        joiner_spawn,
        Loadout{joiner_spawn.spawn.suit_type, joiner_spawn.spawn.loadout.weapons},
        Slice{},
        Vec3d{1.0, 0.0, 0.0},
        /*reserve_only=*/false};
    if (joiner_state == JoinerState::k_alive || joiner_state == JoinerState::k_spawn_held) {
        respawn_buffer.publish(spawn);
    }
    if (joiner_state == JoinerState::k_spectating) {
        team_buffer.publish(TeamRequest{/*request_id=*/1, /*team_id=*/0, /*spectate=*/true});
    }

    auto const pump_until = [&](auto done, int max_ticks) {
        for (int i = 0; i < max_ticks; ++i) {
            if (done()) return true;
            host.poll();
            host.tick();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return static_cast<bool>(done());
    };
    auto const has_body = [&] { return session_view_buffer.read().local.has_body; };
    auto const sees = [&](std::uint64_t id) {
        SessionView const view = session_view_buffer.read();
        return view.deployables != nullptr &&
               std::ranges::any_of(*view.deployables,
                                   [id](DeployableState const& d) { return d.spawn.id == id; });
    };

    std::jthread client(runClientThread, &input_buffer, &session_view_buffer, &respawn_buffer,
                        &identity_buffer, &team_buffer, &suicide_buffer, &chat_buffer, &sound_queue,
                        &scene_queue, &map, std::string("test"), std::string("127.0.0.1"),
                        udp->localPort(), identity,
                        /*replay_buffer=*/nullptr, replay::Settings{},
                        /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
                        /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr);

    if (joiner_state == JoinerState::k_no_body || joiner_state == JoinerState::k_spectating) {
        (void)pump_until([] { return false; }, 150);
        ASSERT_FALSE(has_body());
    } else {
        ASSERT_TRUE(pump_until(has_body, 1000)) << "the joiner never spawned";
    }
    if (joiner_state == JoinerState::k_spawn_held) {
        suicide_buffer.publish(SuicideRequest{/*request_id=*/1});
        ASSERT_TRUE(pump_until([&] { return !has_body(); }, 1000)) << "the joiner never died";
        RespawnRequest held = spawn;
        held.request_id = 2;
        held.hold_until_release = true;
        respawn_buffer.publish(held);
        ASSERT_TRUE(pump_until(
            [&] {
                LocalPlayerView const local = session_view_buffer.read().local;
                return local.has_body && local.state.spawn.hold_until_release;
            },
            2000))
            << "the joiner never respawned held";
    }

    host_link.withhold_full = true;
    PlayerInputState held_throw;
    held_throw.intents.throw_held = true;
    held_throw.controls.aim_target =
        Vec3Point<ExactLength>{ego.live.body.position.x + 5000 * mm, ego.live.body.position.y,
                               ego.live.body.position.z + 900 * mm};
    PlayerInputState released = held_throw;
    released.intents.throw_held = false;
    std::optional<std::uint64_t> marker_id;
    for (int i = 0; i < 400 && !marker_id.has_value(); ++i) {
        host.setLocalInput(i < 60 ? held_throw : released);
        host.poll();
        host.tick();
        for (DeployableState const& d : host.state().deployables) {
            if (d.spawn.kind == DeployableKind::k_marker_turret) marker_id = d.spawn.id;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    ASSERT_TRUE(marker_id.has_value()) << "test setup: the host's ego placed no marker";
    host.setLocalInput(released);

    EXPECT_TRUE(pump_until([&] { return sees(*marker_id); },
                           2 * GameHost::k_full_snapshot_period * k_snapshot_period_ticks))
        << "the joiner's published view never showed the host's marker from lean snapshots";
}

TEST(JoinerSeesHostDeployablesTest, AliveJoiner) {
    expectJoinerSeesHostMarker(JoinerState::k_alive);
}

TEST(JoinerSeesHostDeployablesTest, SpawnHeldJoinerAfterDeath) {
    expectJoinerSeesHostMarker(JoinerState::k_spawn_held);
}

TEST(JoinerSeesHostDeployablesTest, BodilessJoinerOnTheSpawnScreen) {
    expectJoinerSeesHostMarker(JoinerState::k_no_body);
}

TEST(JoinerSeesHostDeployablesTest, SpectatingJoiner) {
    expectJoinerSeesHostMarker(JoinerState::k_spectating);
}

}  // namespace
}  // namespace unbound
