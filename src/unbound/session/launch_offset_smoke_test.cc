/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/client/game_client.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/launch_offset.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/round_backfill.hpp"
#include "src/unbound/replay/settings.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/session/replay_rounds.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

// Smoke test: a fight with bullets, pellets, discs, a railgun, bouncy grenades, a protector turret
// and a mine on a GameHost, watched by a shooting joiner that records what it receives. Every
// round's end in the recording, and the flight a replay rebuilds from it, is where the host ended
// the round.
namespace unbound {
namespace {

using weapon::WeaponType;

using Point = Vec3Point<ExactLength>;

constexpr std::uint64_t k_gunner = 100;      // chaingun, at the target
constexpr std::uint64_t k_shotgunner = 101;  // at the wall
constexpr std::uint64_t k_discer = 102;      // past the turret, at the wall
constexpr std::uint64_t k_railer = 103;      // at the wall
constexpr std::uint64_t k_thrower = 104;     // bouncy grenades; stands on the mine
constexpr std::uint64_t k_target = 105;

Point pointMm(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Point{x * mm, y * mm, z * mm};
}

// The fixture's wall on a floor wide enough to stand tens of metres from the origin.
GameMap arena() {
    GameMap map = vastFlatFloor();
    map.structures = flatFloorWithWall().structures;
    return map;
}

PlayerState fighter(std::uint64_t id, Point const& feet, WeaponType gun,
                    WeaponType arm = WeaponType::k_grenade_bouncy_explosive) {
    PlayerState p = makeAgent(0.0, 0.0, id, suit::SuitType::k_heavy);
    p.live.body.position = feet;
    p.live.body.prev_position = feet;
    p.live.body.grounded = true;
    auto const slot = static_cast<std::size_t>(InventorySlot::k_weapon_2);
    p.spawn.loadout.weapons[slot] = gun;
    p.live.slots.magazine_rounds[slot] = magazineRounds(gun);
    p.live.slots.current = static_cast<std::uint8_t>(slot);
    p.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = arm;
    p.spawn.arm_weapon = arm;
    p.live.arm.item = armItemForWeapon(arm);
    p.live.arm.items_ready = armCapacity(p.spawn.suit_type, p.live.arm.item);
    return p;
}

WorldState fight() {
    WorldState w;
    w.rules.constraint = freeHeading();
    w.agents = {fighter(k_gunner, pointMm(-30'000, -20'000, 0), WeaponType::k_chaingun_m),
                fighter(k_shotgunner, pointMm(-12'000, -7'000, 0), WeaponType::k_shotgun),
                fighter(k_discer, pointMm(-25'000, 0, 0), WeaponType::k_disc_launcher_m),
                fighter(k_railer, pointMm(-35'000, 5'000, 0), WeaponType::k_railgun),
                fighter(k_thrower, pointMm(-30'000, 25'000, 0), WeaponType::k_shotgun),
                fighter(k_target, pointMm(-10'000, -20'000, 0), WeaponType::k_shotgun)};
    // The railer's turret beside the discs' way, and a mine that arms under the thrower.
    w.deployables = {
        placedDeployable(DeployableKind::k_protector_turret, w.agents[3], 0,
                         pointMm(-8'000, 4'000, 600), 1),
        placedDeployable(DeployableKind::k_mine, w.agents[4], 0, pointMm(-30'000, 25'000, 50), 2)};
    w.next_deployable_id = 3;
    return w;
}

// The input of `id` at tick `t` of the fight.
PlayerInputState script(std::uint64_t id, int t) {
    PlayerInputState in;
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    if (id == k_target) return in;
    if (id == k_thrower) {
        in.intents.throw_held = t % 60 < 10;
        in.controls.aim_target = pointMm(-15'000, 25'000, 3'000);
        return in;
    }
    in.intents.fire_pressed = t % 9 == 0;
    in.controls.fire_held = t % 40 < 30;
    in.controls.aim_target = id == k_gunner       ? pointMm(-10'000, -20'000, 1'000)
                             : id == k_shotgunner ? pointMm(6'000, -7'000, 2'000)
                             : id == k_discer     ? pointMm(6'000, 0, 2'000)
                                                  : pointMm(6'000, 5'000, 3'000);
    return in;
}

std::vector<std::byte> readFile(std::filesystem::path const& path) {
    std::ifstream in(path, std::ios::binary);
    std::vector<char> const chars{std::istreambuf_iterator<char>(in),
                                  std::istreambuf_iterator<char>()};
    std::vector<std::byte> bytes(chars.size());
    std::transform(chars.begin(), chars.end(), bytes.begin(),
                   [](char c) { return static_cast<std::byte>(c); });
    return bytes;
}

bool isEnd(NetGameEvent const& e) {
    return e.kind == NetEventKind::k_despawn || e.kind == NetEventKind::k_explosion;
}

void expectSamePoint(Point const& a, Point const& b) {
    EXPECT_EQ(a.x, b.x);
    EXPECT_EQ(a.y, b.y);
    EXPECT_EQ(a.z, b.z);
}

// What happened on the host, and the events a joiner's recording of it holds, per message.
struct Fight {
    std::vector<NetGameEvent> events;
    bool target_hit = false;
    bool bounced = false;
    std::vector<std::vector<NetGameEvent>> recorded;
};

Fight runFight(std::filesystem::path const& dir) {
    Fight out;
    GameMap const map = arena();
    LinkConditions conditions;
    conditions.latency_ticks = 4;
    LoopbackLink link(conditions);
    GameHost host(
        map, fight(), &link.server(),
        [](Loadout const&, double, double) {
            return fighter(0, pointMm(-20'000, -30'000, 0), WeaponType::k_pistol);
        },
        256, 5);

    replay::Settings settings;
    settings.record_on_start = true;
    settings.directory = dir;
    replay::RecordingSession session(replay::Role::k_client, settings);
    session.beginMap("arena", 1'700'000'000);

    ReliableStream stream;
    std::int64_t stream_ticks = 0;
    std::uint64_t id = k_unspawned_agent_id;
    link.client().send(encodeHello());
    auto const step = [&] {
        host.poll();
        host.tick();
        std::vector<NetGameEvent> const produced = toNetEvents(host.events());
        out.events.insert(out.events.end(), produced.begin(), produced.end());
        out.bounced |= !host.events().bounces.empty();
        for (PlayerState const& a : host.state().agents) {
            if (a.spawn.agent_id != k_target) continue;
            out.target_hit |= a.live.vitals.armor < suit::describe(a.spawn.suit_type).armor;
        }
        link.advance();
        session.clientTick();
        session.clientWorld(host.state());
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : link.client().receive()) stream.unwrap(std::move(dg), &inner);
        for (std::vector<std::byte> const& dg : inner) {
            session.clientMessage(dg);
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const welcome_id = decodeWelcomeAgentId(dg);
            if (welcome_id != k_unspawned_agent_id) {
                id = welcome_id;
            } else if (id == k_unspawned_agent_id) {
                link.client().send(encodeSpawnRequest(
                    SpawnRequestData{defaultLoadout(suit::SuitType::k_heavy), 0, 0}));
            }
        }
        for (std::vector<std::byte>& dg : stream.drainOutgoing(++stream_ticks)) {
            link.client().send(std::move(dg));
        }
    };
    for (int t = 0; t < 200 && id == k_unspawned_agent_id; ++t) step();
    EXPECT_NE(id, k_unspawned_agent_id) << "test setup: the joiner never spawned";
    EXPECT_TRUE(out.events.empty()) << "test setup: the fight began before the joiner came";
    if (id == k_unspawned_agent_id) return out;

    // The joiner shoots at the wall too; its inputs reach the host behind the host's tick.
    GameClient client(map, id, host.state(), 256);
    std::int64_t const base_ns = toNanos(host.state().tick);
    for (int t = 1; t <= 900; ++t) {
        bool const fighting = t <= 600;
        for (std::uint64_t bot = k_gunner; bot <= k_target; ++bot) {
            host.setBotInput(bot, fighting ? script(bot, t) : PlayerInputState{});
        }
        PlayerInputState in;
        in.controls.tick = tickFromNanos(base_ns + t * k_physics_tick_ns);
        in.intents.fire_pressed = fighting && t % 20 == 0;
        in.controls.fire_held = in.intents.fire_pressed;
        in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        in.controls.aim_target = pointMm(6'000, -5'000, 2'000);
        PredictedTick const predicted = client.predict(in);
        link.client().send(encodeInputs({predicted.controls}, predicted.actions));
        step();
    }

    std::optional<std::string> const name = session.stop();
    EXPECT_TRUE(name.has_value());
    if (!name) return out;
    for (replay::Record const& r : replay::decodeReplay(readFile(dir / *name)).records) {
        if (r.kind != replay::RecordKind::k_message) continue;
        if (messageType(r.payload) != MessageType::k_game_events) continue;
        out.recorded.push_back(decodeGameEvents(r.payload));
    }
    return out;
}

TEST(LaunchOffsetSmoke, ARecordingsRoundsEndWhereTheHostEndedThem) {
    std::filesystem::path const dir =
        std::filesystem::path(::testing::TempDir()) / "launch_offset_smoke_test";
    std::filesystem::remove_all(dir);
    Fight const fight = runFight(dir);

    // Every event of the host, in order; the ends at the host's places.
    std::vector<NetGameEvent> recorded;
    for (std::vector<NetGameEvent> const& batch : fight.recorded) {
        recorded.insert(recorded.end(), batch.begin(), batch.end());
    }
    ASSERT_EQ(recorded.size(), fight.events.size());
    std::map<std::uint64_t, NetGameEvent> fires;
    std::map<std::uint64_t, NetGameEvent> ends;  // the first of each fired round, as on the host
    std::set<std::uint64_t> exploded;
    std::set<std::uint64_t> despawned;
    std::set<WeaponType> relative_weapons;
    bool joiner_fired = false;
    for (std::size_t i = 0; i < recorded.size(); ++i) {
        SCOPED_TRACE(::testing::Message() << "event " << i);
        NetGameEvent const& got = recorded[i];
        NetGameEvent const& want = fight.events[i];
        ASSERT_EQ(got.kind, want.kind);
        ASSERT_EQ(got.projectile_id, want.projectile_id);
        EXPECT_EQ(got.tick, want.tick);
        EXPECT_EQ(got.owner, want.owner);
        EXPECT_EQ(got.weapon, want.weapon);
        if (got.kind == NetEventKind::k_fire) {
            fires.emplace(got.projectile_id, got);
            joiner_fired |= got.owner < k_gunner || got.owner > k_target;
        }
        if (!isEnd(got)) continue;
        (got.kind == NetEventKind::k_explosion ? exploded : despawned).insert(got.projectile_id);
        auto const fire = fires.find(got.projectile_id);
        std::optional<Point> const place =
            endPosition(got, fire == fires.end() ? NetGameEvent{} : fire->second);
        ASSERT_TRUE(place.has_value());
        expectSamePoint(*place, want.position);
        if (got.from_launch) relative_weapons.insert(got.weapon);
        if (fire != fires.end()) ends.emplace(got.projectile_id, want);
    }

    // The flights a replay rebuilds from the same messages, shown in worlds that hold no round.
    ReplayRoundQueue queue;
    std::map<std::uint64_t, Point> rebuilt;
    for (std::vector<NetGameEvent> const& batch : fight.recorded) {
        queue.addEvents(batch, {});
        std::set<TickPoint> end_ticks;
        for (NetGameEvent const& e : batch) {
            if (isEnd(e)) end_ticks.insert(e.tick);
        }
        for (TickPoint const tick : end_ticks) {
            WorldState shown;
            shown.tick = tick;
            queue.applyGhosts(&shown, nullptr);
            for (ProjectileState const& p : shown.projectiles) {
                if (p.live.should_despawn) rebuilt.emplace(p.spawn.id, p.live.position);
            }
            for (EndedRound const& r : queue.takeDue(tick)) rebuilt.emplace(r.id, r.end_position);
        }
    }
    int beams = 0;
    int flights = 0;
    for (auto const& [round, end] : ends) {
        SCOPED_TRACE(::testing::Message() << "round " << round);
        NetGameEvent const& fire = fires.at(round);
        bool const beam = isBeamProjectile(weapon::projectile(fire.weapon));
        std::int64_t const span = (toNanos(end.tick) - toNanos(fire.tick)) / k_physics_tick_ns;
        // A replay shows no flight of a round that ended in its fire tick or flew longer.
        if (!beam && (span <= 0 || span > replay::k_backfill_max_span_ticks)) continue;
        ++(beam ? beams : flights);
        auto const shown = rebuilt.find(round);
        ASSERT_NE(shown, rebuilt.end());
        expectSamePoint(shown->second, end.position);
    }

    // The fight had what it is meant to have.
    EXPECT_GT(beams, 0);
    EXPECT_GT(flights, 0);
    EXPECT_TRUE(relative_weapons.contains(WeaponType::k_chaingun_m));
    EXPECT_TRUE(relative_weapons.contains(WeaponType::k_railgun));
    EXPECT_TRUE(fight.target_hit) << "no agent was hit";
    EXPECT_TRUE(fight.bounced) << "no grenade bounced";
    EXPECT_TRUE(joiner_fired);
    EXPECT_FALSE(
        std::includes(despawned.begin(), despawned.end(), exploded.begin(), exploded.end()))
        << "no mine exploded: every explosion has a despawn";
    EXPECT_FALSE(
        std::includes(exploded.begin(), exploded.end(), despawned.begin(), despawned.end()))
        << "every round exploded";
    EXPECT_TRUE(std::any_of(fires.begin(), fires.end(), [](auto const& f) {
        return (f.first & k_deployable_projectile_id_flag) != 0;
    })) << "the turret never fired";
}

}  // namespace
}  // namespace unbound
