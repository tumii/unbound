/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/client/game_client.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_bundle.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/session/joiner_link.hpp"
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
#include "unbound/state/world.hpp"

// Smoke: a joined client on the joined-client reliable config fires once while the first copies of
// its k_actions envelope are lost for a burst. The host applies it in time, late, or refuses it
// too late exactly as the every-tick resend it replaces would.
namespace unbound {
namespace {

using weapon::WeaponType;

constexpr int k_latency = 5;
// Calibrated: a copy of age k lands at lateness k - 2.
constexpr int k_lead = k_latency + 3;
constexpr std::size_t k_redundant_controls = 8;
constexpr int k_fire_phase = 40;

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

bool carriesFire(std::vector<std::byte> const& dg) {
    if (messageType(dg) != MessageType::k_reliable) return false;
    for (ReliableEntry const& entry : decodeReliableBundle(dg).entries) {
        if (messageType(entry.bytes) != MessageType::k_actions) continue;
        for (AgentAction const& a : decodeActions(entry.bytes)) {
            if (a.kind == ActionKind::k_fire) return true;
        }
    }
    return false;
}

// What one run saw of the single fire: its authored action, the verdicts naming its seq and
// whether the host's FireEvent of it appeared.
struct BurstRun {
    std::optional<AgentAction> fire;
    std::vector<ActionVerdict> verdicts;
    bool host_fired = false;
};

// Joins with `config`, fires once, and drops every bundle carrying a copy of the fire's k_actions
// entry younger than `drop_younger_than` ticks (age counted from the entry's first send). With
// `drop_first_only`, only the first such bundle is dropped.
BurstRun runBurst(ReliableStreamConfig const& config, std::int64_t drop_younger_than,
                  bool drop_first_only = false) {
    BurstRun run;
    Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
    std::optional<std::uint8_t> const gun = projectileSlot(loadout);
    EXPECT_TRUE(gun.has_value());
    WorldState initial;
    PlayerState host_ego = makeAgent(6000.0, 0.0, k_ego_agent_id);
    host_ego.live.body.grounded = true;
    initial.agents = {host_ego};
    LoopbackLink link(LinkConditions{.latency_ticks = k_latency});
    GameHost host(
        flatFloor(), initial, &link.server(),
        [](Loadout const& l, double x, double) { return spawnFor(l, x); }, 256, 5);

    ReliableStream stream{config};
    std::int64_t now = 0;
    std::uint64_t const id = join(host, link, loadout, stream, now);
    EXPECT_NE(id, k_unspawned_agent_id);
    if (id == k_unspawned_agent_id) return run;
    GameClient client(flatFloor(), id, host.state(), 512);
    TestSnapshotReceiver snapshots;
    std::deque<PlayerControls> recent;
    std::int64_t last_applied_ns = -1;
    std::optional<std::int64_t> fire_first_sent;
    int fire_copies = 0;

    for (int t = 1; t <= 120; ++t) {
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
                std::vector<ActionVerdict> const verdicts = decodeActionVerdicts(dg);
                for (ActionVerdict const& v : verdicts) {
                    if (run.fire.has_value() && v.seq == run.fire->seq) run.verdicts.push_back(v);
                }
                client.applyVerdicts(verdicts);
            }
        }
        ++now;
        for (std::vector<std::byte>& out : stream.drainOutgoing(now)) {
            if (carriesFire(out)) {
                if (!fire_first_sent.has_value()) fire_first_sent = now;
                bool const drop =
                    drop_first_only ? fire_copies == 0 : now - *fire_first_sent < drop_younger_than;
                ++fire_copies;
                if (drop) continue;
            }
            link.client().send(std::move(out));
        }

