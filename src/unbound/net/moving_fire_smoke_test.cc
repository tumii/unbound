/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/client/game_client.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/testing/snapshot_receiver.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"

// Smoke test: a joined client fires while jetting sideways. Each round it predicts and the host's
// round with the same id are at the same position at the first tick both hold, and the host's
// FireEvent leaves from the origin the client authored (the server does not replace it).
namespace unbound {
namespace {

using weapon::WeaponType;

constexpr int k_latency = 3;
constexpr int k_lead = k_latency + 1;
constexpr std::size_t k_redundant_controls = 8;

PlayerState spawnFor(Loadout const& loadout, double x_mm) {
    PlayerState p = makeAgent(x_mm, 0.0, 0, loadout.suit);
    p.live.body.grounded = true;
    p.spawn.loadout.weapons = loadout.weapons;
    p.spawn.arm_weapon = armWeapon(loadout);
    p.live.arm.item = armItemForWeapon(p.spawn.arm_weapon);
    p.live.arm.items_ready = armCapacity(loadout.suit, p.live.arm.item);
    for (std::size_t s = 0; s < k_inventory_slot_count; ++s) {
        p.live.slots.magazine_rounds[s] = magazineRounds(loadout.weapons[s]);
    }
    return p;
}

std::optional<std::uint8_t> projectileSlot(Loadout const& loadout) {
    for (std::size_t s = 1; s < k_inventory_slot_count; ++s) {
        WeaponType const w = loadout.weapons[s];
        if (w != WeaponType::k_none && weapon::describe(w).firing.pellets > 0 &&
            weapon::projectile(w) != weapon::ProjectileType::k_none) {
            return static_cast<std::uint8_t>(s);
        }
    }
    return std::nullopt;
}

std::uint64_t join(GameHost& host, LoopbackLink& link, Loadout const& loadout,
                   ReliableStream& stream, std::int64_t& now) {
    Channel& c = link.client();
    std::uint64_t id = k_unspawned_agent_id;
    bool welcomed = false;
    for (int t = 0; t < 600 && id == k_unspawned_agent_id; ++t) {
        if (!welcomed && t % 10 == 0) c.send(encodeHello());
        if (welcomed && t % 10 == 0)
            c.send(encodeSpawnRequest(SpawnRequestData{loadout, -4000, 0}));
        link.advance();
        host.poll();
        host.tick();
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : c.receive()) {
            try {
                stream.unwrap(std::move(dg), &inner);
            } catch (std::exception const&) {
            }
        }
        for (std::vector<std::byte>& out : stream.drainOutgoing(++now)) c.send(std::move(out));
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            welcomed = true;
            std::uint64_t const got = decodeWelcomeAgentId(dg);
            if (got != k_unspawned_agent_id) id = got;
        }
    }
    return id;
}

using Track = std::map<std::uint64_t, std::map<std::int64_t, Vec3Point<ExactLength>>>;

// Records the first position seen of every round of `owner` in `w`, at `w`'s tick.
void record(WorldState const& w, std::uint64_t owner, Track* track) {
    for (ProjectileState const& p : w.projectiles) {
        if ((p.spawn.id >> 32U) != owner) continue;
        (*track)[p.spawn.id].try_emplace(toNanos(w.tick), p.live.position);
    }
}

