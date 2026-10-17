#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "src/unbound/client/game_client.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/suit/suit_type.hpp"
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

// Smoke test: a real GameHost and a GameClient joiner over a lossy,
// jittery LoopbackLink, for each suit. The joiner switches to a projectile weapon and fires, is
// hit by a host shot it did not predict, fires again, dashes, jumps, throws its arm item, then
// fires with its lead forced below the one-way latency (one tick). Every server FireEvent of the
// joiner's rounds equals the spawn it predicted, the forced-late shots come back applied late, no
// action applies twice, and once the traffic settles a reconcile is a no-op.
namespace unbound {
namespace {

using weapon::WeaponType;

constexpr int k_latency = 3;
constexpr int k_jitter = 3;
constexpr int k_lead = k_latency + k_jitter + 1;
constexpr std::size_t k_redundant_controls = 8;

struct PredictedSpawn {
    Vec3Point<ExactLength> position;
    Vec3<ExactSpeed> velocity;
    WeaponType weapon = WeaponType::k_none;
};

class Joiner {
   public:
    Joiner(Channel& link, std::uint64_t id, GameClient client, ReliableStream stream,
           std::int64_t now)
        : m_link(link),
          m_id(id),
          m_client(std::move(client)),
          m_stream(std::move(stream)),
          m_now(now) {}

    // Drains the link: snapshots (the newest one reconciles), loadouts, verdicts; acks back.
    void pump(bool check_no_op) {
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : m_link.receive()) {
            try {
                m_stream.unwrap(std::move(dg), &inner);
            } catch (std::exception const&) {
            }
        }
        for (std::vector<std::byte> const& dg : inner) {
            switch (messageType(dg)) {
                case MessageType::k_snapshot: {
                    SnapshotSections sections{};
                    WorldState const snap = decodeSnapshot(dg, &sections);
                    if (toNanos(snap.tick) <= m_last_applied_ns) break;
                    m_last_applied_ns = toNanos(snap.tick);
                    bool const full = hasSection(sections, SnapshotSections::k_projectiles);
                    std::vector<std::byte> const before =
                        serializeWorldState(m_client.state(), SnapshotSections::k_full);
                    m_client.applySnapshot(snap, full, decodeSnapshotActionsReceived(dg));
                    if (check_no_op) {
                        ++no_op_checks;
                        if (serializeWorldState(m_client.state(), SnapshotSections::k_full) !=
                            before) {
                            ++no_op_failures;
                        }
                    }
                    break;
                }
                case MessageType::k_agent_loadouts:
                    for (AgentLoadoutEntryData const& row : decodeAgentLoadouts(dg)) {
                        m_client.setAgentLoadout(row.agent_id, row.loadout);
                    }
                    break;
                case MessageType::k_action_verdicts: {
                    std::vector<ActionVerdict> const vs = decodeActionVerdicts(dg);
                    for (ActionVerdict const& v : vs) verdicts[v.seq].push_back(v);
                    m_client.applyVerdicts(vs);
                    break;
                }
                default:
                    break;
            }
        }
        for (std::vector<std::byte>& out : m_stream.drainOutgoing(++m_now)) {
            m_link.send(std::move(out));
        }
    }

    // Predicts one tick and sends it: a redundant controls batch raw, the actions reliably.
    std::vector<AgentAction> step(PlayerInputState const& in) {
        PredictedTick const p = m_client.predict(in);
        m_recent.push_back(p.controls);
        if (m_recent.size() > k_redundant_controls) m_recent.pop_front();
        m_link.send(encodeInputs(std::vector<PlayerControls>(m_recent.begin(), m_recent.end())));
        if (!p.actions.empty()) m_stream.send(encodeActions(p.actions));
        PlayerState const* self = nullptr;
        for (PlayerState const& a : m_client.state().agents) {
            if (a.spawn.agent_id == m_id) self = &a;
        }
        for (AgentAction const& a : p.actions) {
            if (self == nullptr || a.first_projectile_id == 0) continue;
            std::size_t const rounds = roundsSpawnedBy(*self, a);
            for (std::size_t i = 0; i < rounds; ++i) {
                ProjectileState const spawn = spawnFromBasis(*self, a, i);
                predicted[spawn.spawn.id] =
                    PredictedSpawn{spawn.live.position, spawn.live.velocity, spawn.spawn.weapon};
            }
        }
        return p.actions;
    }