        while (toNanos(client.state().tick) <
               toNanos(host.state().tick) + k_lead * k_physics_tick_ns) {
            PlayerInputState in;
            in.controls.aim_target = Vec3Point<ExactLength>{20'000 * mm, 0 * mm, 3000 * mm};
            if (t == 5) in.intents.select_slot = *gun;
            if (t == k_fire_phase && !run.fire.has_value()) {
                in.controls.fire_held = true;
                in.intents.fire_pressed = true;
            }
            PredictedTick const p = client.predict(in);
            recent.push_back(p.controls);
            if (recent.size() > k_redundant_controls) recent.pop_front();
            link.client().send(
                encodeInputs(std::vector<PlayerControls>(recent.begin(), recent.end())));
            if (!p.actions.empty()) stream.send(encodeActions(p.actions));
            for (AgentAction const& a : p.actions) {
                if (a.kind == ActionKind::k_fire && !run.fire.has_value()) run.fire = a;
            }
        }

        host.setLocalInput(PlayerInputState{});
        host.poll();
        host.tick();
        for (FireEvent const& f : host.events().fires) {
            if (run.fire.has_value() && f.owner == id &&
                f.projectile_id == run.fire->first_projectile_id) {
                run.host_fired = true;
            }
        }
    }
    return run;
}

ReliableStreamConfig everyTickConfig() {
    return ReliableStreamConfig{.initial_rto_ticks = 1,
                                .min_rto_ticks = 1,
                                .max_rto_ticks = 1,
                                .max_resends_per_drain = 64};
}

bool hasTooLate(BurstRun const& run) {
    for (ActionVerdict const& v : run.verdicts) {
        if (v.kind == VerdictKind::k_rejected && v.reason == ActionRejectReason::k_too_late) {
            return true;
        }
    }
    return false;
}

std::optional<ActionVerdict> appliedLate(BurstRun const& run) {
    for (ActionVerdict const& v : run.verdicts) {
        if (v.kind == VerdictKind::k_applied_late) return v;
    }
    return std::nullopt;
}

// The lead calibration the burst cases rest on: a copy of age k lands at lateness k - 2, so the
// first copy to arrive, of age 3, has lateness 1 and is applied at the tick after its arrival
// (GameServer::queueActions: applied_at = T + L + 1).
TEST(ClientResendSmokeTest, CalibrationACopyOfAgeThreeLandsAtLatenessOne) {
    BurstRun const run = runBurst(joinedClientReliableConfig(), 3);
    ASSERT_TRUE(run.fire.has_value()) << "the joiner never fired";
    std::optional<ActionVerdict> const late = appliedLate(run);
    ASSERT_TRUE(late.has_value());
    EXPECT_EQ(toNanos(late->applied_at), toNanos(run.fire->tick) + 2 * k_physics_tick_ns);
}

TEST(ClientResendSmokeTest, OnlyTheFirstCopyLostIsAppliedInTime) {
    BurstRun const run = runBurst(joinedClientReliableConfig(), 0, /*drop_first_only=*/true);
    ASSERT_TRUE(run.fire.has_value());
    EXPECT_TRUE(run.verdicts.empty()) << "an action applied at its own tick gets no verdict";
    EXPECT_TRUE(run.host_fired);
}

TEST(ClientResendSmokeTest, ABurstUpToTheWindowIsAppliedLateNotTooLate) {
    for (ReliableStreamConfig const& config : {joinedClientReliableConfig(), everyTickConfig()}) {
        BurstRun const run = runBurst(config, 21);
        ASSERT_TRUE(run.fire.has_value());
        EXPECT_TRUE(appliedLate(run).has_value()) << "max_rto " << config.max_rto_ticks;
        EXPECT_FALSE(hasTooLate(run)) << "max_rto " << config.max_rto_ticks;
    }
}

TEST(ClientResendSmokeTest, ABurstPastTheWindowIsTooLateAsWithTheEveryTickResend) {
    for (ReliableStreamConfig const& config : {joinedClientReliableConfig(), everyTickConfig()}) {
        BurstRun const run = runBurst(config, 22);
        ASSERT_TRUE(run.fire.has_value());
        EXPECT_TRUE(hasTooLate(run)) << "max_rto " << config.max_rto_ticks;
    }
}

}  // namespace
}  // namespace unbound