PlayerState const* agentOf(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

TEST(MovingFireSmokeTest,
     AJoinersRoundsFiredWhileJettingSidewaysMatchTheHostsAtTheFirstSharedTick) {
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    std::optional<std::uint8_t> const gun = projectileSlot(loadout);
    ASSERT_TRUE(gun.has_value());

    GameMap const map = flatFloor();
    WorldState initial;
    PlayerState host_ego = makeAgent(6000.0, 0.0, k_ego_agent_id);
    host_ego.live.body.grounded = true;
    initial.agents = {host_ego};
    LinkConditions cond;
    cond.latency_ticks = k_latency;
    cond.jitter_ticks = 0;
    cond.drop_probability = 0.0;
    cond.seed = 0x3071;
    LoopbackLink link(cond);
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const& l, double x, double) { return spawnFor(l, x); }, 256, 5);

    ReliableStream stream{ReliableStreamConfig{1, 1024}};
    std::int64_t now = 0;
    std::uint64_t const id = join(host, link, loadout, stream, now);
    ASSERT_NE(id, k_unspawned_agent_id);
    GameClient client(map, id, host.state(), 512);
    TestSnapshotReceiver snapshots;
    std::deque<PlayerControls> recent;
    std::int64_t last_applied_ns = -1;

    Track predicted;
    Track hosted;
    std::map<std::uint64_t, Vec3Point<ExactLength>> authored_origin;
    std::map<std::uint64_t, FireEvent> host_fire;
    Length fastest_shot_move = 0.0 * mm;

    for (int t = 1; t <= 200; ++t) {
        link.advance();
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : link.client().receive()) {
            try {
                stream.unwrap(std::move(dg), &inner);
            } catch (std::exception const&) {
            }
        }
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) == MessageType::k_snapshot_part) {
                std::optional<ReceivedSnapshot> const got = snapshots.receive(dg);
                if (!got || toNanos(got->world.tick) <= last_applied_ns) continue;
                last_applied_ns = toNanos(got->world.tick);
                client.applySnapshot(got->world,
                                     hasSection(got->sections, SnapshotSections::k_projectiles),
                                     got->actions_received);
            } else if (messageType(dg) == MessageType::k_agent_loadouts) {
                for (AgentLoadoutEntryData const& row : decodeAgentLoadouts(dg)) {
                    client.setAgentLoadout(row.agent_id, row.loadout);
                }
            } else if (messageType(dg) == MessageType::k_action_verdicts) {
                client.applyVerdicts(decodeActionVerdicts(dg));
            }
        }
        for (std::vector<std::byte>& out : stream.drainOutgoing(++now)) {
            link.client().send(std::move(out));
        }

        while (toNanos(client.state().tick) <
               toNanos(host.state().tick) + k_lead * k_physics_tick_ns) {
            PlayerInputState in;
            int const phase = t;
            in.controls.aim_target = Vec3Point<ExactLength>{20'000 * mm, 0 * mm, 3000 * mm};
            if (phase == 5) in.intents.select_slot = *gun;
            if (phase > 20 && phase <= 160) {
                in.controls.jet_held = true;
                in.controls.move_right = true;
                in.intents.dash_pressed = phase == 30;
            }
            if (phase > 40 && phase <= 150) {
                in.controls.fire_held = true;
                in.intents.fire_pressed = phase % 6 == 0;
            }
            PredictedTick const p = client.predict(in);
            recent.push_back(p.controls);
            if (recent.size() > k_redundant_controls) recent.pop_front();
            link.client().send(
                encodeInputs(std::vector<PlayerControls>(recent.begin(), recent.end())));
            if (!p.actions.empty()) stream.send(encodeActions(p.actions));
            record(client.state(), id, &predicted);
            PlayerState const* self = agentOf(client.state(), id);
            for (AgentAction const& a : p.actions) {
                if (a.kind != ActionKind::k_fire || self == nullptr) continue;
                authored_origin[a.first_projectile_id] = a.basis.origin;
                Length const m = magnitude(
                    Vec3<Length>{self->live.body.position.x - self->live.body.prev_position.x,
                                 self->live.body.position.y - self->live.body.prev_position.y,
                                 self->live.body.position.z - self->live.body.prev_position.z});
                if (m > fastest_shot_move) fastest_shot_move = m;
            }
        }

        host.setLocalInput(PlayerInputState{});
        host.poll();
        host.tick();
        record(host.state(), id, &hosted);
        for (FireEvent const& f : host.events().fires) {
            if (f.owner == id) host_fire[f.projectile_id] = f;
        }
    }

    ASSERT_FALSE(authored_origin.empty()) << "the joiner never fired";
    EXPECT_GE(fastest_shot_move, 50.0 * mm) << "setup: no shot was fired while moving";
    int compared = 0;
    for (auto const& [pid, client_track] : predicted) {
        auto const host_it = hosted.find(pid);
        if (host_it == hosted.end()) continue;
        for (auto const& [tick_ns, client_pos] : client_track) {
            auto const at = host_it->second.find(tick_ns);
            if (at == host_it->second.end()) continue;
            ++compared;
            EXPECT_EQ(client_pos.x, at->second.x) << "round " << pid;
            EXPECT_EQ(client_pos.y, at->second.y) << "round " << pid;
            EXPECT_EQ(client_pos.z, at->second.z) << "round " << pid;
            break;
        }
    }
    EXPECT_GT(compared, 0) << "no round was held by both at one tick";
    for (auto const& [pid, origin] : authored_origin) {
        auto const f = host_fire.find(pid);
        ASSERT_NE(f, host_fire.end()) << "the host never fired round " << pid;
        EXPECT_EQ(f->second.position.x, origin.x) << pid;
        EXPECT_EQ(f->second.position.y, origin.y) << pid;
        EXPECT_EQ(f->second.position.z, origin.z) << pid;
    }
}

}  // namespace
}  // namespace unbound