    GameClient& client() { return m_client; }

    std::map<std::uint64_t, PredictedSpawn> predicted;
    std::map<std::uint64_t, std::vector<ActionVerdict>> verdicts;
    int no_op_checks = 0;
    int no_op_failures = 0;

   private:
    Channel& m_link;
    std::uint64_t m_id;
    GameClient m_client;
    ReliableStream m_stream;
    std::int64_t m_now = 0;
    std::int64_t m_last_applied_ns = -1;
    std::deque<PlayerControls> m_recent;
};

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

// Hello until welcomed, spawn requests until spawned, under loss.
// `stream`/`now` are the joiner's own reliable stream and tick count, carried on after the join.
std::uint64_t join(GameHost& host, LoopbackLink& link, Loadout const& loadout,
                   ReliableStream& stream, std::int64_t& now) {
    Channel& c = link.client();
    std::uint64_t id = k_unspawned_agent_id;
    bool welcomed = false;
    for (int t = 0; t < 600 && id == k_unspawned_agent_id; ++t) {
        if (!welcomed && t % 10 == 0) c.send(encodeHello());
        if (welcomed && t % 10 == 0)
            c.send(encodeSpawnRequest(SpawnRequestData{loadout, -2000, 0}));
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

class ClientActionsSmokeTest : public ::testing::TestWithParam<suit::SuitType> {};

TEST_P(ClientActionsSmokeTest, AJoinersActionsOverALossyLinkMatchTheHostBitForBit) {
    suit::SuitType const suit = GetParam();
    Loadout const loadout = defaultLoadout(suit);
    std::optional<std::uint8_t> const gun = projectileSlot(loadout);
    ASSERT_TRUE(gun.has_value()) << "the default loadout has a projectile weapon";

    GameMap const map = flatFloor();
    WorldState initial;
    PlayerState host_ego = makeAgent(3000.0, 0.0, k_ego_agent_id);
    host_ego.live.body.grounded = true;
    host_ego.spawn.loadout.weapons[2] = WeaponType::k_disc_launcher_s;
    host_ego.live.slots.current = 2;
    initial.agents = {host_ego};
    LinkConditions cond;
    cond.latency_ticks = k_latency;
    cond.jitter_ticks = k_jitter;
    cond.drop_probability = 0.3;
    cond.seed = 0x5EED + static_cast<std::uint64_t>(suit);
    LoopbackLink link(cond);
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const& l, double x, double) { return spawnFor(l, x); }, 256, 5);

    // The client thread's reliable stream resends every tick (resend 1).
    ReliableStream stream{ReliableStreamConfig{1, 1024}};
    std::int64_t now = 0;
    std::uint64_t const id = join(host, link, loadout, stream, now);
    ASSERT_NE(id, k_unspawned_agent_id) << "the joiner never spawned over the lossy link";
    Joiner joiner(link.client(), id, GameClient(map, id, host.state(), 512), std::move(stream),
                  now);

    std::map<std::uint64_t, int> server_fires;  // projectile id -> FireEvents seen
    std::map<std::uint64_t, FireEvent> server_fire_of;
    std::set<std::uint64_t> forced_late_seqs;
    int const k_total = 520;
    for (int t = 1; t <= k_total; ++t) {
        link.advance();
        bool const settled = t > k_total - 120;
        joiner.pump(settled && t > k_total - 60);

        // The script, by phase. `stall` forces the lead below the latency (the client stops
        // predicting while the host runs), then the joiner fires one tick ahead for ten ticks.
        bool const stall = t > 330 && t <= 330 + k_lead;
        bool const forced_late = t > 330 + k_lead && t <= 340 + k_lead;
        std::int64_t const lead = forced_late ? 1 : k_lead;
        auto input = [&](int phase_t) {
            PlayerInputState in;
            PlayerState const* self = nullptr;
            for (PlayerState const& a : joiner.client().state().agents) {
                if (a.spawn.agent_id == id) self = &a;
            }
            std::int64_t const x = self ? toMillimeters(self->live.body.position.x) : 0;
            in.controls.aim_target = Vec3Point<ExactLength>{(x + 500) * mm, 0 * mm, 9000 * mm};
            if (phase_t == 5) in.intents.select_slot = *gun;
            if ((phase_t > 20 && phase_t <= 60) || (phase_t > 120 && phase_t <= 150) ||
                forced_late) {
                in.controls.fire_held = true;
                in.intents.fire_pressed = phase_t % 5 == 0 || forced_late;
            }
            if (phase_t == 170) {
                in.controls.jet_held = true;
                in.controls.move_right = true;
                in.intents.dash_pressed = true;
            }
            if (phase_t == 230) in.intents.jump_pressed = true;
            if (phase_t > 250 && phase_t <= 310) in.intents.throw_held = true;
            return in;
        };
        if (!stall) {
            while (toNanos(joiner.client().state().tick) <
                   toNanos(host.state().tick) + lead * k_physics_tick_ns) {
                for (AgentAction const& a : joiner.step(input(t))) {
                    if (forced_late && a.kind == ActionKind::k_fire) forced_late_seqs.insert(a.seq);
                }
            }
        }

        // The host shoots a disc at the joiner's feet once, which the joiner cannot predict.
        PlayerInputState host_in;
        if (t == 90) {
            for (PlayerState const& a : host.state().agents) {
                if (a.spawn.agent_id == id) {
                    host_in.intents.fire_pressed = true;
                    host_in.controls.fire_held = true;
                    host_in.controls.aim_target = a.live.body.position;
                }
            }
        }
        host.setLocalInput(host_in);
        host.poll();
        host.tick();
        for (FireEvent const& f : host.events().fires) {
            if (f.owner != id) continue;
            ++server_fires[f.projectile_id];
            server_fire_of[f.projectile_id] = f;
        }
    }

    ASSERT_FALSE(server_fires.empty()) << "the joiner's shots never reached the host";
    for (auto const& [pid, count] : server_fires) {
        EXPECT_EQ(count, 1) << "projectile " << pid << " was applied " << count << " times";
        auto const it = joiner.predicted.find(pid);
        ASSERT_NE(it, joiner.predicted.end()) << "the host spawned an unpredicted round " << pid;
        FireEvent const& f = server_fire_of[pid];
        EXPECT_EQ(f.position.x, it->second.position.x) << pid;
        EXPECT_EQ(f.position.y, it->second.position.y) << pid;
        EXPECT_EQ(f.position.z, it->second.position.z) << pid;
        EXPECT_EQ(f.velocity.x, it->second.velocity.x) << pid;
        EXPECT_EQ(f.velocity.y, it->second.velocity.y) << pid;
        EXPECT_EQ(f.velocity.z, it->second.velocity.z) << pid;
        EXPECT_EQ(f.weapon, it->second.weapon) << pid;
    }
    ASSERT_FALSE(forced_late_seqs.empty()) << "no shot was fired at the forced lead";
    for (std::uint64_t const seq : forced_late_seqs) {
        auto const it = joiner.verdicts.find(seq);
        ASSERT_NE(it, joiner.verdicts.end()) << "no verdict for forced-late shot " << seq;
        for (ActionVerdict const& v : it->second) {
            EXPECT_EQ(v.kind, VerdictKind::k_applied_late)
                << "forced-late shot seq " << seq << " reason " << static_cast<int>(v.reason);
        }
    }
    EXPECT_GT(joiner.no_op_checks, 0);
    EXPECT_EQ(joiner.no_op_failures, 0) << "a settled reconcile changed the predicted world";
}

// Over a lossy link: the map-change Welcome names a generation that every
// k_game_events batch of the new world carries and no batch of the old world does -- including
// old batches the reliable stream delivers after that Welcome. The host ego fires a chaingun
// before the change and a disc launcher after it, which tells the two worlds' events apart.
TEST(MapGenerationSmokeTest, EveryBatchAfterAMapChangeMatchesTheWelcomeAndNoOldOneDoes) {
    GameMap const map = flatFloor();
    auto ego_with = [](WeaponType w) {
        PlayerState p = makeAgent(3000.0, 0.0, k_ego_agent_id);
        p.live.body.grounded = true;
        p.spawn.loadout.weapons[2] = w;
        p.live.slots.current = 2;
        WorldState initial;
        initial.agents = {p};
        return initial;
    };
    LinkConditions cond;
    cond.latency_ticks = k_latency;
    cond.jitter_ticks = k_jitter;
    cond.drop_probability = 0.3;
    cond.seed = 0xA11CE;
    LoopbackLink link(cond);
    GameHost host(
        map, ego_with(WeaponType::k_chaingun_s), &link.server(),
        [](Loadout const& l, double x, double) { return spawnFor(l, x); }, 256, 5);
    ReliableStream stream{ReliableStreamConfig{1, 1024}};
    std::int64_t now = 0;
    ASSERT_NE(join(host, link, defaultLoadout(suit::SuitType::k_medium), stream, now),
              k_unspawned_agent_id);

    std::optional<std::uint32_t> first_welcome_after_change;
    std::uint32_t old_generation = 0;
    bool old_generation_known = false;
    int old_batches_after_welcome = 0;
    int new_batches = 0;
    int new_batches_before_welcome = 0;
    std::vector<std::uint32_t> new_generations;
    bool changed = false;
    for (int t = 1; t <= 300; ++t) {
        if (t == 100) {
            host.changeMap("flat", map, ego_with(WeaponType::k_disc_launcher_s));
            changed = true;
        }
        PlayerInputState in;
        in.controls.fire_held = true;
        in.intents.fire_pressed = t % 3 == 0;
        in.controls.aim_target = Vec3Point<ExactLength>{3000 * mm, 0 * mm, 20000 * mm};
        host.setLocalInput(in);
        link.advance();
        host.poll();
        host.tick();
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : link.client().receive()) {
            try {
                stream.unwrap(std::move(dg), &inner);
            } catch (std::exception const&) {
            }
        }
        for (std::vector<std::byte>& out : stream.drainOutgoing(++now)) {
            link.client().send(std::move(out));
        }
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) == MessageType::k_welcome && changed &&
                !first_welcome_after_change.has_value()) {
                first_welcome_after_change = decodeWelcomeMapGeneration(dg);
            }
            if (messageType(dg) != MessageType::k_game_events) continue;
            std::uint32_t const generation = decodeGameEventsMapGeneration(dg);
            bool old_world = false;
            bool new_world = false;
            for (NetGameEvent const& e : decodeGameEvents(dg)) {
                if (e.kind != NetEventKind::k_fire || e.owner != k_ego_agent_id) continue;
                old_world |= e.weapon == WeaponType::k_chaingun_s;
                new_world |= e.weapon == WeaponType::k_disc_launcher_s;
            }
            ASSERT_FALSE(old_world && new_world) << "one batch mixes both worlds";
            if (old_world) {
                if (!old_generation_known) old_generation = generation;
                old_generation_known = true;
                EXPECT_EQ(generation, old_generation) << "old-world batches share a generation";
                if (first_welcome_after_change.has_value()) {
                    ++old_batches_after_welcome;
                    EXPECT_NE(generation, *first_welcome_after_change);
                }
            }
            if (new_world) {
                ++new_batches;
                new_generations.push_back(generation);
                if (!first_welcome_after_change.has_value()) ++new_batches_before_welcome;
            }
        }
    }
    ASSERT_TRUE(old_generation_known);
    ASSERT_TRUE(first_welcome_after_change.has_value())
        << "the map-change Welcome never reached the joiner over the lossy link (" << new_batches
        << " new-world batches did, which a client keyed on the Welcome generation drops)";
    EXPECT_NE(*first_welcome_after_change, old_generation);
    EXPECT_GT(new_batches, 0);
    for (std::uint32_t const g : new_generations) EXPECT_EQ(g, *first_welcome_after_change);
    RecordProperty("old_batches_after_welcome", old_batches_after_welcome);
    RecordProperty("new_batches_before_welcome", new_batches_before_welcome);
    std::printf("old batches after the Welcome: %d, new batches before it: %d\n",
                old_batches_after_welcome, new_batches_before_welcome);
}

INSTANTIATE_TEST_SUITE_P(EverySuit, ClientActionsSmokeTest,
                         ::testing::Values(suit::SuitType::k_light, suit::SuitType::k_medium,
                                           suit::SuitType::k_heavy));

}  // namespace
}  // namespace unbound
