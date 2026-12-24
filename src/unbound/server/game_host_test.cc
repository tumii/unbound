/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/game_host.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/client/game_client.hpp"
#include "src/unbound/net/delay_stream.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/launch_offset.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_bundle.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/net/row_batches.hpp"
#include "src/unbound/net/snapshot_baselines.hpp"
#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/rules/match.hpp"
#include "src/unbound/rules/shootout.hpp"
#include "src/unbound/rules/spawn_gate.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/server/server_command.hpp"
#include "src/unbound/sync/record_delta.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_groups.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/testing/snapshot_receiver.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/chat_rate.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/plan_shape.hpp"
#include "unbound/common/game_version.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/player_limit.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/match.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

constexpr std::int64_t k_second_ns = 1'000'000'000;

/// \brief Predicts one tick of `client` from `input` and sends what a joining client sends for it
///   through `channel`: one k_inputs carrying the stamped controls and the tick's actions.
void sendPredicted(GameClient& client, PlayerInputState const& input, Channel& channel) {
    PredictedTick const predicted = client.predict(input);
    channel.send(encodeInputs({predicted.controls}, predicted.actions));
}

// Fixtures (flat map, agents) come from testing/net_test_util.hpp, shared
// across the netcode suites.

// Drives ONE client's Hello -> Welcome -> SpawnRequest -> spawned Welcome and
// returns the agent id it was given (k_unspawned_agent_id on timeout). The host
// keeps ticking for everyone, so other clients' streams run alongside.
// `reliable`, when given, is the joiner's own reliable stream: every datagram of the handshake
// is unwrapped through it (so the host's join-time reliable messages, e.g. the new body's
// k_agent_loadouts row, are delivered to it like to a real client) and its acks go back out.
// `team`, when given, is the funnel's team pick, sent right after the Hello on `reliable`, else on
// `team_stream` (the caller's stream for later requests), else on a handshake-local stream; a
// mode with teams gives no body before it.
std::uint64_t handshakeOn(GameHost& host, LoopbackLink& link, Channel& client,
                          ReliableStream* reliable = nullptr,
                          suit::SuitType suit = suit::SuitType::k_light,
                          std::optional<std::uint8_t> team = std::nullopt,
                          ReliableStream* team_stream = nullptr) {
    client.send(encodeHello());
    if (team) {
        ReliableStream local_stream;
        ReliableStream& pick = reliable != nullptr      ? *reliable
                               : team_stream != nullptr ? *team_stream
                                                        : local_stream;
        pick.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, *team}));
        if (reliable == nullptr) {
            for (std::vector<std::byte>& dg : pick.drainOutgoing(1)) client.send(std::move(dg));
        }
    }
    std::uint64_t my_id = k_unspawned_agent_id;
    std::int64_t reliable_ticks = 0;
    for (int t = 0; t < 200 && my_id == k_unspawned_agent_id; ++t) {
        link.advance();
        host.poll();
        host.tick();
        std::vector<std::vector<std::byte>> datagrams;
        for (auto& [from, dg] : client.receive()) {
            if (reliable != nullptr) {
                reliable->unwrap(std::move(dg), &datagrams);
            } else {
                datagrams.push_back(std::move(dg));
            }
        }
        if (reliable != nullptr) {
            for (std::vector<std::byte>& out : reliable->drainOutgoing(++reliable_ticks)) {
                client.send(std::move(out));
            }
        }
        for (std::vector<std::byte> const& dg : datagrams) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id == k_unspawned_agent_id) {
                client.send(encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit), 0, 0}));
            } else {
                my_id = id;
            }
        }
    }
    return my_id;
}

std::uint64_t handshake(GameHost& host, LoopbackLink& link, ReliableStream* reliable = nullptr,
                        suit::SuitType suit = suit::SuitType::k_light,
                        std::optional<std::uint8_t> team = std::nullopt,
                        ReliableStream* team_stream = nullptr) {
    return handshakeOn(host, link, link.client(), reliable, suit, team, team_stream);
}

// Like handshakeOn, but with an explicit (reliable) team pick sent right
// after the Hello, before the first SpawnRequest -- exactly what a real
// client's join funnel does (team screen, then spawn picker). `reliable` is
// the caller's own stream, so it can keep driving the same client afterwards.
std::uint64_t handshakeWithTeamPick(GameHost& host, LoopbackLink& link, Channel& client,
                                    ReliableStream& reliable, std::uint8_t team_id,
                                    suit::SuitType suit = suit::SuitType::k_light) {
    client.send(encodeHello());
    reliable.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, team_id}));
    std::int64_t ticks = 0;
    for (std::vector<std::byte>& dg : reliable.drainOutgoing(++ticks)) client.send(std::move(dg));
    std::uint64_t my_id = k_unspawned_agent_id;
    for (int t = 0; t < 200 && my_id == k_unspawned_agent_id; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (std::vector<std::byte>& dg : reliable.drainOutgoing(++ticks))
            client.send(std::move(dg));
        for (auto const& [from, dg] : client.receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id == k_unspawned_agent_id) {
                client.send(encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit), 0, 0}));
            } else {
                my_id = id;
            }
        }
    }
    return my_id;
}

// Like handshakeWithTeamPick, but the pick is auto: the host resolves an
// id-less joiner's auto request immediately, so the answer (k_team_assigned)
// can arrive on `reliable` before a Welcome ever carries a real agent id.
// Every assigned team_id seen (there must be exactly one) is appended to
// `assigned_out`, in arrival order.
std::uint64_t handshakeWithAutoTeam(GameHost& host, LoopbackLink& link, Channel& client,
                                    ReliableStream& reliable,
                                    std::vector<std::uint8_t>* assigned_out) {
    client.send(encodeHello());
    reliable.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_auto_team, 0}));
    std::int64_t ticks = 0;
    for (std::vector<std::byte>& dg : reliable.drainOutgoing(++ticks)) client.send(std::move(dg));
    std::uint64_t my_id = k_unspawned_agent_id;
    for (int t = 0; t < 200 && my_id == k_unspawned_agent_id; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (std::vector<std::byte>& dg : reliable.drainOutgoing(++ticks))
            client.send(std::move(dg));
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : client.receive()) reliable.unwrap(std::move(dg), &inner);
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) == MessageType::k_team_assigned) {
                assigned_out->push_back(decodeTeamAssigned(dg).team_id);
            } else if (messageType(dg) == MessageType::k_welcome) {
                std::uint64_t const id = decodeWelcomeAgentId(dg);
                if (id == k_unspawned_agent_id) {
                    client.send(encodeSpawnRequest(
                        SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
                } else {
                    my_id = id;
                }
            }
        }
    }
    return my_id;
}

// The core of the reported disc bug: a single-tick fire "click" (one input with
// fire_held, among held-false inputs) must still produce a shot. With the old
// latest-wins input handling it was routinely collapsed away; the ordered jitter
// buffer applies every buffered input, so the rising edge is seen. Sent as a
// redundant batch, exactly like the client does.
TEST(GameHostTest, SingleTickFireClickInABatchProducesAShot) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;  // lossless, zero latency
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const& loadout, double x, double y) {
            PlayerState p = makeAgent(x, y, 0);
            p.spawn.suit_type = loadout.suit;
            p.spawn.loadout.weapons = loadout.weapons;
            return p;
        },
        256, 5);

    std::uint64_t const my_id = handshake(host, link);
    ASSERT_NE(my_id, k_unspawned_agent_id);

    std::int64_t const base = toNanos(host.state().tick);
    auto input_at = [&](int k, bool fire) {
        PlayerInputState s;
        s.controls.tick = tickFromNanos(base + static_cast<std::int64_t>(k + 1) * 10'000'000);
        s.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        s.controls.fire_held = fire;
        s.intents.fire_pressed =
            fire;  // the light default's small-slot weapon (a disc launcher) is
                   // semi-auto: the rising edge IS the "click" this test is about.
        s.controls.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 5000 * mm};
        return s;
    };
    // A lone click on the first tick the switch at k=0 lets the new slot fire (the switch gate,
    // `slot_switch_duration` after the switch), surrounded by held-false: the joiner's own
    // prediction of those ticks, its controls delivered as one batch and each acting tick's
    // actions as its own k_inputs message.
    suit::SuitType joiner_suit = suit::SuitType::k_light;
    for (PlayerState const& agent : host.state().agents) {
        if (agent.spawn.agent_id == my_id) joiner_suit = agent.spawn.suit_type;
    }
    int const click =
        static_cast<int>(toNanos(suit::describe(joiner_suit).slot_switch_duration) / 10'000'000);
    GameClient client(map, my_id, host.state(), 64);
    std::vector<PlayerControls> batch;
    std::vector<std::vector<AgentAction>> acted;
    for (int k = 0; k < click + 2; ++k) {
        PredictedTick const predicted = client.predict(input_at(k, k == click));
        batch.push_back(predicted.controls);
        if (!predicted.actions.empty()) acted.push_back(predicted.actions);
    }
    link.client().send(encodeInputs(batch));
    for (std::vector<AgentAction> const& actions : acted)
        link.client().send(encodeInputs({}, actions));

    int max_owned_projectiles = 0;
    for (int t = 0; t < 30; ++t) {
        link.advance();
        host.poll();
        host.tick();
        int owned = 0;
        for (ProjectileState const& p : host.state().projectiles)
            if (p.spawn.owner == my_id) ++owned;
        max_owned_projectiles = std::max(max_owned_projectiles, owned);
    }
    EXPECT_GE(max_owned_projectiles, 1) << "the single-tick fire click never produced a shot";
}

// Respawn desync guard: respawnLocal injects a fresh spawn state at the FRONT of the agents
// vector, and stepWorld must not derive the world tick from that agent -- otherwise the world
// clock jumps backwards and the joiner's monotonic snapshot guard rejects every later snapshot
// forever.
TEST(GameHostTest, HostRespawnKeepsTheWorldClockMonotonic) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);

    for (int t = 0; t < 50; ++t) host.tick();
    std::int64_t const before_ns = toNanos(host.state().tick);
    ASSERT_EQ(before_ns, 50LL * 10'000'000);

    host.respawnLocal(makeAgent(1000.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0},
                      /*reserve_only=*/false);
    host.tick();

    EXPECT_EQ(toNanos(host.state().tick), before_ns + 10'000'000)
        << "respawn dragged the world clock (snapshots would be rejected as stale)";
    ASSERT_FALSE(host.state().agents.empty());
}

// The latency probe the adaptive prediction lead is built on: the host echoes
// a ping's opaque stamp straight back as a pong.
TEST(GameHostTest, EchoesPingAsPong) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);

    ASSERT_NE(handshake(host, link), k_unspawned_agent_id);  // a Hello opens the slot
    link.client().send(encodePing(987654321));
    link.advance();
    host.poll();
    host.tick();

    bool pong_seen = false;
    for (auto const& [from, dg] : link.client().receive()) {
        if (messageType(dg) != MessageType::k_pong) continue;  // snapshots interleave
        EXPECT_EQ(decodePong(dg), 987654321);
        pong_seen = true;
    }
    EXPECT_TRUE(pong_seen) << "the host never echoed the ping";
}

// Snapshot delta compression, end to end at the host: once the client acks a
// snapshot tick, later cadence snapshot parts name that baseline, reconstruct to
// EXACTLY the authoritative world, and are smaller than the full snapshot they
// replace.
TEST(GameHostTest, SendsDeltaSnapshotsOnceAcked) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);

    ASSERT_NE(handshake(host, link), k_unspawned_agent_id);
    // Grab the first cadence snapshot as our baseline and ack it.
    TestSnapshotReceiver receiver;
    SnapshotRecords base_records;
    std::int64_t base_ns = -1;
    for (int t = 0; t < 20 && base_ns < 0; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : link.client().receive()) {
            if (messageType(dg) == MessageType::k_snapshot_part) {
                EXPECT_FALSE(decodeSnapshotPartHeader(dg).base_tick_ns.has_value())
                    << "a first snapshot is against empty records";
            }
            std::optional<ReceivedSnapshot> const got = receiver.receive(dg);
            if (!got) continue;
            base_ns = toNanos(got->world.tick);
            base_records = snapshotRecords(got->world, got->sections, nullptr, got->owner);
        }
    }
    ASSERT_GT(base_ns, 0) << "no snapshot arrived to use as a baseline";
    link.client().send(encodeInputs({}, {}, host.mapGeneration(), {.snapshot_tick_ns = base_ns}));

    // The next cadence snapshots must come as parts against that base that rebuild the exact
    // authoritative world (compared right after the sending tick()).
    bool delta_seen = false;
    for (int t = 0; t < 20 && !delta_seen; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : link.client().receive()) {
            if (messageType(dg) != MessageType::k_snapshot_part) continue;
            SnapshotPartHeader const header = decodeSnapshotPartHeader(dg);
            ASSERT_EQ(header.count, 1) << "a one-agent snapshot fits one part";
            EXPECT_EQ(header.base_tick_ns, std::optional<std::int64_t>{base_ns});
            std::vector<std::byte> const delta = decodeSnapshotPartDelta(dg);
            std::vector<std::byte> const rebuilt = joinSnapshotRecords(
                decodeRecordDelta(base_records, delta, AgentEntryCoding::k_fields));
            EXPECT_LT(delta.size(), rebuilt.size()) << "delta did not actually compress";
            WorldState const world = deserializeWorldState(rebuilt);
            EXPECT_EQ(worldSignature(world), worldSignature(host.state()))
                << "delta-reconstructed world diverged from the authoritative one";
            delta_seen = true;
        }
    }
    EXPECT_TRUE(delta_seen) << "host never sent parts against the acked base";
}

// Smoke: agent entries coded by fields (AgentEntryCoding::k_fields) on the wire. Three falling,
// landing agents and one joiner that receives every snapshot through SnapshotIntake and acks every
// complete tick: each decodes to the host's world as that joiner views it, parts against a base
// arrive, and their deltas are smaller than the same deltas with byte-coded agent entries.
TEST(GameHostTest, FieldDeltasDecodeToTheViewedWorldAndBeatByteCodedDeltas) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id), makeAgent(4000.0, 5000.0, 40),
                      makeAgent(8000.0, 5000.0, 41)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    std::uint64_t const me = handshake(host, link);
    ASSERT_NE(me, k_unspawned_agent_id);

    TestSnapshotReceiver receiver;
    std::map<std::int64_t, ReceivedSnapshot> remembered;
    int snapshots = 0;
    int deltas = 0;
    std::size_t field_bytes = 0;
    std::size_t byte_coded_bytes = 0;
    for (int t = 0; t < 100; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : link.client().receive()) {
            std::optional<ReceivedSnapshot> const got = receiver.receive(dg);
            if (!got) continue;
            ++snapshots;
            SnapshotPartHeader const header = decodeSnapshotPartHeader(dg);
            ASSERT_EQ(header.count, 1) << "a three-agent snapshot fits one part";
            SnapshotSections const s = got->sections;
            EXPECT_EQ(got->owner, std::optional<std::uint64_t>{me});
            EXPECT_EQ(serializeWorldState(got->world, s, nullptr, got->owner),
                      serializeWorldState(viewedBy(host.state(), me), s, nullptr, me))
                << "tick " << t;
            if (header.base_tick_ns) {
                ++deltas;
                auto const base = remembered.find(*header.base_tick_ns);
                ASSERT_NE(base, remembered.end());
                ReceivedSnapshot const& b = base->second;
                std::vector<std::byte> const byte_coded = encodeRecordDelta(
                    snapshotRecords(b.world, b.sections, nullptr, b.owner),
                    snapshotRecords(got->world, s, nullptr, got->owner), AgentEntryCoding::k_bytes);
                field_bytes += decodeSnapshotPartDelta(dg).size();
                byte_coded_bytes += byte_coded.size();
            }
            remembered.insert_or_assign(toNanos(got->world.tick), *got);
            for (std::int64_t const tick : receiver.takeAcks()) {
                link.client().send(
                    encodeInputs({}, {}, host.mapGeneration(), {.snapshot_tick_ns = tick}));
            }
        }
    }
    EXPECT_GT(snapshots, 0);
    EXPECT_GT(deltas, 0) << "no part against a base arrived";
    EXPECT_LT(field_bytes, byte_coded_bytes);
}

// Client liveness: a joiner that goes silent past the timeout loses its body
// (no ghost standing on the field) and the slot reopens -- a returning client
// handshakes fresh and gets a NEW id.
TEST(GameHostTest, DropsTimedOutClientAndAcceptsRejoin) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);

    std::uint64_t const first_id = handshake(host, link);
    ASSERT_NE(first_id, k_unspawned_agent_id);
    ASSERT_TRUE(hasAgent(host.state(), first_id));

    // Silence for just over the 5s timeout: the agent must be gone.
    for (int t = 0; t < k_client_timeout_ticks + 10; ++t) {
        link.advance();
        host.poll();
        host.tick();
        (void)link.client().receive();  // drain, but send nothing
    }
    EXPECT_FALSE(hasAgent(host.state(), first_id)) << "ghost body survived the timeout";
    EXPECT_EQ(host.joinerCount(), 0U) << "slot never reopened";

    // The client comes back: fresh handshake, fresh id.
    std::uint64_t const second_id = handshake(host, link);
    ASSERT_NE(second_id, k_unspawned_agent_id);
    EXPECT_NE(second_id, first_id);
    EXPECT_TRUE(hasAgent(host.state(), second_id));
}

// Join metadata: once the joiner announces its identity (k_player_info) and
// spawns, the host's roster broadcast carries BOTH identities keyed by agent
// id -- what makes names/colors globally identical on every screen.
TEST(GameHostTest, BroadcastsRosterWithHostAndJoinerIdentity) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.setLocalIdentity(AgentIdentity{.name = "hosty", .body_color = {10, 20, 30, 255}});

    std::uint64_t const my_id = handshake(host, link);
    ASSERT_NE(my_id, k_unspawned_agent_id);
    link.client().send(
        encodePlayerInfo(AgentIdentity{.name = "joiny", .body_color = {200, 100, 50, 255}}));

    bool roster_seen = false;
    // The spawn-triggered broadcast is drained inside handshake(); wait for
    // the slow re-broadcast that heals exactly this case.
    for (int t = 0; t < static_cast<int>(k_roster_rebroadcast_ticks) && !roster_seen; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : link.client().receive()) {
            if (messageType(dg) != MessageType::k_roster_batch) continue;
            std::vector<AgentIdentity> const roster = decodeRosterBatch(dg).rows;
            if (roster.size() != 2) continue;  // pre-spawn broadcasts carry only the host
            EXPECT_EQ(roster[0].agent_id, k_ego_agent_id);
            EXPECT_EQ(roster[0].name, "hosty");
            EXPECT_EQ(roster[1].agent_id, my_id);
            EXPECT_EQ(roster[1].name, "joiny");
            EXPECT_EQ(roster[1].body_color.r, 200);
            roster_seen = true;
        }
    }
    EXPECT_TRUE(roster_seen) << "no roster with both identities arrived";
}

// Gender end to end: the host's own identity and a joiner's announced one reach a peer's
// assembled k_roster_batch roster, which agentGender reads; an id in neither entry is a bot.
TEST(GameHostTest, RosterBatchCarriesTheHostAndJoinerGendersToAgentGender) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.setLocalIdentity(AgentIdentity{.name = "hosty", .gender = Gender::k_female});

    std::uint64_t const my_id = handshake(host, link);
    ASSERT_NE(my_id, k_unspawned_agent_id);
    link.client().send(encodePlayerInfo(AgentIdentity{.name = "joiny", .gender = Gender::k_male}));

    std::vector<AgentIdentity> roster;
    for (int t = 0; t < static_cast<int>(k_roster_rebroadcast_ticks) && roster.size() != 2; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : link.client().receive()) {
            if (messageType(dg) != MessageType::k_roster_batch) continue;
            RowBatch<AgentIdentity> const batch = decodeRosterBatch(dg);
            if (batch.count == 1 && batch.rows.size() == 2) roster = batch.rows;
        }
    }
    ASSERT_EQ(roster.size(), 2U) << "no roster with both identities arrived";
    EXPECT_EQ(agentGender(roster, k_ego_agent_id), Gender::k_female);
    EXPECT_EQ(agentGender(roster, my_id), Gender::k_male);
    std::uint64_t absent = std::max(k_ego_agent_id, my_id) + 1;
    for (std::uint64_t const id : {absent, absent + 1}) {
        EXPECT_EQ(agentGender(roster, id), botGender(id)) << id;
    }
}

TEST(GameHostTest, SetLocalIdentityIgnoresAgentIdAndKeysTheEgo) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.setLocalIdentity(AgentIdentity{.agent_id = k_ego_agent_id + 1234, .name = "hosty"});
    std::vector<AgentIdentity> const roster = host.roster();
    ASSERT_EQ(roster.size(), 1u);
    EXPECT_EQ(roster[0].agent_id, k_ego_agent_id);
    EXPECT_EQ(roster[0].name, "hosty");
}

TEST(GameHostTest, RosterOmitsHostWithEmptyName) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    EXPECT_TRUE(host.roster().empty());
    host.setLocalIdentity(AgentIdentity{.name = ""});
    EXPECT_TRUE(host.roster().empty());
}

TEST(GameHostTest, RosterListsHostFirstThenIdentifiedJoiner) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    std::uint64_t const joiner_id = handshake(host, link);
    ASSERT_NE(joiner_id, k_unspawned_agent_id);
    link.client().send(encodePlayerInfo(AgentIdentity{.agent_id = 999, .name = "joiny"}));
    for (int t = 0; t < 5; ++t) {
        link.advance();
        host.poll();
        host.tick();
    }
    host.setLocalIdentity(AgentIdentity{.name = "hosty"});
    std::vector<AgentIdentity> const roster = host.roster();
    ASSERT_EQ(roster.size(), 2u);
    EXPECT_EQ(roster[0].agent_id, k_ego_agent_id);
    EXPECT_EQ(roster[0].name, "hosty");
    EXPECT_EQ(roster[1].agent_id, joiner_id);
    EXPECT_EQ(roster[1].name, "joiny");
}

// Spawn markers mirror the roster: the host persists its own reservation
// (respawnLocal) and the joiner's (its own k_spawn_request IS the
// reservation announcement), then broadcasts the set as
// k_spawn_markers_batch rows keyed by agent id -- what draws everyone's spawn marker.
TEST(GameHostTest, BroadcastsSpawnMarkersWithHostAndJoiner) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    // Zero separation: this test is about the broadcast shape, not the reservation search --
    // a teamless host and joiner (both team 0) would otherwise be "same side" and the joiner's
    // pick would be relocated away from the host's.
    host.setSpawnReservationDistance(0.0);
    PlayerState host_spawn = makeAgent(111.0, 5000.0, k_ego_agent_id, suit::SuitType::k_heavy);
    host_spawn.live.body.position.y = exactLengthFromMm(222);
    host.respawnLocal(host_spawn, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false);

    std::uint64_t const my_id = handshake(host, link);
    ASSERT_NE(my_id, k_unspawned_agent_id);
    SpawnRequestData joiner_request{defaultLoadout(suit::SuitType::k_medium), -333, 444};
    joiner_request.dir_x_milli = 0;
    joiner_request.dir_y_milli = -1000;
    link.client().send(encodeSpawnRequest(joiner_request));

    bool markers_seen = false;
    for (int t = 0; t < 250 && !markers_seen; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : link.client().receive()) {
            if (messageType(dg) != MessageType::k_spawn_markers_batch) continue;
            std::vector<SpawnMarkerEntryData> const markers = decodeSpawnMarkerBatch(dg).rows;
            if (markers.size() != 2) continue;  // pre-spawn broadcasts carry only the host
            EXPECT_EQ(markers[0].agent_id, k_ego_agent_id);
            EXPECT_EQ(markers[0].marker.x_mm, 111);
            EXPECT_EQ(markers[0].marker.suit, suit::SuitType::k_heavy);
            EXPECT_EQ(markers[1].agent_id, my_id);
            EXPECT_EQ(markers[1].marker.x_mm, -333);
            EXPECT_EQ(markers[1].marker.dir_y_milli, -1000);
            markers_seen = true;
        }
    }
    EXPECT_TRUE(markers_seen) << "no spawn-markers datagram with both entries arrived";
}

// A host with the ego and one spawned joiner, pumped tick by tick with a count of the datagrams
// of each type the joiner received (plain, not unwrapped).
struct AbuseRig {
    GameMap map = makeFlatMap();
    LoopbackLink link;
    GameHost host;
    std::uint64_t joiner_id = k_unspawned_agent_id;
    std::map<MessageType, int> received;
    // The set of every k_roster_batch received.
    std::set<std::uint32_t> roster_sets;

    AbuseRig()
        : host(
              map,
              [] {
                  WorldState initial;
                  initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
                  return initial;
              }(),
              &link.server(), [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); },
              256, 5) {
        host.setSpawnReservationDistance(0.0);
        joiner_id = handshake(host, link);
    }

    void pump(int ticks) {
        for (int t = 0; t < ticks; ++t) {
            link.advance();
            host.poll();
            host.tick();
            link.advance();
            for (auto const& [from, dg] : link.client().receive()) {
                ++received[messageType(dg)];
                if (messageType(dg) == MessageType::k_roster_batch) {
                    roster_sets.insert(readRowBatchHeader(dg, MessageType::k_roster_batch).set);
                }
            }
        }
    }

    // Pumps until a slow-cadence k_roster_batch arrives (nothing else changes the roster
    // meanwhile), so the next k_roster_rebroadcast_ticks - 1 ticks carry no cadence broadcast.
    void pumpPastCadence() {
        int const before = received[MessageType::k_roster_batch];
        for (std::uint64_t t = 0;
             t <= k_roster_rebroadcast_ticks && received[MessageType::k_roster_batch] == before;
             ++t) {
            pump(1);
        }
        ASSERT_GT(received[MessageType::k_roster_batch], before);
    }
};

// A Hello from a joiner already holding a slot is answered again only once
// k_hello_repeat_min_ticks host ticks have passed since the last answered one.
TEST(GameHostAbuseTest, ARepeatedHelloInsideTheRepeatIntervalIsIgnored) {
    AbuseRig rig;
    ASSERT_NE(rig.joiner_id, k_unspawned_agent_id);
    rig.received.clear();
    rig.link.client().send(encodeHello());
    rig.pump(5);
    EXPECT_EQ(rig.received[MessageType::k_welcome], 0);

    rig.pump(static_cast<int>(k_hello_repeat_min_ticks));
    rig.link.client().send(encodeHello());
    rig.pump(2);
    EXPECT_EQ(rig.received[MessageType::k_welcome], 1);
    EXPECT_GE(rig.received[MessageType::k_roster_batch], 1)
        << "an answered Hello carries the roster";
    EXPECT_GE(rig.received[MessageType::k_spawn_markers_batch], 1)
        << "an answered Hello carries the spawn markers";
}

// No roster entry, on the host or on the wire, carries a uid.
TEST(GameHostAbuseTest, TheRosterNeverCarriesAUid) {
    AbuseRig rig;
    rig.host.setLocalIdentity(AgentIdentity{.name = "hosty", .uid = 7});
    rig.link.client().send(encodePlayerInfo(AgentIdentity{.name = "joiny", .uid = 42}));
    std::vector<AgentIdentity> last_wire;  // every row of the newest roster set received
    std::optional<std::uint32_t> last_set;
    for (int t = 0; t < 10; ++t) {
        rig.link.advance();
        rig.host.poll();
        rig.host.tick();
        rig.link.advance();
        for (auto const& [from, dg] : rig.link.client().receive()) {
            if (messageType(dg) != MessageType::k_roster_batch) continue;
            RowBatch<AgentIdentity> const batch = decodeRosterBatch(dg);
            if (last_set != batch.set) last_wire.clear();
            last_set = batch.set;
            last_wire.insert(last_wire.end(), batch.rows.begin(), batch.rows.end());
        }
    }
    std::vector<AgentIdentity> const roster = rig.host.roster();
    ASSERT_EQ(roster.size(), 2u);
    ASSERT_EQ(last_wire.size(), 2u);
    for (AgentIdentity const& entry : roster) EXPECT_EQ(entry.uid, 0u);
    for (AgentIdentity const& entry : last_wire) EXPECT_EQ(entry.uid, 0u);
}

// An unchanged re-announce sends no roster; a changed one does, once.
TEST(GameHostAbuseTest, OnlyAChangedRosterIsBroadcast) {
    AbuseRig rig;
    AgentIdentity const identity{.name = "joiny", .body_color = {1, 2, 3, 255}};
    rig.link.client().send(encodePlayerInfo(identity));
    rig.pump(5);
    rig.pumpPastCadence();
    rig.received.clear();
    rig.roster_sets.clear();
    for (int i = 0; i < 5; ++i) {
        rig.link.client().send(encodePlayerInfo(identity));
        rig.pump(2);
    }
    EXPECT_EQ(rig.received[MessageType::k_roster_batch], 0);
    AgentIdentity renamed = identity;
    renamed.name = "joiny2";
    rig.link.client().send(encodePlayerInfo(renamed));
    rig.pump(2);
    EXPECT_EQ(rig.roster_sets.size(), 1U) << "one roster send, as one set of batches";
}

// Reserve-only requests closer than k_reserve_request_min_interval_ns are held back; the newest
// held one lands once the interval has passed. An unchanged marker list is not re-sent.
TEST(GameHostAbuseTest, ReserveOnlyRequestsAreRateLimitedAndUnchangedMarkersNotResent) {
    AbuseRig rig;
    auto const reserve_at = [&](std::int64_t x_mm) {
        SpawnRequestData request{defaultLoadout(suit::SuitType::k_light), x_mm, 5000};
        request.reserve_only = true;
        rig.link.client().send(encodeSpawnRequest(request));
    };
    auto const joiner_marker_x = [&]() -> std::optional<std::int64_t> {
        for (SpawnMarkerEntryData const& entry : rig.host.spawnMarkers()) {
            if (entry.agent_id == rig.joiner_id) return entry.marker.x_mm;
        }
        return std::nullopt;
    };
    int const interval_ticks =
        static_cast<int>(k_reserve_request_min_interval_ns / k_physics_tick_ns);
    rig.pump(interval_ticks);
    reserve_at(-2000);
    rig.pump(1);
    std::optional<std::int64_t> const first = joiner_marker_x();
    ASSERT_TRUE(first.has_value());
    reserve_at(1000);
    reserve_at(2000);
    rig.pump(1);
    EXPECT_EQ(joiner_marker_x(), first) << "a request inside the interval landed at once";
    rig.pump(interval_ticks);
    std::optional<std::int64_t> const held = joiner_marker_x();
    ASSERT_TRUE(held.has_value());
    EXPECT_NE(*held, *first) << "the held request never landed";

    // The same spot again, past the interval and the cadence: no marker datagram goes out.
    rig.pumpPastCadence();
    rig.received.clear();
    reserve_at(2000);
    rig.pump(5);
    EXPECT_EQ(joiner_marker_x(), held);
    EXPECT_EQ(rig.received[MessageType::k_spawn_markers_batch], 0);
}

// Messages a full reliable outbox refuses are counted.
TEST(GameHostAbuseTest, AFullReliableOutboxIsCounted) {
    AbuseRig rig;
    ASSERT_NE(rig.joiner_id, k_unspawned_agent_id);
    EXPECT_EQ(rig.host.reliableSendsRefused(), 0u);
    for (int i = 0; i < 1100; ++i) rig.host.postLocalChat(ChatScope::k_all, "line");
    EXPECT_GT(rig.host.reliableSendsRefused(), 0u);
}

// Field-wise equality of two marker lists (SpawnMarkerEntryData has no operator==).
void expectSameMarkers(std::vector<SpawnMarkerEntryData> const& got,
                       std::vector<SpawnMarkerEntryData> const& want) {
    ASSERT_EQ(got.size(), want.size());
    for (std::size_t i = 0; i < got.size(); ++i) {
        EXPECT_EQ(got[i].agent_id, want[i].agent_id) << "entry " << i;
        EXPECT_EQ(got[i].team_id, want[i].team_id) << "entry " << i;
        EXPECT_EQ(got[i].marker.x_mm, want[i].marker.x_mm) << "entry " << i;
        EXPECT_EQ(got[i].marker.y_mm, want[i].marker.y_mm) << "entry " << i;
        EXPECT_EQ(got[i].marker.dir_x_milli, want[i].marker.dir_x_milli) << "entry " << i;
        EXPECT_EQ(got[i].marker.dir_y_milli, want[i].marker.dir_y_milli) << "entry " << i;
        EXPECT_EQ(got[i].marker.suit, want[i].marker.suit) << "entry " << i;
    }
}

// A teamless host on makeFlatMap with three reservations: the host ego's, joiner B's (client 0,
// spawned, with an agent id) and joiner A's (client 1, a reserve_only request only: a
// reservation without an agent id).
class SpawnMarkerIdentityTest : public ::testing::Test {
   protected:
    SpawnMarkerIdentityTest()
        : m_a_link(m_link.addClient()),
          m_host(
              m_map, initialWorld(), &m_link.server(),
              [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5) {
        m_host.setSpawnReservationDistance(0.0);  // keep each request where it was asked
        m_host.respawnLocal(makeAgent(100.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0},
                            /*reserve_only=*/true);
        m_b_id = handshake(m_host, m_link);
        m_a_link.send(encodeHello());
        m_a_link.send(encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light),
                                                          -7000, 3000, 0, 1000,
                                                          /*reserve_only=*/true}));
        for (int t = 0; t < 10; ++t) step();
    }

    static WorldState initialWorld() {
        WorldState initial;
        initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
        return initial;
    }

    void step() {
        m_link.advance();
        m_host.poll();
        m_host.tick();
        (void)m_link.client(0).receive();
        (void)m_a_link.receive();
    }

    PeerId peerA() const { return m_link.peerOf(1); }
    PeerId peerB() const { return m_link.peerOf(0); }

    GameMap const m_map = makeFlatMap();
    LoopbackLink m_link;
    Channel& m_a_link;
    GameHost m_host;
    std::uint64_t m_b_id = k_unspawned_agent_id;
};

TEST_F(SpawnMarkerIdentityTest, SpawnMarkersCarryTheHostTheUnspawnedSentinelAndTheRealId) {
    ASSERT_NE(m_b_id, k_unspawned_agent_id);
    std::vector<SpawnMarkerEntryData> const all = m_host.spawnMarkers();
    ASSERT_EQ(all.size(), 3U);
    auto const count = [&](std::uint64_t id) {
        return std::count_if(all.begin(), all.end(),
                             [&](SpawnMarkerEntryData const& m) { return m.agent_id == id; });
    };
    EXPECT_EQ(count(k_ego_agent_id), 1);
    EXPECT_EQ(count(m_b_id), 1);
    EXPECT_EQ(count(k_unspawned_agent_id), 1);
    for (SpawnMarkerEntryData const& m : all) {
        if (m.agent_id == k_unspawned_agent_id) EXPECT_EQ(m.marker.x_mm, -7000);
    }
}

TEST_F(SpawnMarkerIdentityTest, AnUnspawnedJoinersOwnListLacksOnlyItsOwnEntry) {
    std::vector<SpawnMarkerEntryData> expected;
    for (SpawnMarkerEntryData const& m : m_host.spawnMarkers()) {
        if (m.agent_id != k_unspawned_agent_id) expected.push_back(m);
    }
    ASSERT_EQ(expected.size(), 2U);
    expectSameMarkers(m_host.spawnMarkersFor(peerA()), expected);
}

// With two unspawned joiners, each one's list drops only its own entry (found by its own reserved
// position, never by id) and keeps the other's sentinel entry.
TEST_F(SpawnMarkerIdentityTest, TwoUnspawnedJoinersEachLoseOnlyTheirOwnEntry) {
    Channel& c_link = m_link.addClient();
    PeerId const peer_c = m_link.peerOf(2);
    c_link.send(encodeHello());
    c_link.send(encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 6000,
                                                    -4000, 0, 1000, /*reserve_only=*/true}));
    for (int t = 0; t < 10; ++t) {
        step();
        (void)c_link.receive();
    }
    std::vector<SpawnMarkerEntryData> const all = m_host.spawnMarkers();
    ASSERT_EQ(all.size(), 4U);
    auto const without_at = [&](std::int64_t x_mm, std::int64_t y_mm) {
        std::vector<SpawnMarkerEntryData> out;
        int dropped = 0;
        for (SpawnMarkerEntryData const& m : all) {
            if (m.marker.x_mm == x_mm && m.marker.y_mm == y_mm) {
                ++dropped;
                continue;
            }
            out.push_back(m);
        }
        EXPECT_EQ(dropped, 1);
        return out;
    };
    std::vector<SpawnMarkerEntryData> const for_a = m_host.spawnMarkersFor(peerA());
    expectSameMarkers(for_a, without_at(-7000, 3000));
    EXPECT_EQ(std::count_if(for_a.begin(), for_a.end(),
                            [](SpawnMarkerEntryData const& m) {
                                return m.agent_id == k_unspawned_agent_id && m.marker.x_mm == 6000;
                            }),
              1)
        << "A's list must keep C's sentinel entry";
    std::vector<SpawnMarkerEntryData> const for_c = m_host.spawnMarkersFor(peer_c);
    expectSameMarkers(for_c, without_at(6000, -4000));
    EXPECT_EQ(std::count_if(for_c.begin(), for_c.end(),
                            [](SpawnMarkerEntryData const& m) {
                                return m.agent_id == k_unspawned_agent_id && m.marker.x_mm == -7000;
                            }),
              1)
        << "C's list must keep A's sentinel entry";
}

TEST_F(SpawnMarkerIdentityTest, ASpawnedJoinerGetsTheFullList) {
    expectSameMarkers(m_host.spawnMarkersFor(peerB()), m_host.spawnMarkers());
}

TEST_F(SpawnMarkerIdentityTest, AnUnknownPeerGetsTheFullList) {
    expectSameMarkers(m_host.spawnMarkersFor(PeerId::k_none), m_host.spawnMarkers());
}

TEST_F(SpawnMarkerIdentityTest, AMarkerChangeReachesEachPeerAsItsOwnListAndTheFeedAsTheFull) {
    m_host.setRecordFeed(true);
    (void)m_host.takeRecordFeed();
    m_host.respawnLocal(makeAgent(2500.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0},
                        /*reserve_only=*/true);
    m_link.advance();
    m_host.poll();
    m_host.tick();
    m_link.advance();

    std::optional<std::vector<SpawnMarkerEntryData>> a_got;
    for (auto const& [from, dg] : m_a_link.receive()) {
        if (messageType(dg) == MessageType::k_spawn_markers_batch)
            a_got = decodeSpawnMarkerBatch(dg).rows;
    }
    ASSERT_TRUE(a_got.has_value()) << "A got no k_spawn_markers_batch after the change";
    expectSameMarkers(*a_got, m_host.spawnMarkersFor(peerA()));

    int fed = 0;
    for (std::vector<std::byte> const& dg : m_host.takeRecordFeed()) {
        if (messageType(dg) != MessageType::k_spawn_markers) continue;
        ++fed;
        expectSameMarkers(decodeSpawnMarkers(dg), m_host.spawnMarkers());
    }
    EXPECT_EQ(fed, 1);
}

// The datagrams of `type` among `received`, grouped by their row-batch set, in arrival order.
std::vector<std::pair<std::uint32_t, std::vector<std::vector<std::byte>>>> batchSets(
    std::vector<std::vector<std::byte>> const& received, MessageType type) {
    std::vector<std::pair<std::uint32_t, std::vector<std::vector<std::byte>>>> sets;
    for (std::vector<std::byte> const& dg : received) {
        if (messageType(dg) != type) continue;
        std::uint32_t const set = readRowBatchHeader(dg, type).set;
        if (sets.empty() || sets.back().first != set)
            sets.emplace_back(set, std::vector<std::vector<std::byte>>{});
        sets.back().second.push_back(dg);
    }
    return sets;
}

std::vector<std::vector<std::byte>> datagramsOf(Channel& client) {
    std::vector<std::vector<std::byte>> out;
    for (auto& [from, dg] : client.receive()) out.push_back(std::move(dg));
    return out;
}

void expectNoWholeRosterOrMarkers(std::vector<std::vector<std::byte>> const& received) {
    for (std::vector<std::byte> const& dg : received) {
        EXPECT_NE(messageType(dg), MessageType::k_roster) << "a whole k_roster reached a peer";
        EXPECT_NE(messageType(dg), MessageType::k_spawn_markers)
            << "a whole k_spawn_markers reached a peer";
    }
}

TEST_F(SpawnMarkerIdentityTest, AMarkerChangeSendsEveryPeerTheBatchesOfItsOwnList) {
    m_host.respawnLocal(makeAgent(2500.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0},
                        /*reserve_only=*/true);
    m_link.advance();
    m_host.poll();
    m_host.tick();
    m_link.advance();
    std::vector<std::vector<std::byte>> const a_got = datagramsOf(m_a_link);
    std::vector<std::vector<std::byte>> const b_got = datagramsOf(m_link.client(0));
    for (auto const& [got, peer] : {std::pair{&a_got, peerA()}, std::pair{&b_got, peerB()}}) {
        expectNoWholeRosterOrMarkers(*got);
        auto const sets = batchSets(*got, MessageType::k_spawn_markers_batch);
        ASSERT_EQ(sets.size(), 1U) << "one marker set per peer for the change";
        EXPECT_EQ(sets[0].second,
                  encodeSpawnMarkerBatches(m_host.spawnMarkersFor(peer), sets[0].first));
    }
}

// A tdm host (two teams) on makeFlatMap with three reservations: the host ego's on team 1, joiner
// P (client 0) on team 1 and joiner Q (client 1) on team 2, each spawned with an agent id.
class SpawnMarkerTeamTest : public ::testing::Test {
   protected:
    SpawnMarkerTeamTest()
        : m_q_link(m_link.addClient()),
          m_host(
              m_map, WorldState{}, &m_link.server(),
              [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5) {
        m_host.setModeRules(rulesFor(ModeKind::k_tdm));
        m_host.setSpawnReservationDistance(0.0);
        EXPECT_TRUE(m_host.requestLocalTeam(1));
        m_host.respawnLocal(makeAgent(100.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0},
                            /*reserve_only=*/true);
        m_p_id = handshakeWithTeamPick(m_host, m_link, m_link.client(), m_p_stream, 1);
        m_q_id = handshakeWithTeamPick(m_host, m_link, m_q_link, m_q_stream, 2);
        for (int t = 0; t < 10; ++t) step();
    }

    void step() {
        m_link.advance();
        m_host.poll();
        m_host.tick();
        for (Channel* c : m_clients) (void)c->receive();
    }

    std::uint8_t teamOfRow(std::uint64_t id) const {
        for (SpawnMarkerEntryData const& m : m_host.spawnMarkers()) {
            if (m.agent_id == id) return m.team_id;
        }
        ADD_FAILURE() << "no marker for agent " << id;
        return 0;
    }

    static bool holds(std::vector<SpawnMarkerEntryData> const& rows, std::uint64_t id) {
        return std::any_of(rows.begin(), rows.end(),
                           [&](SpawnMarkerEntryData const& m) { return m.agent_id == id; });
    }

    PeerId peerP() const { return m_link.peerOf(0); }
    PeerId peerQ() const { return m_link.peerOf(1); }

    GameMap const m_map = makeFlatMap();
    LoopbackLink m_link;
    Channel& m_q_link;
    GameHost m_host;
    ReliableStream m_p_stream;
    ReliableStream m_q_stream;
    std::vector<Channel*> m_clients{&m_link.client(), &m_q_link};
    std::uint64_t m_p_id = k_unspawned_agent_id;
    std::uint64_t m_q_id = k_unspawned_agent_id;
};

TEST_F(SpawnMarkerTeamTest, TheFixtureHoldsOneMarkerPerSideAsSetUp) {
    ASSERT_NE(m_p_id, k_unspawned_agent_id);
    ASSERT_NE(m_q_id, k_unspawned_agent_id);
    ASSERT_EQ(m_host.spawnMarkers().size(), 3U);
    EXPECT_EQ(teamOfRow(k_ego_agent_id), 1);
    EXPECT_EQ(teamOfRow(m_p_id), 1);
    EXPECT_EQ(teamOfRow(m_q_id), 2);
}

TEST_F(SpawnMarkerTeamTest, ATeamOneJoinerGetsItsOwnAndTheHostsRowsButNotTeamTwos) {
    std::vector<SpawnMarkerEntryData> const for_p = m_host.spawnMarkersFor(peerP());
    EXPECT_EQ(for_p.size(), 2U);
    EXPECT_TRUE(holds(for_p, m_p_id));
    EXPECT_TRUE(holds(for_p, k_ego_agent_id));
    for (SpawnMarkerEntryData const& m : for_p) EXPECT_NE(m.team_id, 2) << "agent " << m.agent_id;
}

TEST_F(SpawnMarkerTeamTest, ATeamTwoJoinerGetsOnlyItsOwnRow) {
    std::vector<SpawnMarkerEntryData> const for_q = m_host.spawnMarkersFor(peerQ());
    ASSERT_EQ(for_q.size(), 1U);
    EXPECT_EQ(for_q[0].agent_id, m_q_id);
    EXPECT_EQ(for_q[0].team_id, 2);
}

TEST_F(SpawnMarkerTeamTest, TheKeptRowsFollowSpawnMarkersOrder) {
    std::vector<SpawnMarkerEntryData> expected;
    for (SpawnMarkerEntryData const& m : m_host.spawnMarkers()) {
        if (m.team_id != 2) expected.push_back(m);
    }
    expectSameMarkers(m_host.spawnMarkersFor(peerP()), expected);
}

TEST_F(SpawnMarkerTeamTest, TheWholeListStillCarriesEverySide) {
    std::vector<SpawnMarkerEntryData> const all = m_host.spawnMarkers();
    EXPECT_TRUE(holds(all, k_ego_agent_id));
    EXPECT_TRUE(holds(all, m_p_id));
    EXPECT_TRUE(holds(all, m_q_id));
}

TEST_F(SpawnMarkerTeamTest, AJoinerMovedToSpectatorsGetsEveryRow) {
    Channel& r_link = m_link.addClient();
    m_clients.push_back(&r_link);
    ReliableStream r_stream;
    std::uint64_t const r_id = handshakeWithTeamPick(m_host, m_link, r_link, r_stream, 1);
    ASSERT_NE(r_id, k_unspawned_agent_id);
    for (std::int64_t t = 0; t < k_team_request_refill_ns / k_physics_tick_ns; ++t) step();
    r_stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_spectate, 0}));
    for (std::vector<std::byte>& dg : r_stream.drainOutgoing(1000)) r_link.send(std::move(dg));
    for (int t = 0; t < 10; ++t) step();
    bool spectating = false;
    for (ScoreEntryData const& e : m_host.scores()) {
        if (e.agent_id == r_id) spectating = e.team_id == k_spectator_team;
    }
    ASSERT_TRUE(spectating) << "the spectate request did not land";

    std::vector<SpawnMarkerEntryData> const all = m_host.spawnMarkers();
    EXPECT_TRUE(holds(all, k_ego_agent_id));
    EXPECT_TRUE(holds(all, m_p_id));
    EXPECT_TRUE(holds(all, m_q_id));
    expectSameMarkers(m_host.spawnMarkersFor(m_link.peerOf(2)), all);
}

TEST_F(SpawnMarkerTeamTest, AJoinerWithNoIdAndNoTeamGetsEveryRowButItsOwn) {
    Channel& r_link = m_link.addClient();
    m_clients.push_back(&r_link);
    r_link.send(encodeHello());
    r_link.send(encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), -7000,
                                                    3000, 0, 1000, /*reserve_only=*/true}));
    for (int t = 0; t < 10; ++t) step();
    std::vector<SpawnMarkerEntryData> expected;
    for (SpawnMarkerEntryData const& m : m_host.spawnMarkers()) {
        bool const own =
            m.agent_id == k_unspawned_agent_id && m.marker.x_mm == -7000 && m.marker.y_mm == 3000;
        if (!own) expected.push_back(m);
    }
    EXPECT_TRUE(holds(expected, m_q_id)) << "a teamless viewer must keep the team-2 row";
    EXPECT_TRUE(holds(expected, m_p_id));
    expectSameMarkers(m_host.spawnMarkersFor(m_link.peerOf(2)), expected);
}

// The scenario the app runs: both joiners send a new reserve-only spawn request; the
// k_spawn_markers_batch datagrams each peer gets after the tick decode to rows of its own side.
TEST_F(SpawnMarkerTeamTest, EachPeersMarkerDatagramsCarryOnlyItsOwnSidesRows) {
    m_link.client().send(encodeSpawnRequest(SpawnRequestData{
        defaultLoadout(suit::SuitType::k_light), 2000, 1000, 0, 1000, /*reserve_only=*/true}));
    m_q_link.send(encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light),
                                                      -2000, -1000, 0, 1000,
                                                      /*reserve_only=*/true}));
    m_link.advance();
    m_host.poll();
    m_host.tick();
    m_link.advance();
    for (auto const& [client, team] :
         {std::pair{&m_link.client(), std::uint8_t{1}}, std::pair{&m_q_link, std::uint8_t{2}}}) {
        int rows = 0;
        for (auto const& [from, dg] : client->receive()) {
            if (messageType(dg) != MessageType::k_spawn_markers_batch) continue;
            for (SpawnMarkerEntryData const& m : decodeSpawnMarkerBatch(dg).rows) {
                ++rows;
                EXPECT_TRUE(m.team_id == team || m.team_id == 0)
                    << "peer on team " << int{team} << " got a team " << int{m.team_id} << " row";
            }
        }
        EXPECT_GT(rows, 0) << "peer on team " << int{team} << " got no marker rows";
    }
}

// After a roster change every peer gets the k_roster_batch datagrams of one set, newer than every
// roster set it got before, that are encodeRosterBatches(roster(), set) (no uid on the wire); the
// record feed gets one whole k_roster equal to encodeRoster(roster()).
TEST(GameHostTest, ARosterChangeSendsEveryPeerOneNewerBatchSetAndFeedsOneWholeRoster) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    Channel& second = link.addClient();
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.setLocalIdentity(
        AgentIdentity{.name = "hosty", .body_color = {10, 20, 30, 255}, .uid = 77});
    ASSERT_NE(handshake(host, link), k_unspawned_agent_id);
    link.client().send(encodePlayerInfo(AgentIdentity{.name = "joiny", .uid = 5}));
    second.send(encodeHello());
    for (int t = 0; t < 5; ++t) {  // the identity and the Hello land; their sends are drained
        link.advance();
        host.poll();
        host.tick();
        link.advance();
        (void)link.client().receive();
        (void)second.receive();
    }
    host.setRecordFeed(true);
    (void)host.takeRecordFeed();

    std::map<int, std::uint32_t> newest_set;  // per client index
    bool renamed_seen = false;
    for (int t = 0; t < static_cast<int>(k_roster_rebroadcast_ticks) + 10; ++t) {
        SCOPED_TRACE(t);
        if (t == 20) link.client().send(encodePlayerInfo(AgentIdentity{.name = "joiny2"}));
        link.advance();
        host.poll();
        host.tick();
        link.advance();
        std::vector<AgentIdentity> const roster = host.roster();
        bool const renamed_now =
            std::ranges::any_of(roster, [](AgentIdentity const& e) { return e.name == "joiny2"; });
        bool const change_tick = renamed_now && !renamed_seen;
        renamed_seen = renamed_now;

        int fed = 0;
        for (std::vector<std::byte> const& dg : host.takeRecordFeed()) {
            if (messageType(dg) != MessageType::k_roster) continue;
            ++fed;
            EXPECT_EQ(dg, encodeRoster(roster));
        }
        if (change_tick) EXPECT_EQ(fed, 1) << "the change feeds one whole k_roster";

        int client_index = 0;
        for (Channel* client : {&link.client(), &second}) {
            SCOPED_TRACE(client_index);
            std::vector<std::vector<std::byte>> const got = datagramsOf(*client);
            expectNoWholeRosterOrMarkers(got);
            auto const sets = batchSets(got, MessageType::k_roster_batch);
            if (change_tick) EXPECT_EQ(sets.size(), 1U) << "the change sends each peer one set";
            for (auto const& [set, batches] : sets) {
                if (newest_set.contains(client_index)) EXPECT_GT(set, newest_set[client_index]);
                newest_set[client_index] = set;
                EXPECT_EQ(batches, encodeRosterBatches(roster, set));
                for (std::vector<std::byte> const& dg : batches) {
                    for (AgentIdentity const& row : decodeRosterBatch(dg).rows) {
                        EXPECT_EQ(row.uid, 0U);
                    }
                }
            }
            ++client_index;
        }
    }
    EXPECT_TRUE(renamed_seen) << "the rename never reached roster()";
    EXPECT_EQ(newest_set.size(), 2U) << "both peers got roster sets";
}

// An answered Hello sends that peer the roster and spawn-marker batches, each under a new set,
// that are encodeRosterBatches(roster(), set) and encodeSpawnMarkerBatches(spawnMarkersFor(peer),
// set).
TEST(GameHostTest, AnAnsweredHelloSendsThatPeerNewRosterAndMarkerSets) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.setLocalIdentity(AgentIdentity{.name = "hosty"});
    host.respawnLocal(makeAgent(100.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0},
                      /*reserve_only=*/true);
    ASSERT_NE(handshake(host, link), k_unspawned_agent_id);

    std::map<MessageType, std::uint32_t> newest;
    auto const pump = [&](bool check_welcome) {
        link.advance();
        host.poll();
        host.tick();
        link.advance();
        std::vector<std::vector<std::byte>> const got = datagramsOf(link.client());
        expectNoWholeRosterOrMarkers(got);
        bool const welcomed = std::ranges::any_of(got, [](std::vector<std::byte> const& dg) {
            return messageType(dg) == MessageType::k_welcome;
        });
        for (MessageType const type :
             {MessageType::k_roster_batch, MessageType::k_spawn_markers_batch}) {
            auto const sets = batchSets(got, type);
            if (check_welcome && welcomed) {
                EXPECT_GE(sets.size(), 1U)
                    << "the answered Hello carries type " << static_cast<int>(type);
            }
            for (auto const& [set, batches] : sets) {
                if (newest.contains(type)) EXPECT_GT(set, newest[type]);
                newest[type] = set;
                EXPECT_EQ(batches, type == MessageType::k_roster_batch
                                       ? encodeRosterBatches(host.roster(), set)
                                       : encodeSpawnMarkerBatches(
                                             host.spawnMarkersFor(link.peerOf(0)), set));
            }
        }
        return welcomed;
    };
    for (int t = 0; t < static_cast<int>(k_hello_repeat_min_ticks) + 2; ++t) (void)pump(false);
    link.client().send(encodeHello());
    bool welcomed = false;
    for (int t = 0; t < 3 && !welcomed; ++t) welcomed = pump(true);
    EXPECT_TRUE(welcomed) << "the repeated Hello past the interval was not answered";
}

// The host broadcasts the scoreboard on its slow cadence: after enough ticks
// a k_stats datagram arrives carrying a row per known agent (from the
// underlying GameServer's stats), which the client scoreboard renders.
TEST(GameHostTest, BroadcastsStats) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    // Latch a peer so broadcasts actually go out.
    link.client().send(encodeHello());

    bool stats_seen = false;
    for (int t = 0; t < static_cast<int>(k_roster_rebroadcast_ticks) && !stats_seen; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : link.client().receive()) {
            if (messageType(dg) != MessageType::k_stats_batch) continue;
            std::vector<ScoreEntryData> const scores = decodeStatsBatch(dg).rows;
            EXPECT_FALSE(scores.empty()) << "stats broadcast carried no rows";
            stats_seen = true;
        }
    }
    EXPECT_TRUE(stats_seen) << "host never broadcast a k_stats datagram";
}

// Per stats cadence every joiner gets the k_stats_batch datagrams of one set, newer than the
// previous cadence's, whose rows in index order are scores() right after the tick that sent them;
// the record feed keeps one whole k_stats equal to encodeStats(scores()); no k_stats goes over the
// link.
TEST(GameHostTest, StatsCadenceSendsOneNewerBatchSetPerCadenceAndFeedsOneWholeStats) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.setRecordFeed(true);
    (void)host.takeRecordFeed();  // the convergent group setRecordFeed(true) queues
    link.client().send(encodeHello());

    // encodeStats(scores()) right after each tick that fed a k_stats, in cadence order.
    std::vector<std::vector<std::byte>> expected;
    std::vector<std::uint32_t> sets;  // in arrival order, one entry per set seen
    std::vector<std::vector<std::byte>> current;
    auto const check_set = [&](std::vector<std::vector<std::byte>> const& batches) {
        std::vector<ScoreEntryData> rows;
        for (std::size_t i = 0; i < batches.size(); ++i) {
            RowBatch<ScoreEntryData> const b = decodeStatsBatch(batches[i]);
            EXPECT_EQ(b.index, i);
            EXPECT_EQ(b.count, batches.size());
            rows.insert(rows.end(), b.rows.begin(), b.rows.end());
        }
        ASSERT_LE(sets.size(), expected.size()) << "a stats set arrived without a fed k_stats";
        // Every field of every row: the whole-table encoding of the rows equals the fed one.
        EXPECT_EQ(encodeStats(rows), expected[sets.size() - 1]);
    };
    for (int t = 0; t < (2 * static_cast<int>(k_roster_rebroadcast_ticks)) + 10; ++t) {
        link.advance();
        host.poll();
        host.tick();
        std::vector<std::byte> const after_tick = encodeStats(host.scores());
        for (std::vector<std::byte> const& dg : host.takeRecordFeed()) {
            if (messageType(dg) != MessageType::k_stats) continue;
            EXPECT_EQ(dg, after_tick);
            expected.push_back(after_tick);
        }
        for (auto const& [from, dg] : link.client().receive()) {
            EXPECT_NE(messageType(dg), MessageType::k_stats) << "k_stats went over the link";
            if (messageType(dg) != MessageType::k_stats_batch) continue;
            std::uint32_t const set = decodeStatsBatch(dg).set;
            if (sets.empty() || sets.back() != set) {
                if (!current.empty()) check_set(current);
                current.clear();
                if (!sets.empty()) EXPECT_GT(set, sets.back());
                sets.push_back(set);
            }
            current.push_back(dg);
        }
    }
    if (!current.empty()) check_set(current);
    EXPECT_GE(sets.size(), 2U) << "two cadences should each send a stats set";
    EXPECT_EQ(expected.size(), sets.size());
}

// Every scores() row carries the server's own name/presence --
// the host ego with an identity, a bot (default suit name), and a joiner whose identity arrived,
// then departed (timed out) and is still listed, grey (present == false), under its real name.
TEST(GameHostTest, StatsCarryServerOwnedNamesAndPresenceForHostBotAndDepartedJoiner) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {
        makeAgent(0.0, 5000.0, k_ego_agent_id),
        makeAgent(2000.0, 5000.0, k_ego_agent_id + 1, suit::SuitType::k_heavy)};  // a bot
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.setLocalIdentity(AgentIdentity{.name = "hosty", .body_color = {10, 20, 30, 255}});

    std::uint64_t const joiner_id = handshake(host, link);
    ASSERT_NE(joiner_id, k_unspawned_agent_id);
    link.client().send(
        encodePlayerInfo(AgentIdentity{.name = "joiny", .body_color = {200, 100, 50, 255}}));
    for (int t = 0; t < 5; ++t) {
        link.advance();
        host.poll();
        host.tick();
        (void)link.client().receive();
    }

    // Silence past the 5s timeout: the joiner's body is gone but its row must stay, departed.
    for (int t = 0; t < k_client_timeout_ticks + 10; ++t) {
        link.advance();
        host.poll();
        host.tick();
        (void)link.client().receive();
    }
    ASSERT_FALSE(hasAgent(host.state(), joiner_id));

    bool found_host = false;
    bool found_bot = false;
    bool found_departed_joiner = false;
    for (ScoreEntryData const& e : host.scores()) {
        if (e.agent_id == k_ego_agent_id) {
            EXPECT_EQ(e.name, "hosty");
            EXPECT_TRUE(e.present);
            found_host = true;
        } else if (e.agent_id == k_ego_agent_id + 1) {
            EXPECT_EQ(e.name, std::string(botDisplayName(suit::SuitType::k_heavy)));
            EXPECT_TRUE(e.present);
            found_bot = true;
        } else if (e.agent_id == joiner_id) {
            EXPECT_EQ(e.name, "joiny");
            EXPECT_FALSE(e.present);
            found_departed_joiner = true;
        }
    }
    EXPECT_TRUE(found_host);
    EXPECT_TRUE(found_bot);
    EXPECT_TRUE(found_departed_joiner);
}

// scores()'s own doc promises the name is truncated to
// k_max_player_name_bytes, byte-wise -- exercised through a local identity, since a
// k_player_info-sourced name is already sanitised to the limit before it ever reaches
// GameServer::setAgentName.
TEST(GameHostTest, ScoresTruncatesAnOverLongLocalIdentityNameToTheWireLimit) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    std::string const long_name(k_max_player_name_bytes + 20, 'z');
    host.setLocalIdentity(AgentIdentity{.name = long_name, .body_color = {10, 20, 30, 255}});
    host.tick();

    bool found_host = false;
    for (ScoreEntryData const& e : host.scores()) {
        if (e.agent_id != k_ego_agent_id) continue;
        found_host = true;
        EXPECT_LE(e.name.size(), k_max_player_name_bytes);
        EXPECT_EQ(e.name, long_name.substr(0, e.name.size()));
    }
    EXPECT_TRUE(found_host);
}

// scores()'s own doc states the pre-tick gap
// explicitly -- a pre-composed agent (the host's own ego here) has NO row until the first
// tick() runs, even though GameServer::nameOf/isPresent are already meaningful for it from
// construction (see GameServer's own pre-composed-world constructor doc).
TEST(GameHostTest, ScoresHasNoRowForAPreComposedAgentBeforeTheFirstTick) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);

    bool found_before = false;
    for (ScoreEntryData const& e : host.scores()) {
        if (e.agent_id == k_ego_agent_id) found_before = true;
    }
    EXPECT_FALSE(found_before) << "no row for a pre-composed agent before the first tick()";

    host.tick();
    bool found_after = false;
    for (ScoreEntryData const& e : host.scores()) {
        if (e.agent_id == k_ego_agent_id) found_after = true;
    }
    EXPECT_TRUE(found_after) << "the row must appear once the first tick() has run";
}

// The listen host's own ego keeps a present row through
// spectating and a team change (scores()'s own doc).
TEST(GameHostTest, EgoRowStaysPresentThroughSpectatingAndATeamChange) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.setModeRules(rulesFor(ModeKind::k_tdm));
    ASSERT_TRUE(host.requestLocalTeam(1));
    host.tick();

    auto const ego_rows = [&](bool& present) {
        int rows = 0;
        for (ScoreEntryData const& e : host.scores()) {
            if (e.agent_id != k_ego_agent_id) continue;
            ++rows;
            present = e.present;
        }
        return rows;
    };

    host.requestLocalSpectate();
    host.tick();
    bool present = false;
    EXPECT_EQ(ego_rows(present), 1);
    EXPECT_TRUE(present) << "spectating must not make the ego's row depart";

    ASSERT_TRUE(host.requestLocalTeam(rulesFor(ModeKind::k_tdm).team_count));
    host.tick();
    present = false;
    EXPECT_EQ(ego_rows(present), 1);
    EXPECT_TRUE(present) << "a team change must not make the ego's row depart";
}

// The session clamp the joiner needs (snapshots omit it): the host announces
// its world's constraint via k_session_info -- an unclamped session broadcasts
// "free heading", a y0-clamped one broadcasts the plane. Reaches the joiner at
// join (Hello) and on the slow re-broadcast.
TEST(GameHostTest, AnnouncesTheSessionClampToJoiners) {
    GameMap const map = makeFlatMap();
    auto const spawn = [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); };

    auto announced_unclamped = [&](MovementConstraint session) -> bool {
        WorldState initial;
        initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
        initial.rules.constraint = session;
        LoopbackLink link;
        GameHost host(map, initial, &link.server(), spawn, 256, 5);
        link.client().send(encodeHello());
        for (int t = 0; t < 20; ++t) {
            link.advance();
            host.poll();
            host.tick();
            for (auto const& [from, dg] : link.client().receive()) {
                if (messageType(dg) == MessageType::k_session_info) {
                    return !decodeSessionInfo(dg).constraint.clamped();
                }
            }
        }
        ADD_FAILURE() << "host never announced the session clamp";
        return false;
    };

    EXPECT_TRUE(announced_unclamped(freeHeading())) << "unclamped session announced as clamped";
    EXPECT_FALSE(announced_unclamped(clampedTo(Slice{}))) << "clamped session announced as free";
}

// The shared respawn countdown (GameConfig::respawn_delay_s) rides the same
// k_session_info announcement as the clamp -- every joiner must see the
// SERVER's value, never fall back to its own config.
TEST(GameHostTest, AnnouncesTheRespawnDelayToJoiners) {
    GameMap const map = makeFlatMap();
    auto const spawn = [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); };

    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(map, initial, &link.server(), spawn, 256, 5);
    host.setRespawnDelay(3.5);
    link.client().send(encodeHello());

    std::optional<double> announced;
    for (int t = 0; t < 20 && !announced; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : link.client().receive()) {
            if (messageType(dg) == MessageType::k_session_info) {
                announced = decodeSessionInfo(dg).respawn_delay_s;
            }
        }
    }
    ASSERT_TRUE(announced.has_value()) << "host never announced session info";
    EXPECT_DOUBLE_EQ(*announced, 3.5);
}

TEST(GameHostTest, AnnouncesTheSpawnReservationDistanceToJoiners) {
    GameMap const map = makeFlatMap();
    auto const spawn = [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); };

    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(map, initial, &link.server(), spawn, 256, 5);
    host.setSpawnReservationDistance(7.5);
    link.client().send(encodeHello());

    std::optional<double> announced;
    for (int t = 0; t < 20 && !announced; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : link.client().receive()) {
            if (messageType(dg) == MessageType::k_session_info) {
                announced = decodeSessionInfo(dg).spawn_reservation_distance_m;
            }
        }
    }
    ASSERT_TRUE(announced.has_value()) << "host never announced session info";
    EXPECT_DOUBLE_EQ(*announced, 7.5);
}

TEST(GameHostTest, AnnouncesTheMapNameToJoiners) {
    GameMap const map = makeFlatMap();
    auto const spawn = [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); };

    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(map, initial, &link.server(), spawn, 256, 5);
    host.configureServerInfo("test", "maps/ubdev_testbed.map.ubd", 8, true);
    link.client().send(encodeHello());

    std::optional<std::string> announced;
    for (int t = 0; t < 20 && !announced; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : link.client().receive()) {
            if (messageType(dg) == MessageType::k_session_info) {
                announced = decodeSessionInfo(dg).map_name;
            }
        }
    }
    ASSERT_TRUE(announced.has_value()) << "host never announced session info";
    EXPECT_EQ(*announced, "maps/ubdev_testbed.map.ubd");
}

// The slice-view flag rides every k_session_info the host sends --
// at join, on the re-broadcast cadence and with a map change.
namespace {

// One re-broadcast window: every convergent type goes out at least once in any window this long.
constexpr int k_rebroadcast_window = static_cast<int>(k_roster_rebroadcast_ticks);

// Every k_session_info the joiner received while running `ticks` host ticks, decoded.
std::vector<SessionInfoData> collectSessionInfos(GameHost& host, LoopbackLink& link, int ticks) {
    std::vector<SessionInfoData> out;
    for (int t = 0; t < ticks; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : link.client().receive()) {
            if (messageType(dg) == MessageType::k_session_info) {
                out.push_back(decodeSessionInfo(dg));
            }
        }
    }
    return out;
}

}  // namespace

// Smoke test: a no-slice host joined over the wire announces an unclamped session that
// forbids the slice view, at join and on every cadence re-broadcast.
TEST(GameHostTest, AnnouncesSliceViewForbiddenAtJoinAndOnCadence) {
    GameMap const map = makeFlatMap();
    auto const spawn = [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); };
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    initial.rules.constraint = freeHeading();
    LoopbackLink link;
    GameHost host(map, initial, &link.server(), spawn, 256, 5);
    host.setSliceViewAllowed(false);
    link.client().send(encodeHello());

    std::vector<SessionInfoData> const infos =
        collectSessionInfos(host, link, 2 * k_rebroadcast_window);
    ASSERT_GE(infos.size(), 2u) << "expected the join announcement and a cadence re-broadcast";
    for (SessionInfoData const& info : infos) {
        EXPECT_FALSE(info.slice_view_allowed);
        EXPECT_FALSE(info.constraint.clamped());
    }
}

TEST(GameHostTest, SetSliceViewAllowedTakesEffectFromTheNextSessionInfo) {
    GameMap const map = makeFlatMap();
    auto const spawn = [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); };
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    initial.rules.constraint = freeHeading();
    LoopbackLink link;
    GameHost host(map, initial, &link.server(), spawn, 256, 5);
    link.client().send(encodeHello());
    std::vector<SessionInfoData> const before = collectSessionInfos(host, link, 20);
    ASSERT_FALSE(before.empty()) << "host never announced session info";
    for (SessionInfoData const& info : before) EXPECT_TRUE(info.slice_view_allowed);

    host.setSliceViewAllowed(false);
    std::vector<SessionInfoData> const after =
        collectSessionInfos(host, link, k_rebroadcast_window);
    ASSERT_FALSE(after.empty()) << "host never re-broadcast session info";
    for (SessionInfoData const& info : after) EXPECT_FALSE(info.slice_view_allowed);
}

TEST(GameHostTest, ClampedSessionAnnouncesSliceViewAllowedUntilUnclamped) {
    GameMap const map = makeFlatMap();
    auto const spawn = [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); };
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    initial.rules.constraint = clampedTo(Slice{});
    LoopbackLink link;
    GameHost host(map, initial, &link.server(), spawn, 256, 5);
    host.setSliceViewAllowed(false);
    link.client().send(encodeHello());

    std::vector<SessionInfoData> const clamped =
        collectSessionInfos(host, link, 2 * k_rebroadcast_window);
    ASSERT_GE(clamped.size(), 2u) << "expected the join announcement and a cadence re-broadcast";
    for (SessionInfoData const& info : clamped) {
        EXPECT_TRUE(info.constraint.clamped());
        EXPECT_TRUE(info.slice_view_allowed)
            << "a clamped session must always allow the slice view";
    }

    host.setConstraint(freeHeading());
    std::vector<SessionInfoData> const unclamped =
        collectSessionInfos(host, link, k_rebroadcast_window);
    ASSERT_FALSE(unclamped.empty()) << "host never re-broadcast session info";
    for (SessionInfoData const& info : unclamped) {
        EXPECT_FALSE(info.constraint.clamped());
        EXPECT_FALSE(info.slice_view_allowed) << "unclamping must restore the set value";
    }
}

TEST(GameHostTest, MapChangeSessionInfoCarriesSliceViewForbidden) {
    GameMap const map = makeFlatMap();
    auto const spawn = [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); };
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    initial.rules.constraint = freeHeading();
    LoopbackLink link;
    GameHost host(map, initial, &link.server(), spawn, 256, 5);
    host.setSliceViewAllowed(false);
    link.client().send(encodeHello());
    ASSERT_FALSE(collectSessionInfos(host, link, 20).empty());

    host.changeMap("ubdev_testbed", makeFlatMap(), initial);
    // Only the map-change announcement is looked at: collect for fewer ticks than any cadence
    // could matter, and require the new map name so the datagram is provably the new one.
    std::vector<SessionInfoData> const infos = collectSessionInfos(host, link, 3);
    bool saw_new_map = false;
    for (SessionInfoData const& info : infos) {
        if (info.map_name == "maps/ubdev_testbed.map.ubd") saw_new_map = true;
        EXPECT_FALSE(info.slice_view_allowed);
    }
    EXPECT_TRUE(saw_new_map) << "no session info for the new map after changeMap";
}

// ---------------------------------------------------------------------------
// k_spawn_request IS the reservation announcement (there is no
// separate marker message) -- reserve_only re-picks without ever
// touching the body, and only a SAME-SIDE reservation within the configured
// distance relocates a later pick.
// ---------------------------------------------------------------------------

// A joiner's second spawn request, reserve_only, updates its reservation/
// marker but must never spawn/move/despawn anyone.
TEST(GameHostTest, ReserveOnlySpawnRequestUpdatesTheMarkerButNotTheBody) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.setSpawnReservationDistance(0.0);  // isolate reserve_only from the relocation search

    std::uint64_t const my_id = handshake(host, link);
    ASSERT_NE(my_id, k_unspawned_agent_id);
    ASSERT_EQ(host.state().agents.size(), 2u);
    PlayerState const body_before = host.state().agents.back();

    link.client().send(encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light),
                                                           9000, -9000, 0, 1000,
                                                           /*reserve_only=*/true}));
    for (int t = 0; t < 20; ++t) {
        link.advance();
        host.poll();
        host.tick();
    }

    EXPECT_EQ(host.state().agents.size(), 2u) << "reserve_only must never spawn/despawn anyone";
    PlayerState const* still_there = nullptr;
    for (PlayerState const& a : host.state().agents) {
        if (a.spawn.agent_id == my_id) still_there = &a;
    }
    ASSERT_NE(still_there, nullptr);
    EXPECT_EQ(toMillimeters(still_there->live.body.position.x),
              toMillimeters(body_before.live.body.position.x))
        << "reserve_only must never move the body";

    bool marker_updated = false;
    for (SpawnMarkerEntryData const& m : host.spawnMarkers()) {
        if (m.agent_id != my_id) continue;
        EXPECT_EQ(m.marker.x_mm, 9000);
        EXPECT_EQ(m.marker.y_mm, -9000);
        marker_updated = true;
    }
    EXPECT_TRUE(marker_updated) << "the reservation must still update";
}

// A same-team reservation at the same point as an earlier one is relocated at
// least the configured distance away; a different-team one at that exact same
// point is left completely unchanged (only same-side reservations block).
TEST(GameHostTest, SameTeamSpawnRequestWithinDistanceRelocatesButOtherTeamDoesNot) {
    GameMap const map = makeFlatMap();  // no zones: only the reservation constrains this
    WorldState initial;                 // no ego -- every reservation here is a joiner's own
    LoopbackLink link;
    Channel& second_link = link.addClient();
    Channel& third_link = link.addClient();
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.setModeRules(rulesFor(ModeKind::k_tdm));  // team_count == 2, no exclusive ladder slots
    constexpr double k_min_mm = 4000.0;            // arbitrary, distinct from any default
    host.setSpawnReservationDistance(k_min_mm / 1000.0);

    ReliableStream stream_a;
    ReliableStream stream_b;
    ReliableStream stream_c;
    std::uint64_t const id_a =
        handshakeWithTeamPick(host, link, link.client(), stream_a, /*team_id=*/1);
    ASSERT_NE(id_a, k_unspawned_agent_id);
    std::uint64_t const id_b =
        handshakeWithTeamPick(host, link, second_link, stream_b, /*team_id=*/1);
    ASSERT_NE(id_b, k_unspawned_agent_id);
    std::uint64_t const id_c =
        handshakeWithTeamPick(host, link, third_link, stream_c, /*team_id=*/2);
    ASSERT_NE(id_c, k_unspawned_agent_id);

    auto const marker_for = [&](std::uint64_t id) -> std::optional<SpawnMarkerData> {
        for (SpawnMarkerEntryData const& m : host.spawnMarkers()) {
            if (m.agent_id == id) return m.marker;
        }
        return std::nullopt;
    };
    // Every joiner here requests the plain (0, 0) handshakeWithTeamPick sends.
    std::optional<SpawnMarkerData> const marker_a = marker_for(id_a);
    ASSERT_TRUE(marker_a.has_value());
    std::optional<SpawnMarkerData> const marker_b = marker_for(id_b);
    ASSERT_TRUE(marker_b.has_value());
    double const dx_ab = static_cast<double>(marker_b->x_mm - marker_a->x_mm);
    double const dy_ab = static_cast<double>(marker_b->y_mm - marker_a->y_mm);
    EXPECT_GE(dx_ab * dx_ab + dy_ab * dy_ab, k_min_mm * k_min_mm)
        << "a same-team reservation at the same point as an earlier one must relocate";

    std::optional<SpawnMarkerData> const marker_c = marker_for(id_c);
    ASSERT_TRUE(marker_c.has_value());
    EXPECT_EQ(marker_c->x_mm, marker_a->x_mm)
        << "a different-team reservation at the same point must never relocate";
    EXPECT_EQ(marker_c->y_mm, marker_a->y_mm);
}

// spawnPromoted rebuilds a promoted entrant's body through the SAME spawn factory an ordinary
// spawn uses (RegistersEveryJoinerOnTheDuelLadder's own scenario: a duel host with an existing
// ego fills its second slot by promoting the first joiner, replaying that joiner's own
// last-requested spawn) -- so a factory that stamps a hold stamps a promoted body's hold too.
TEST(GameHostTest, SpawnPromotedStampsTheHoldTheFactoryGives) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    constexpr NanosecondI64 k_hold = 250'000'000 * ns;
    GameHost host(
        map, initial, &link.server(),
        [k_hold](Loadout const& loadout, double x, double y) {
            PlayerState p = makeAgent(x, y, 0);
            p.spawn.suit_type = loadout.suit;
            p.spawn.loadout.weapons = loadout.weapons;
            p.live.vitals.spawn_hold_remaining_ns = k_hold;
            return p;
        },
        256, 5);
    host.setModeRules(rulesFor(ModeKind::k_duel));  // round-based, two duelist slots

    std::uint64_t const joiner_id = handshake(host, link, nullptr, suit::SuitType::k_medium, 2);
    ASSERT_NE(joiner_id, k_unspawned_agent_id);

    PlayerState const* promoted = nullptr;
    for (PlayerState const& a : host.state().agents) {
        if (a.spawn.agent_id == joiner_id) promoted = &a;
    }
    ASSERT_NE(promoted, nullptr) << "the promoted duelist must get a body from its own host";
    EXPECT_GT(toNanos(promoted->live.vitals.spawn_hold_remaining_ns), 0)
        << "spawnPromoted must rebuild the body through the same spawn factory, hold included";
}

// Smoke test: a joiner picks a team, a loadout, and sends a
// SpawnRequest with a facing direction; the resulting body carries the announced hold (stamped
// here directly by the test's own spawn factory, mirroring what spawnHoldFromDelay/makeSpawnState
// do in the real app) and is immune to the host's own gunfire until the hold reaches zero, at
// which point the exact same fire connects. The mortar's own splash-vs-hold interaction is pinned
// precisely at the physics layer (physics_world_test.cc's held-body explosion case); a fast
// direct-hit round exercises the identical applyDamage gate end to end here, since the mortar's
// own ~2s proximity/impact fuse (physics/projectile.hpp) cannot land within this scenario's
// 50-tick (0.5s) hold window.
TEST(GameHostTest, SpawnFunnelSmokeHeldBodyIgnoresGunfireThenTakesItOnceLive) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(3000.0, 5000.0, k_ego_agent_id)};  // host ego, chaingun-armed
    LoopbackLink link;
    constexpr NanosecondI64 k_hold = 500'000'000 * ns;  // spawnHoldFromDelay(0.5s)
    GameHost host(
        map, initial, &link.server(),
        [k_hold](Loadout const& loadout, double x, double /*y*/) {
            PlayerState p = makeAgent(x, 5000.0, 0);  // same height as the host ego -- a level shot
            p.spawn.suit_type = loadout.suit;
            p.spawn.loadout.weapons = loadout.weapons;
            p.live.vitals.spawn_hold_remaining_ns = k_hold;
            return p;
        },
        256, 5);
    host.setRespawnDelay(0.5);
    host.setModeRules(rulesFor(ModeKind::k_tdm));  // team_count == 2, so "join team 1" is legal

    ReliableStream reliable;
    Channel& client = link.client();
    client.send(encodeHello());
    reliable.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 1}));
    std::int64_t reliable_ticks = 0;
    for (std::vector<std::byte>& dg : reliable.drainOutgoing(++reliable_ticks))
        client.send(std::move(dg));

    SpawnRequestData directed_request{defaultLoadout(suit::SuitType::k_light), 800, 0};
    directed_request.dir_x_milli = 0;
    directed_request.dir_y_milli = 1000;  // "with a direction"

    std::uint64_t my_id = k_unspawned_agent_id;
    for (int t = 0; t < 200 && my_id == k_unspawned_agent_id; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (std::vector<std::byte>& dg : reliable.drainOutgoing(++reliable_ticks))
            client.send(std::move(dg));
        for (auto const& [from, dg] : client.receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id == k_unspawned_agent_id) {
                client.send(encodeSpawnRequest(directed_request));
            } else {
                my_id = id;
            }
        }
    }
    ASSERT_NE(my_id, k_unspawned_agent_id);

    auto const find_agent = [&](std::uint64_t id) -> PlayerState const* {
        for (PlayerState const& a : host.state().agents) {
            if (a.spawn.agent_id == id) return &a;
        }
        return nullptr;
    };
    PlayerState const* const spawned = find_agent(my_id);
    ASSERT_NE(spawned, nullptr) << "no body within the next tick of the spawn request";
    EXPECT_GT(toNanos(spawned->live.vitals.spawn_hold_remaining_ns), 0);
    EXPECT_EQ(toMillimeters(spawned->live.body.position.x), 800)
        << "the body must land at the requested column";
    std::int32_t const armor_at_spawn = spawned->live.vitals.armor;
    std::int32_t const shield_at_spawn = spawned->live.vitals.shield;
    Vec3Point<ExactLength> const position_at_spawn = spawned->live.body.position;

    PlayerInputState fire;
    fire.intents.select_slot =
        static_cast<std::uint8_t>(InventorySlot::k_weapon_2);  // the ego's chaingun
    fire.controls.fire_held = true;
    fire.controls.aim_target = spawned->live.body.position;

    // Fire continuously while the target is still held: nothing changes.
    for (int t = 0; t < 20; ++t) {
        host.setLocalInput(fire);
        link.advance();
        host.poll();
        host.tick();
    }
    PlayerState const* const still_held = find_agent(my_id);
    ASSERT_NE(still_held, nullptr);
    ASSERT_GT(toNanos(still_held->live.vitals.spawn_hold_remaining_ns), 0)
        << "test setup: the hold must still be running for this half of the check to mean anything";
    EXPECT_EQ(still_held->live.vitals.armor, armor_at_spawn);
    EXPECT_EQ(still_held->live.vitals.shield, shield_at_spawn);
    EXPECT_EQ(toMillimeters(still_held->live.body.position.x), toMillimeters(position_at_spawn.x));

    // Keep ticking (and firing) until the hold has run out.
    for (int t = 0; t < 100 && find_agent(my_id) != nullptr &&
                    toNanos(find_agent(my_id)->live.vitals.spawn_hold_remaining_ns) > 0;
         ++t) {
        host.setLocalInput(fire);
        link.advance();
        host.poll();
        host.tick();
    }
    PlayerState const* const released = find_agent(my_id);
    ASSERT_NE(released, nullptr);
    ASSERT_EQ(toNanos(released->live.vitals.spawn_hold_remaining_ns), 0)
        << "test setup: the hold never reached zero";

    // The exact same gunfire now connects.
    for (int t = 0; t < 30; ++t) {
        host.setLocalInput(fire);
        link.advance();
        host.poll();
        host.tick();
    }
    PlayerState const* const damaged = find_agent(my_id);
    ASSERT_NE(damaged, nullptr);
    EXPECT_LT(damaged->live.vitals.armor + damaged->live.vitals.shield,
              armor_at_spawn + shield_at_spawn)
        << "the same gunfire must connect once the hold has ended";

    bool marker_seen = false;
    for (SpawnMarkerEntryData const& m : host.spawnMarkers()) {
        if (m.agent_id != my_id) continue;
        EXPECT_EQ(m.team_id, 1);
        marker_seen = true;
    }
    EXPECT_TRUE(marker_seen) << "the joiner's marker never reached the host's broadcast set";
}

// The joiner's own hits confirm across the wire: a pure client has no per-hit
// damage events, so the host sends it a k_hit_confirm whenever ITS shot damages
// another agent. A round owned by the (future) joiner id overlaps the host ego;
// once the joiner has spawned (claiming that id, WITHOUT a tick that would run
// the round off first), the tick that lands the hit queues a k_hit_confirm to
// the peer -- targeting the ego, and owner grace spares the joiner's own body.
TEST(GameHostTest, ConfirmsAJoinerHitToThePeer) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    PlayerState ego = makeAgent(0.0, 0.0, k_ego_agent_id);
    ego.live.vitals.shield = 0;
    ego.live.vitals.armor = 100;  // survives the hit, so it stays on the field to be hit
    initial.agents = {ego};
    ProjectileState round;  // owned by the first server-assigned id (the joiner)
    round.spawn.owner = 1;
    round.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    round.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 100 * mm};
    round.live.prev_position = round.live.position;
    round.live.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    initial.projectiles = {round};

    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);

    // Spawn the joiner via poll() alone (no tick), so the seeded round is still
    // aloft when the first tick runs it into the ego.
    link.client().send(encodeHello());
    link.advance();
    host.poll();
    link.client().send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
    link.advance();
    host.poll();
    ASSERT_EQ(host.clientIds().size(), 1U);
    ASSERT_EQ(host.clientIds().front(), 1u);
    (void)link.client().receive();  // drain the welcomes

    // The confirm rides the reliable sub-stream, so it arrives inside an
    // bundle the peer's own ReliableStream unwraps.
    ReliableStream peer_stream;
    bool hit_confirm_seen = false;
    for (int t = 0; t < 10 && !hit_confirm_seen; ++t) {
        host.tick();
        link.advance();
        std::vector<std::vector<std::byte>> datagrams;
        for (auto& [from, dg] : link.client().receive()) {
            peer_stream.unwrap(std::move(dg), &datagrams);
        }
        for (std::vector<std::byte> const& dg : datagrams) {
            if (messageType(dg) != MessageType::k_hit_confirm) continue;
            EXPECT_EQ(decodeHitConfirm(dg).target_agent,
                      k_ego_agent_id);  // the target the joiner hit
            hit_confirm_seen = true;
        }
    }
    EXPECT_TRUE(hit_confirm_seen) << "the host never confirmed the joiner's hit to the peer";
}

// The joiner's k_hit_confirm carries the midair the host decided. The ego is the
// target (airborne or standing) and a round owned by the joiner (id 1, spawned far away by poll
// alone) is already in flight toward it; every k_hit_confirm the peer receives is collected.
std::vector<HitConfirmData> joinerConfirms(PlayerState target, ProjectileState round) {
    WorldState initial;
    initial.rules.constraint = freeHeading();
    target.spawn.agent_id = k_ego_agent_id;
    target.live.vitals.shield = 0;
    target.live.vitals.armor = 100'000;
    initial.agents = {target};
    round.spawn.owner = 1;
    initial.projectiles = {round};

    LoopbackLink link;
    GameHost host(
        flatFloor(), initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    link.client().send(encodeHello());
    link.advance();
    host.poll();
    link.client().send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), -7000, 7000}));
    link.advance();
    host.poll();
    EXPECT_EQ(host.clientIds().size(), 1U);
    (void)link.client().receive();

    ReliableStream peer_stream;
    std::vector<HitConfirmData> confirms;
    for (int t = 0; t < 15; ++t) {
        host.tick();
        link.advance();
        std::vector<std::vector<std::byte>> datagrams;
        for (auto& [from, dg] : link.client().receive()) {
            peer_stream.unwrap(std::move(dg), &datagrams);
        }
        for (std::vector<std::byte> const& dg : datagrams) {
            if (messageType(dg) == MessageType::k_hit_confirm) {
                confirms.push_back(decodeHitConfirm(dg));
            }
        }
    }
    return confirms;
}

PlayerState egoAt(double z_mm, bool grounded) {
    PlayerState p = makeAgent(0.0, 0.0, k_ego_agent_id);
    p.live.body.position =
        Vec3Point<ExactLength>{0 * mm, 0 * mm, exactLengthFromMm(std::llround(z_mm))};
    p.live.body.prev_position = p.live.body.position;
    p.live.body.grounded = grounded;
    return p;
}

ProjectileState roundToward(PlayerState const& target, weapon::WeaponType w) {
    double const chest = toMillimetersF64(target.live.body.position.z) +
                         toMillimetersF64(suit::describe(target.spawn.suit_type).height) / 2.0;
    ProjectileState p;
    p.spawn.id = 77;
    p.spawn.weapon = w;
    p.spawn.spawn_timestamp = tickFromNanos(0);
    p.live.position =
        Vec3Point<ExactLength>{-800 * mm, 0 * mm, exactLengthFromMm(std::llround(chest))};
    p.live.prev_position = p.live.position;
    auto const speed = static_cast<std::int64_t>(
        std::llround(weapon::describe(w).launch_speed.numerical_value_in(mm / s)));
    p.live.velocity = Vec3<ExactSpeed>{speed * mm / s, 0 * mm / s, 0 * mm / s};
    return p;
}

TEST(GameHostTest, JoinersMidairHitIsConfirmedAsMidair) {
    PlayerState const target = egoAt(5000.0, false);
    std::vector<HitConfirmData> const confirms =
        joinerConfirms(target, roundToward(target, weapon::WeaponType::k_disc_launcher_m));
    ASSERT_EQ(confirms.size(), 1U);
    EXPECT_EQ(confirms[0], (HitConfirmData{k_ego_agent_id, true}));
}

TEST(GameHostTest, JoinersPlainHitOnAnAirborneTargetIsConfirmedPlain) {
    PlayerState const target = egoAt(5000.0, false);
    std::vector<HitConfirmData> const confirms =
        joinerConfirms(target, roundToward(target, weapon::WeaponType::k_chaingun_m));
    ASSERT_EQ(confirms.size(), 1U);
    EXPECT_EQ(confirms[0], (HitConfirmData{k_ego_agent_id, false}));
}

TEST(GameHostTest, JoinersGroundSplashOnAnAirborneTargetIsConfirmedPlain) {
    PlayerState const target = egoAt(800.0, false);
    weapon::WeaponType const w = weapon::WeaponType::k_disc_launcher_m;
    ProjectileState round = roundToward(target, w);
    double const beside = toMillimetersF64(suit::describe(target.spawn.suit_type).radius) + 600.0;
    round.live.position =
        Vec3Point<ExactLength>{exactLengthFromMm(std::llround(beside)), 0 * mm, 300 * mm};
    round.live.prev_position = round.live.position;
    round.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -round.live.velocity.x};
    std::vector<HitConfirmData> const confirms = joinerConfirms(target, round);
    ASSERT_EQ(confirms.size(), 1U);
    EXPECT_EQ(confirms[0], (HitConfirmData{k_ego_agent_id, false}));
}

// tick()'s per-joiner damage routing: two joiners spawned by poll alone (A at x = 0, B at
// x = 20 m), a round owned by `a_round_owner` (B unless stated; A's own is past its owner grace)
// resting on A and a round owned by the ego resting on B. Every tick, each joiner's own datagrams
// carry exactly the k_hit_confirm and k_damage_taken the contract derives from events() and state()
// for ITS id, after its k_match_event messages, and the record feed carries neither.
struct DamageRoutingSeen {
    bool a_damage_taken = false;
    bool b_hit_confirm = false;
    bool b_damage_taken = false;
    bool a_gone_with_damage = false;
    bool a_hit_confirm = false;
};

DamageRoutingSeen runDamageRouting(std::int32_t a_armor, std::uint64_t a_round_owner = 2) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(-50000.0, 5000.0, k_ego_agent_id)};
    auto const round_on = [](std::uint64_t owner, std::int64_t x_mm) {
        ProjectileState round;
        round.spawn.owner = owner;
        round.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
        round.live.position = Vec3Point<ExactLength>{x_mm * mm, 0 * mm, 100 * mm};
        round.live.prev_position = round.live.position;
        round.live.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
        return round;
    };
    initial.projectiles = {round_on(a_round_owner, 0), round_on(k_ego_agent_id, 20000)};
    if (a_round_owner == 1) {
        initial.projectiles[0].spawn.spawn_timestamp =
            initial.tick - k_owner_collision_grace - k_physics_tick_ns * ns;
    }

    LoopbackLink link;
    Channel& b_link = link.addClient();
    GameHost host(
        map, initial, &link.server(),
        [a_armor](Loadout const&, double x, double y) {
            PlayerState body = makeAgent(x, y, 0);
            if (x < 10000.0) {
                body.live.vitals.shield = 0;
                body.live.vitals.armor = a_armor;
            } else {
                body.live.vitals.shield = 0;
                body.live.vitals.armor = 100;
            }
            return body;
        },
        256, 5);
    host.setRecordFeed(true);

    auto const join = [&](Channel& channel, std::int64_t x_mm) {
        channel.send(encodeHello());
        link.advance();
        host.poll();
        channel.send(
            encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), x_mm, 0}));
        link.advance();
        host.poll();
    };
    join(link.client(), 0);
    join(b_link, 20000);
    auto const body_of = [&](std::uint64_t id) -> PlayerState const* {
        for (PlayerState const& p : host.state().agents) {
            if (p.spawn.agent_id == id) return &p;
        }
        return nullptr;
    };
    PlayerState const* a_body = body_of(1);
    PlayerState const* b_body = body_of(2);
    EXPECT_TRUE(a_body != nullptr && toMillimeters(a_body->live.body.position.x) < 10000.0);
    EXPECT_TRUE(b_body != nullptr && toMillimeters(b_body->live.body.position.x) > 10000.0);

    struct Joiner {
        Channel* channel;
        std::uint64_t id;
        ReliableStream stream;
        std::int64_t now = 0;
    };
    Joiner joiners[2] = {{&link.client(), 1, {}}, {&b_link, 2, {}}};
    for (Joiner& j : joiners) {
        std::vector<std::vector<std::byte>> discard;
        for (auto& [from, dg] : j.channel->receive()) j.stream.unwrap(std::move(dg), &discard);
    }
    (void)host.takeRecordFeed();

    DamageRoutingSeen seen;
    for (int t = 0; t < 10; ++t) {
        host.tick();
        link.advance();
        for (std::vector<std::byte> const& dg : host.takeRecordFeed()) {
            EXPECT_NE(messageType(dg), MessageType::k_hit_confirm) << "tick " << t;
            EXPECT_NE(messageType(dg), MessageType::k_damage_taken) << "tick " << t;
        }
        for (Joiner& j : joiners) {
            std::vector<std::vector<std::byte>> inner;
            for (auto& [from, dg] : j.channel->receive()) {
                EXPECT_NE(messageType(dg), MessageType::k_hit_confirm)
                    << "joiner " << j.id << " tick " << t << ": outside a k_reliable bundle";
                EXPECT_NE(messageType(dg), MessageType::k_damage_taken)
                    << "joiner " << j.id << " tick " << t << ": outside a k_reliable bundle";
                j.stream.unwrap(std::move(dg), &inner);
            }
            for (std::vector<std::byte>& out : j.stream.drainOutgoing(++j.now)) {
                j.channel->send(std::move(out));
            }

            std::optional<HitConfirmData> expected_confirm;
            for (DamageEvent const& d : host.events().damage) {
                if (d.source_owner != j.id || d.target_agent == j.id || d.amount <= 0) continue;
                if (!expected_confirm || (d.midair && !expected_confirm->midair)) {
                    expected_confirm = HitConfirmData{d.target_agent, d.midair};
                }
            }
            PlayerState const* body = body_of(j.id);
            bool const died = std::ranges::any_of(
                host.events().deaths, [&](DeathEvent const& d) { return d.victim == j.id; });
            std::int32_t const pool =
                body == nullptr || died ? 0 : body->live.vitals.shield + body->live.vitals.armor;
            std::optional<DamageTakenData> const expected_taken =
                damageTakenBy(host.events(), j.id, pool);

            std::vector<HitConfirmData> confirms;
            std::vector<DamageTakenData> taken;
            std::ptrdiff_t last_match = -1;
            std::ptrdiff_t first_confirm = -1;
            std::ptrdiff_t first_taken = -1;
            for (std::size_t i = 0; i < inner.size(); ++i) {
                auto const at = static_cast<std::ptrdiff_t>(i);
                MessageType const type = messageType(inner[i]);
                if (type == MessageType::k_match_event) last_match = at;
                if (type == MessageType::k_hit_confirm) {
                    confirms.push_back(decodeHitConfirm(inner[i]));
                    if (first_confirm < 0) first_confirm = at;
                }
                if (type == MessageType::k_damage_taken) {
                    taken.push_back(decodeDamageTaken(inner[i]));
                    if (first_taken < 0) first_taken = at;
                }
            }
            EXPECT_EQ(confirms.size(), expected_confirm ? 1u : 0u)
                << "joiner " << j.id << " tick " << t;
            if (expected_confirm && !confirms.empty()) {
                EXPECT_EQ(confirms.front(), *expected_confirm);
            }
            EXPECT_EQ(taken.size(), expected_taken ? 1u : 0u) << "joiner " << j.id << " tick " << t;
            if (expected_taken && !taken.empty()) EXPECT_EQ(taken.front(), *expected_taken);
            if (first_confirm >= 0) EXPECT_LT(last_match, first_confirm);
            if (first_taken >= 0) EXPECT_LT(last_match, first_taken);
            if (first_confirm >= 0 && first_taken >= 0) EXPECT_LT(first_confirm, first_taken);

            if (j.id == 1 && !confirms.empty()) seen.a_hit_confirm = true;
            if (j.id == 1 && expected_taken) {
                seen.a_damage_taken = true;
                if (died && !taken.empty()) {
                    EXPECT_EQ(taken.front().pool_after, 0);
                    seen.a_gone_with_damage = true;
                }
            }
            if (j.id == 2 && expected_confirm) {
                EXPECT_EQ(expected_confirm->target_agent, 1u) << "B's round rests on A";
                seen.b_hit_confirm = true;
            }
            if (j.id == 2 && expected_taken) seen.b_damage_taken = true;
        }
    }
    return seen;
}

TEST(GameHostTest, HitConfirmAndDamageTakenGoToTheRightJoinerOnlyAndNeverToTheRecordFeed) {
    DamageRoutingSeen const seen = runDamageRouting(100);
    EXPECT_TRUE(seen.a_damage_taken) << "A was never hurt; the test is vacuous";
    EXPECT_TRUE(seen.b_hit_confirm) << "B never hit A; the test is vacuous";
    EXPECT_TRUE(seen.b_damage_taken) << "the ego never hit B; the test is vacuous";
}

TEST(GameHostTest, AJoinerHurtOnlyByItsOwnRoundGetsDamageTakenButNoHitConfirm) {
    DamageRoutingSeen const seen = runDamageRouting(100, 1);
    EXPECT_TRUE(seen.a_damage_taken) << "A's own round never hurt it; the test is vacuous";
    EXPECT_FALSE(seen.a_hit_confirm);
    EXPECT_FALSE(seen.b_hit_confirm);
}

TEST(GameHostTest, DamageTakenByAJoinerWhoseAgentIsGoneCarriesAnEmptyPool) {
    DamageRoutingSeen const seen = runDamageRouting(1);
    EXPECT_TRUE(seen.a_damage_taken) << "A was never hurt; the test is vacuous";
    EXPECT_TRUE(seen.a_gone_with_damage) << "A's killing hit left its agent in state()";
}

// The joiner's team pick travels reliably and comes back on the snapshot as
// AgentSpawn::team_id; a team the mode has not got is rejected and leaves the
// joiner where it was.
TEST(GameHostTest, AppliesAJoinersTeamRequestAndRejectsAnOutOfRangeTeam) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    // tdm, not duel: team_count is 2 either way, but duel's round-based ladder
    // would move the joiner into the spectator queue -- tested in its own right
    // in game_server_test.cc, and beside the point here.
    host.setModeRules(rulesFor(ModeKind::k_tdm));  // team_count == 2

    // One stream for the whole test: a fresh one would restart the sequence and
    // the host would drop the later requests as already-delivered duplicates.
    ReliableStream peer_stream;
    std::int64_t peer_now_ticks = 1;
    std::uint64_t const my_id =
        handshake(host, link, nullptr, suit::SuitType::k_light, 2, &peer_stream);
    ASSERT_NE(my_id, k_unspawned_agent_id);

    auto const send_reliable = [&](std::vector<std::byte> const& inner) {
        peer_stream.send(inner);
        for (std::vector<std::byte>& dg : peer_stream.drainOutgoing(++peer_now_ticks)) {
            link.client().send(std::move(dg));
        }
        link.advance();
        host.poll();
        host.tick();
    };
    // The joiner's team as its BODY carries it, or nullopt when it has none.
    auto const joiner_body = [&]() -> std::optional<std::uint8_t> {
        for (PlayerState const& a : host.state().agents) {
            if (a.spawn.agent_id == my_id) return a.spawn.team_id;
        }
        return std::nullopt;
    };

    ASSERT_TRUE(joiner_body());
    EXPECT_EQ(*joiner_body(), 2);

    send_reliable(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, k_max_teams}));
    ASSERT_TRUE(joiner_body());
    EXPECT_EQ(*joiner_body(), 2) << "a team past the mode's team_count must be rejected";

    // Spectating is a separate request, never a numbered team -- and it takes
    // the joiner's BODY out of the world entirely.
    send_reliable(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_spectate, 0}));
    EXPECT_FALSE(joiner_body());
    for (ScoreEntryData const& e : host.scores()) {
        if (e.agent_id == my_id) EXPECT_EQ(e.team_id, k_spectator_team);
    }

    // A spawn request while spectating must not resurrect it.
    link.client().send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 1000, 0}));
    link.advance();
    host.poll();
    host.tick();
    EXPECT_FALSE(joiner_body()) << "a spectator is never spawned";

    // Picking a real team makes it spawnable again -- the next spawn lands, once the team
    // request limit has earned a token and the spawn request limit has passed.
    for (std::int64_t t = 0; t < k_team_request_refill_ns / k_physics_tick_ns; ++t) {
        link.advance();
        host.poll();
        host.tick();
    }
    send_reliable(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 1}));
    link.client().send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 1000, 0}));
    link.advance();
    host.poll();
    host.tick();
    ASSERT_TRUE(joiner_body());
    EXPECT_EQ(*joiner_body(), 1);
}

// The join funnel picks a team BEFORE the spawn point, so the pick reaches the
// host while the joiner still has no agent id. The host holds it and applies it
// at addAgent -- and that team, not 0, is what places the first spawn.
TEST(GameHostTest, HoldsATeamPickMadeBeforeTheJoinersFirstSpawn) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.setModeRules(rulesFor(ModeKind::k_tdm));  // team_count == 2

    ReliableStream peer_stream;
    std::int64_t peer_now_ticks = 0;
    auto const pump = [&] {
        for (std::vector<std::byte>& dg : peer_stream.drainOutgoing(++peer_now_ticks)) {
            link.client().send(std::move(dg));
        }
        link.advance();
        host.poll();
        host.tick();
        link.advance();
    };

    link.client().send(encodeHello());
    for (int t = 0; t < 20; ++t) pump();
    // The funnel's order: team first, spawn second.
    peer_stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 2}));
    for (int t = 0; t < 20; ++t) pump();
    EXPECT_EQ(host.state().agents.size(), 1u) << "a team pick alone must not spawn anyone";

    link.client().send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
    for (int t = 0; t < 20; ++t) pump();
    ASSERT_EQ(host.state().agents.size(), 2u);
    PlayerState const& joiner = host.state().agents.back();
    EXPECT_NE(joiner.spawn.agent_id, k_ego_agent_id);
    EXPECT_EQ(joiner.spawn.team_id, 2) << "the held pick reached the first body";
}

// --- Loadout validation -------
// GameHost::SpawnFactory's own doc contract: "The loadout handed here has
// already passed validateLoadout (or is sanitizeLoadout's repair of one that
// didn't)."

// Like handshakeOn, but sends an explicit (caller-supplied) loadout on the
// SpawnRequest instead of always defaultLoadout -- so the invalid/valid
// loadout tests below can drive exactly the loadout under test through a
// real k_spawn_request over the loopback link.
std::uint64_t handshakeWithLoadout(GameHost& host, LoopbackLink& link, Loadout const& loadout) {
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
                client.send(encodeSpawnRequest(SpawnRequestData{loadout, 0, 0}));
            } else {
                my_id = id;
            }
        }
    }
    return my_id;
}

// A GameHost spawn factory that carries the loadout it was handed straight
// onto the spawned PlayerState -- what every test below needs to observe
// which loadout actually reached it.
GameHost::SpawnFactory loadoutCopyingSpawnFactory() {
    return [](Loadout const& loadout, double x, double y) {
        PlayerState p = makeAgent(x, y, 0);
        p.spawn.suit_type = loadout.suit;
        p.spawn.loadout.weapons = loadout.weapons;
        return p;
    };
}

TEST(GameHostTest, InvalidLoadoutSpawnsSanitizedInstead) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(map, initial, &link.server(), loadoutCopyingSpawnFactory(), 256, 5);

    // Light does not have a large slot at all, so a mortar (large-only) anywhere in a light
    // loadout is invalid -- but the sidearm/small picks here are otherwise legal AND deliberately
    // NOT the suit's own default (defaultLoadout(light) carries pistol/disc_launcher_s), so this
    // observes sanitizeLoadout's repair-in-place (keep every slot that already fits, clear only
    // the ones that don't) rather than a blanket fallback to the suit's default loadout.
    Loadout invalid;
    invalid.suit = suit::SuitType::k_light;
    invalid.weapons = {weapon::WeaponType::k_sword,      weapon::WeaponType::k_shotgun,
                       weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_none,
                       weapon::WeaponType::k_mortar,     weapon::WeaponType::k_none};
    ASSERT_FALSE(validateLoadout(invalid));
    Loadout const expected = sanitizeLoadout(invalid);
    ASSERT_TRUE(validateLoadout(expected));
    ASSERT_NE(expected.weapons, defaultLoadout(suit::SuitType::k_light).weapons)
        << "test setup: pick a sidearm/small that differ from the suit's default";

    std::uint64_t const my_id = handshakeWithLoadout(host, link, invalid);
    ASSERT_NE(my_id, k_unspawned_agent_id);

    bool checked = false;
    for (PlayerState const& a : host.state().agents) {
        if (a.spawn.agent_id != my_id) continue;
        EXPECT_EQ(a.spawn.suit_type, suit::SuitType::k_light);
        EXPECT_EQ(a.spawn.loadout.weapons, expected.weapons)
            << "shotgun/chaingun_s (both legal) should survive; only the mortar-in-a-slot-light-"
               "lacks should be cleared";
        checked = true;
    }
    EXPECT_TRUE(checked) << "the joiner never got a body to check";
}

TEST(GameHostTest, ValidCustomLoadoutSpawnsExactlyWhatWasRequested) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(map, initial, &link.server(), loadoutCopyingSpawnFactory(), 256, 5);

    Loadout custom;
    custom.suit = suit::SuitType::k_medium;
    custom.weapons = {weapon::WeaponType::k_sword,      weapon::WeaponType::k_thumper,
                      weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_grenade_launcher_m,
                      weapon::WeaponType::k_none,       weapon::WeaponType::k_none};
    ASSERT_TRUE(validateLoadout(custom));

    std::uint64_t const my_id = handshakeWithLoadout(host, link, custom);
    ASSERT_NE(my_id, k_unspawned_agent_id);

    bool checked = false;
    for (PlayerState const& a : host.state().agents) {
        if (a.spawn.agent_id != my_id) continue;
        EXPECT_EQ(a.spawn.suit_type, suit::SuitType::k_medium);
        EXPECT_EQ(a.spawn.loadout.weapons, custom.weapons);
        checked = true;
    }
    EXPECT_TRUE(checked) << "the joiner never got a body to check";
}

// --- Auto-join -------------------------------------------------------

// Auto-join's core promise, and its smoke test (host on tdm with
// one human on team 1; a second client connects, auto-joins, spawns, and the
// host's own state shows it on team 2): an id-less joiner's k_auto_team is
// resolved immediately -- reserved into `pending_team` before it even has an
// agent id -- and answered with exactly one k_team_assigned, matching the
// team its first spawn actually lands on.
TEST(GameHostTest, AutoJoinResolvesImmediatelyForAnIdLessJoinerAndAnswersOnce) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.setModeRules(rulesFor(ModeKind::k_tdm));  // team_count == 2
    ASSERT_TRUE(host.requestLocalTeam(1));         // someone is already on team 1

    ReliableStream reliable;
    std::vector<std::uint8_t> assigned;
    std::uint64_t const my_id =
        handshakeWithAutoTeam(host, link, link.client(), reliable, &assigned);
    ASSERT_NE(my_id, k_unspawned_agent_id);

    ASSERT_EQ(assigned.size(), 1u) << "exactly one answer, for the one request";
    EXPECT_EQ(assigned.front(), 2);
    ASSERT_TRUE(hasAgent(host.state(), my_id));
    for (PlayerState const& a : host.state().agents) {
        if (a.spawn.agent_id == my_id)
            EXPECT_EQ(a.spawn.team_id, 2) << "the first spawn landed on team 2";
    }
}

// Two id-less joiners auto-request back to back, before either has an agent
// id: the second must not see the first's still-pending pick as an empty
// team. They land on different teams, and once both actually spawn the real
// populations match the reservation.
TEST(GameHostTest, TwoIdLessAutoRequestsReserveDistinctTeamsBackToBack) {
    GameMap const map = makeFlatMap();
    LoopbackLink link;
    Channel& second_link = link.addClient();
    GameHost host(
        map, WorldState{}, &link.server(),  // no ego: a dedicated-server shape
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.setModeRules(rulesFor(ModeKind::k_tdm));  // team_count == 2

    ReliableStream stream_a;
    ReliableStream stream_b;
    std::int64_t ticks_a = 0;
    std::int64_t ticks_b = 0;
    std::vector<std::uint8_t> assigned_a;
    std::vector<std::uint8_t> assigned_b;

    link.client().send(encodeHello());
    second_link.send(encodeHello());
    stream_a.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_auto_team, 0}));
    stream_b.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_auto_team, 0}));

    auto const pump = [&] {
        for (std::vector<std::byte>& dg : stream_a.drainOutgoing(++ticks_a))
            link.client().send(std::move(dg));
        for (std::vector<std::byte>& dg : stream_b.drainOutgoing(++ticks_b))
            second_link.send(std::move(dg));
        link.advance();
        host.poll();
        host.tick();
        link.advance();
        std::vector<std::vector<std::byte>> inner_a;
        std::vector<std::vector<std::byte>> inner_b;
        for (auto& [from, dg] : link.client().receive()) stream_a.unwrap(std::move(dg), &inner_a);
        for (auto& [from, dg] : second_link.receive()) stream_b.unwrap(std::move(dg), &inner_b);
        for (std::vector<std::byte> const& dg : inner_a) {
            if (messageType(dg) == MessageType::k_team_assigned)
                assigned_a.push_back(decodeTeamAssigned(dg).team_id);
        }
        for (std::vector<std::byte> const& dg : inner_b) {
            if (messageType(dg) == MessageType::k_team_assigned)
                assigned_b.push_back(decodeTeamAssigned(dg).team_id);
        }
    };
    for (int t = 0; t < 20 && (assigned_a.empty() || assigned_b.empty()); ++t) pump();

    ASSERT_EQ(assigned_a.size(), 1u);
    ASSERT_EQ(assigned_b.size(), 1u);
    EXPECT_NE(assigned_a.front(), assigned_b.front()) << "the pending reservation kept them apart";
    EXPECT_EQ(assigned_a.front() + assigned_b.front(), 1 + 2) << "teams 1 and 2, in some order";

    // Let both actually spawn: the real body population must match what the
    // reservation promised.
    link.client().send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
    second_link.send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 2000, 0}));
    for (int t = 0; t < 20; ++t) pump();

    ASSERT_EQ(host.state().agents.size(), 2u);
    int population_1 = 0;
    int population_2 = 0;
    for (PlayerState const& a : host.state().agents) {
        if (a.spawn.team_id == 1) ++population_1;
        if (a.spawn.team_id == 2) ++population_2;
    }
    EXPECT_EQ(population_1, 1);
    EXPECT_EQ(population_2, 1);
}

// A joiner that already has an id (and a body) can auto-join too, assigned by
// the same GameServer rule and answered exactly like the id-less case above.
TEST(GameHostTest, AJoinerWithAnIdSendingAutoTeamIsAssignedPerTheRuleAndAnswered) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.setModeRules(rulesFor(ModeKind::k_tdm));  // team_count == 2
    ASSERT_TRUE(host.requestLocalTeam(1));         // the ego sits on team 1 alone

    ReliableStream reliable;
    std::uint64_t const my_id = handshakeWithTeamPick(host, link, link.client(), reliable, 1);
    ASSERT_NE(my_id, k_unspawned_agent_id);  // now team 1 has two, team 2 has none

    std::int64_t ticks = 0;
    reliable.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_auto_team, 0}));
    std::vector<std::uint8_t> assigned;
    for (int t = 0; t < 20 && assigned.empty(); ++t) {
        for (std::vector<std::byte>& dg : reliable.drainOutgoing(++ticks))
            link.client().send(std::move(dg));
        link.advance();
        host.poll();
        host.tick();
        link.advance();
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : link.client().receive()) reliable.unwrap(std::move(dg), &inner);
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) == MessageType::k_team_assigned)
                assigned.push_back(decodeTeamAssigned(dg).team_id);
        }
    }
    ASSERT_EQ(assigned.size(), 1u);
    EXPECT_EQ(assigned.front(), 2) << "team 1 already has two, team 2 has none";
    for (PlayerState const& a : host.state().agents) {
        if (a.spawn.agent_id == my_id) EXPECT_EQ(a.spawn.team_id, 2);
    }
}

// The host's own ego auto-joins through the same GameServer rule a remote
// joiner's k_auto_team uses.
TEST(GameHostTest, RequestLocalAutoTeamPicksTheEmptierTeamAndUpdatesLocalTeam) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.setModeRules(rulesFor(ModeKind::k_tdm));

    ReliableStream reliable;
    std::uint64_t const joiner_id = handshakeWithTeamPick(host, link, link.client(), reliable, 1);
    ASSERT_NE(joiner_id, k_unspawned_agent_id);

    EXPECT_EQ(host.requestLocalAutoTeam(), 2) << "team 1 has the joiner, team 2 has nobody";
    EXPECT_EQ(host.localTeam(), 2);
}

// End-to-end team mode: the whole path from server config's rules through
// team assignment, friendly-fire suppression, per-team kill scoring, and the
// k_match_state broadcast -- exercised together.
// Two "clients" pick opposing teams: the host's own local ego (the direct
// GameServer path a listen host uses) and a real joiner over the wire (the
// k_team_request path a remote client uses). Damage is injected the same
// deterministic way as GameServerTest.EventStreamAccumulatesKillDamageAndTop-
// SpeedStats: a static overlapping chaingun round, so this test is about the
// team/scoring/broadcast wiring, not hit-scan geometry (already covered by
// projectile_test.cc/explosion_test.cc).
TEST(GameHostTest, TeamModeSuppressesFriendlyFireScoresPerTeamAndBroadcastsIt) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    PlayerState ego = makeAgent(-5000.0, 0.0, k_ego_agent_id);
    PlayerState ally = makeAgent(0.0, 0.0, 50);  // ego's own team -- the friendly-fire target
    ally.live.vitals.armor = 1;
    ally.live.vitals.shield = 0;
    ally.spawn.team_id = 1;  // picked up by GameServer's ctor scan into its team map
    PlayerState foe = makeAgent(5000.0, 0.0, 60);  // the opposing team -- the lethal target
    foe.live.vitals.armor = 1;
    foe.live.vitals.shield = 0;
    foe.spawn.team_id = 2;
    initial.agents = {ego, ally, foe};
    ProjectileState round_on_ally;
    round_on_ally.spawn.owner = k_ego_agent_id;
    round_on_ally.spawn.owner_team = 1;  // fired as a member of the ego's team below
    round_on_ally.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    round_on_ally.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 100 * mm};
    round_on_ally.live.prev_position = round_on_ally.live.position;
    round_on_ally.live.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    ProjectileState round_on_foe;
    round_on_foe.spawn.owner = k_ego_agent_id;
    round_on_foe.spawn.owner_team = 1;  // fired as a member of the ego's team below
    round_on_foe.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    round_on_foe.live.position = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 100 * mm};
    round_on_foe.live.prev_position = round_on_foe.live.position;
    round_on_foe.live.velocity = Vec3<ExactSpeed>{50'000 * mm / s, 0 * mm / s, 0 * mm / s};
    initial.projectiles = {round_on_ally, round_on_foe};

    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.setModeRules(
        rulesFor(ModeKind::k_control));     // team_count 2, kills scoring, no friendly fire
    ASSERT_TRUE(host.requestLocalTeam(1));  // the ego joins the ally's team

    for (int t = 0; t < 10; ++t) host.tick();

    EXPECT_TRUE(hasAgent(host.state(), 50)) << "same-team hit must be suppressed";
    EXPECT_FALSE(hasAgent(host.state(), 60)) << "opposing-team hit must land and kill";

    // A second real client joins the OPPOSING team over the wire -- the
    // literal "two clients on opposing teams" the mode has to support.
    ReliableStream peer_stream;
    std::int64_t peer_now_ticks = 1;
    std::uint64_t const joiner_id =
        handshake(host, link, nullptr, suit::SuitType::k_light, 2, &peer_stream);
    ASSERT_NE(joiner_id, k_unspawned_agent_id);
    link.advance();
    host.poll();
    host.tick();
    for (ScoreEntryData const& e : host.scores()) {
        if (e.agent_id == joiner_id) EXPECT_EQ(e.team_id, 2);
    }

    // The kill on team 2's `foe` must land in team 1's bucket only, and the
    // broadcast (k_match_state) must carry it plus the mode's own team_count
    // -- not a client's local config guess.
    MatchStateData const state = host.matchState();
    EXPECT_EQ(state.mode, ModeKind::k_control);
    EXPECT_EQ(state.team_count, 2);
    EXPECT_GE(state.team_scores[1], 1);
    EXPECT_EQ(state.team_scores[2], 0);
}

// Smoke test: a tied CTF clock running out is announced on k_match_state as sudden
// death (what a joining client reads), alongside one k_overtime event; /restart clears it.
TEST(GameHostTest, MatchStateAnnouncesSuddenDeathAfterATiedCtfClock) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 0.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    ModeRules rules = rulesFor(ModeKind::k_ctf);
    rules.time_limit_s = 1;
    rules.warmup_s = 0;
    rules.overtime_min = 1;
    host.setModeRules(rules);
    ASSERT_TRUE(host.requestLocalTeam(1));
    host.forceReady(k_ego_agent_id);
    EXPECT_EQ(host.matchState().overtime, OvertimeKind::k_none);

    int overtime_events = 0;
    bool entered = false;
    for (int t = 0; t < 800 && !entered; ++t) {
        host.tick();
        for (MatchEventData const& e : host.matchEvents()) {
            if (e.kind == MatchEventKind::k_overtime) ++overtime_events;
        }
        entered = host.matchState().overtime != OvertimeKind::k_none;
    }
    ASSERT_TRUE(entered);
    EXPECT_EQ(host.matchState().overtime, OvertimeKind::k_sudden_death);
    EXPECT_EQ(host.matchState().phase, MatchPhase::k_live);
    EXPECT_EQ(overtime_events, 1);

    host.setModeRules(rules);
    EXPECT_EQ(host.matchState().overtime, OvertimeKind::k_none);
}

// Anyone can send UDP to the host's port: a garbage datagram must be dropped,
// not unwind the host's thread (messageType/decode throw on malformed input).
TEST(GameHostTest, MalformedDatagramIsIgnored) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);

    link.client().send({std::byte{0xFF}});               // unknown type byte
    link.client().send({});                              // empty datagram
    link.client().send({static_cast<std::byte>(0x02)});  // truncated welcome-typed
    link.advance();
    EXPECT_NO_THROW({
        host.poll();
        host.tick();
    });
}

// The delayed stream runs from the host to a client only: from a peer both types change nothing,
// neither for a stranger nor for a joiner that is playing.
TEST(GameHostTest, DelayedStreamMessagesFromAPeerAreIgnored) {
    auto const world_after = [](bool send_them) {
        WorldState initial;
        initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
        LoopbackLink link;
        GameHost host(
            makeFlatMap(), initial, &link.server(),
            [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
        auto const send = [&] {
            if (send_them) {
                link.client().send(encodeDelayBatch(DelayBatch{.key = true}));
                link.client().send(encodeDelayState(DelayStateData{true, 60, 60}));
            }
            link.advance();
            host.poll();
            host.tick();
        };
        send();
        EXPECT_EQ(host.joinerCount(), 0u) << "a stranger was admitted";
        EXPECT_NE(handshakeOn(host, link, link.client()), k_unspawned_agent_id);
        for (int t = 0; t < 20; ++t) send();
        EXPECT_EQ(host.joinerCount(), 1u);
        return worldSignature(host.state());
    };
    EXPECT_EQ(world_after(true), world_after(false));
}

// End-to-end proof: the GameHost's k_game_events over the joiner's reliable stream deliver
// EVERY fire/explosion/despawn event produced by the sim to a bare client ReliableStream across
// a lossy link. The ground truth is accumulated directly from host.events() each tick; the
// delivered events must match it exactly, whatever the link drops. `completed` stays false when the
// host released the joiner over a message unacked for the whole liveness timeout; what had arrived
// by then must still be the first of the events, in order.
void expectEveryEventDeliveredUnderLoss(std::uint64_t seed, bool* completed) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id),
                      makeAgent(6000.0, 5000.0, 100)};  // a bot to shoot at
    LinkConditions cond;
    cond.latency_ticks = 3;
    cond.jitter_ticks = 2;
    cond.drop_probability = 0.25;
    cond.seed = seed;
    LoopbackLink link(cond);
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const& loadout, double x, double y) {
            PlayerState p = makeAgent(x, y, 0);
            p.spawn.suit_type = loadout.suit;
            p.spawn.loadout.weapons = loadout.weapons;
            return p;
        },
        256, 5);

    ReliableStream client_stream;
    std::int64_t client_ticks = 0;
    std::vector<NetGameEvent> ground_truth;
    std::vector<NetGameEvent> delivered;
    // Every client-bound datagram goes through the client's reliable stream (its acks go back
    // through the lossy link); delivered k_game_events are collected, a Welcome is returned to
    // the caller, everything else (snapshots, roster, stats, ...) is ignored.
    auto const pump_client = [&](std::vector<std::vector<std::byte>>* welcomes) {
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : link.client().receive()) {
            if (dg.empty()) continue;
            client_stream.unwrap(std::move(dg), &inner);
        }
        for (std::vector<std::byte>& dg : inner) {
            if (messageType(dg) == MessageType::k_game_events) {
                std::vector<NetGameEvent> const newly = decodeGameEvents(dg);
                delivered.insert(delivered.end(), newly.begin(), newly.end());
            } else if (messageType(dg) == MessageType::k_welcome && welcomes != nullptr) {
                welcomes->push_back(std::move(dg));
            }
        }
        for (std::vector<std::byte>& out : client_stream.drainOutgoing(++client_ticks)) {
            link.client().send(std::move(out));
        }
    };

    // Handshake + spawn the client so the host starts pushing events. Every step is a plain
    // datagram: Hello, then the spawn request, is said again until its answer arrives.
    std::uint64_t my_id = k_unspawned_agent_id;
    bool admitted = false;
    for (int t = 0; t < 3000 && my_id == k_unspawned_agent_id; ++t) {
        if (t % 30 == 0) {
            link.client().send(admitted ? encodeSpawnRequest(SpawnRequestData{
                                              defaultLoadout(suit::SuitType::k_light), 0, 0})
                                        : encodeHello());
        }
        link.advance();
        host.poll();
        host.tick();
        // Events pushed once the client connected must be in the ground truth.
        if (!host.clientIds().empty()) {
            auto net = toNetEvents(host.events());
            ground_truth.insert(ground_truth.end(), net.begin(), net.end());
        }
        std::vector<std::vector<std::byte>> welcomes;
        pump_client(&welcomes);
        for (std::vector<std::byte> const& dg : welcomes) {
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            admitted = true;
            if (id != k_unspawned_agent_id) my_id = id;
        }
    }
    ASSERT_NE(my_id, k_unspawned_agent_id);

    constexpr int k_ticks = 600;
    std::int64_t const base_ns = toNanos(host.state().tick);

    for (int t = 1; t <= k_ticks; ++t) {
        link.advance();

        pump_client(nullptr);

        // Drive the sim: the host ego fires, the bot wanders.
        PlayerInputState ego_in = egoInput(t);
        ego_in.controls.tick =
            tickFromNanos(base_ns + static_cast<std::int64_t>(t) * k_test_tick_ns);
        link.client().send(encodeInputs({ego_in.controls}));

        host.poll();
        host.setLocalInput(egoInput(t));
        host.tick();

        // Accumulate ground truth from the authoritative events this tick.
        auto net = toNetEvents(host.events());
        ground_truth.insert(ground_truth.end(), net.begin(), net.end());
    }

    // Drain phase: the ego lets go of the trigger, so the events end with the rounds in flight, and
    // the ticks go on until all have arrived. The pings keep the client admitted. The cap only ends
    // a run that lost an event for good.
    host.setLocalInput(PlayerInputState{});
    for (int drain = 0; drain < 5000 && delivered.size() < ground_truth.size(); ++drain) {
        link.client().send(encodePing(drain));
        link.advance();
        pump_client(nullptr);
        host.poll();
        host.tick();
        // Drain ticks may still produce events (projectiles in flight despawn).
        auto drain_net = toNetEvents(host.events());
        ground_truth.insert(ground_truth.end(), drain_net.begin(), drain_net.end());
    }

    // The firing pattern must produce events -- verify setup.
    ASSERT_GT(ground_truth.size(), 0U) << "no events produced (test setup broken)";

    // Exactly once and in seq order: event by event the same as the ground truth, an end sent
    // relative to its launch at the place its delivered fire gives.
    ASSERT_LE(delivered.size(), ground_truth.size()) << "more events than the host produced";
    std::map<std::uint64_t, NetGameEvent> fires;
    for (std::size_t i = 0; i < delivered.size(); ++i) {
        EXPECT_EQ(delivered[i].kind, ground_truth[i].kind) << "kind mismatch at index " << i;
        EXPECT_EQ(delivered[i].owner, ground_truth[i].owner) << "owner mismatch at index " << i;
        EXPECT_EQ(toNanos(delivered[i].tick), toNanos(ground_truth[i].tick))
            << "tick mismatch at index " << i;
        EXPECT_EQ(delivered[i].projectile_id, ground_truth[i].projectile_id)
            << "projectile_id mismatch at index " << i;
        if (delivered[i].kind == NetEventKind::k_fire) {
            fires[delivered[i].projectile_id] = delivered[i];
        }
        if (delivered[i].from_launch && !fires.contains(delivered[i].projectile_id)) continue;
        std::optional<Vec3Point<ExactLength>> const place =
            delivered[i].from_launch ? endPosition(delivered[i], fires[delivered[i].projectile_id])
                                     : delivered[i].position;
        ASSERT_TRUE(place.has_value()) << "no place at index " << i;
        EXPECT_EQ(place->x, ground_truth[i].position.x) << "x mismatch at index " << i;
        EXPECT_EQ(place->y, ground_truth[i].position.y) << "y mismatch at index " << i;
        EXPECT_EQ(place->z, ground_truth[i].position.z) << "z mismatch at index " << i;
    }

    if (host.joinerCount() == 0) return;
    *completed = true;
    ASSERT_EQ(delivered.size(), ground_truth.size()) << "not all events delivered under 25% loss";
}

TEST(GameHostTest, GameHostEmitsReliableEventsUnderLoss) {
    // Several links, so a datagram more or less, which shifts what each of them drops, decides
    // nothing.
    constexpr std::uint64_t k_links = 8;
    for (std::uint64_t seed = 1; seed <= k_links; ++seed) {
        SCOPED_TRACE(seed);
        bool completed = false;
        ASSERT_NO_FATAL_FAILURE(expectEveryEventDeliveredUnderLoss(seed, &completed));
        EXPECT_TRUE(completed) << "the host released the joiner";
    }
}

// The host's wiring into the match ladder: its own ego is an entrant, the
// joiner becomes one the moment it first spawns (landing in the spectators
// until a warmup promotes it), and the bots sharing the world never are. Once
// promoted, the HOST itself spawns the joiner's body (GameHost::spawnPromoted,
// replaying the joiner's own last-requested spawn) -- GameServer's ladder only
// ever reassigns the team, so with warmup_s == 0 the round goes live one tick
// after the promotion, both duelist slots filled.
TEST(GameHostTest, DuelPutsTheHostAndJoinerOnTheLadderButNotTheBots) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id), makeAgent(4000.0, 5000.0, 40),
                      makeAgent(8000.0, 5000.0, 41)};  // ego + two bots
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const& loadout, double x, double y) { return makeAgent(x, y, 0, loadout.suit); },
        256, 5);
    ModeRules rules = rulesFor(ModeKind::k_duel);
    rules.warmup_s = 0;
    host.setModeRules(rules);

    std::uint64_t const my_id = handshake(host, link, nullptr, suit::SuitType::k_medium, 2);
    ASSERT_NE(my_id, k_unspawned_agent_id);

    // The joiner's first spawn puts it on the ladder; the SAME tick promotes
    // it into the free duelist slot and the host replays its spawn request,
    // so it already has a body by the time handshake() returns.
    EXPECT_EQ(host.localTeam(), 1) << "the host's ego took the first duelist slot";
    EXPECT_TRUE(hasAgent(host.state(), my_id))
        << "a promoted duelist must get a body from its own host, not stay a bare id";
    // The bots kept their bodies and were never promoted or demoted.
    EXPECT_TRUE(hasAgent(host.state(), 40));
    EXPECT_TRUE(hasAgent(host.state(), 41));

    // Both duelist slots now hold a body, so once forced ready the warmup (0s) runs its ready
    // countdown into a live round.
    host.forceReady(my_id);
    for (int t = 0; t < 400 && host.match().phase != MatchPhase::k_live; ++t) {
        link.advance();
        host.poll();
        host.tick();
    }
    EXPECT_EQ(host.match().phase, MatchPhase::k_live) << "both duelist slots are filled";
}

// Chat across the wire: the joiner's line reaches the host's ego and comes back
// to the joiner, and the SERVER's scope decision holds -- a team line from the
// host never reaches a joiner on another team, while an all line does (and
// reaches a spectating joiner too).
TEST(GameHostTest, RoutesChatByScopeAcrossTheWire) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    // tdm, not duel: team_count is 2 either way, but duel's round-based ladder
    // would move the joiner into the spectator queue -- tested in its own right
    // in game_server_test.cc, and beside the point here.
    host.setModeRules(rulesFor(ModeKind::k_tdm));  // team_count == 2

    // One stream for the whole test, like the team-request test above -- from the Hello on, as a
    // real client's.
    ReliableStream peer_stream;
    std::uint64_t const my_id = handshake(host, link, &peer_stream, suit::SuitType::k_light, 1);
    ASSERT_NE(my_id, k_unspawned_agent_id);

    std::int64_t peer_now_ticks = 0;
    std::vector<ChatLine> peer_lines;
    auto const pump = [&] {
        for (std::vector<std::byte>& dg : peer_stream.drainOutgoing(++peer_now_ticks)) {
            link.client().send(std::move(dg));
        }
        link.advance();
        host.poll();
        host.tick();
        link.advance();
        std::vector<std::vector<std::byte>> datagrams;
        for (auto& [from, dg] : link.client().receive()) {
            peer_stream.unwrap(std::move(dg), &datagrams);
        }
        for (std::vector<std::byte> const& dg : datagrams) {
            if (messageType(dg) == MessageType::k_chat_line) {
                peer_lines.push_back(decodeChatLine(dg));
            }
        }
    };
    auto const peer_says = [&](ChatScope scope, std::string const& text) {
        peer_stream.send(encodeChat(ChatMessage{scope, text}));
        for (int i = 0; i < 4; ++i) pump();
    };
    auto const host_says = [&](ChatScope scope, std::string const& text) {
        host.postLocalChat(scope, text);
        for (int i = 0; i < 4; ++i) pump();
    };
    auto const peer_heard = [&](std::string const& text) {
        return std::any_of(peer_lines.begin(), peer_lines.end(),
                           [&](ChatLine const& l) { return l.text == text; });
    };

    ASSERT_TRUE(host.requestLocalTeam(1));
    peer_stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 2}));
    for (int i = 0; i < 4; ++i) pump();

    peer_says(ChatScope::k_all, "hello from the joiner");
    EXPECT_TRUE(peer_heard("hello from the joiner")) << "an all line comes back to its author";
    std::vector<ChatLine> const host_heard = host.takeLocalChat();
    ASSERT_EQ(host_heard.size(), 1u);
    EXPECT_EQ(host_heard[0].from_agent, my_id);
    EXPECT_EQ(host_heard[0].text, "hello from the joiner");

    host_says(ChatScope::k_team, "team only");
    EXPECT_FALSE(peer_heard("team only")) << "team chat must never cross teams";
    host_says(ChatScope::k_all, "everyone hears this");
    EXPECT_TRUE(peer_heard("everyone hears this"));

    // A spectating joiner sees all-chat AND every team's chat -- the
    // deliberate asymmetry (GameServer::chatVisibleTo): a spectator is a
    // permitted recipient of every team scope, unlike a player who is gated
    // to its own.
    peer_stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_spectate, 0}));
    for (int i = 0; i < 4; ++i) pump();
    host_says(ChatScope::k_team, "now visible to the spectator");
    host_says(ChatScope::k_all, "a spectator hears this");
    EXPECT_TRUE(peer_heard("now visible to the spectator"))
        << "a spectator reads every team's chat";
    EXPECT_TRUE(peer_heard("a spectator hears this")) << "a spectator must see all-chat";
}

// The join backlog: a client that connects mid-conversation receives the recent
// all-lines the host kept at Hello, so it is not talking into a void, and the team
// lines its team may see once its id is minted (here it shares the host's team).
TEST(GameHostTest, SendsTheRecentChatRingToAJoiner) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);

    // Said before anyone joined; the team line stays private to the host.
    host.postLocalChat(ChatScope::k_all, "anybody out there");
    host.postLocalChat(ChatScope::k_all, "still waiting");
    host.postLocalChat(ChatScope::k_team, "for the host's team");
    (void)host.takeLocalChat();

    std::uint64_t const my_id = handshake(host, link);
    ASSERT_NE(my_id, k_unspawned_agent_id);

    ReliableStream peer_stream;
    std::vector<std::string> heard;
    for (int t = 0; t < 20; ++t) {
        host.tick();
        link.advance();
        std::vector<std::vector<std::byte>> datagrams;
        for (auto& [from, dg] : link.client().receive()) {
            peer_stream.unwrap(std::move(dg), &datagrams);
        }
        for (std::vector<std::byte> const& dg : datagrams) {
            if (messageType(dg) == MessageType::k_chat_line) {
                heard.push_back(decodeChatLine(dg).text);
            }
        }
    }
    ASSERT_EQ(heard.size(), 3u) << "all-scope lines once, then the visible team line";
    EXPECT_EQ(heard[0], "anybody out there");  // oldest first
    EXPECT_EQ(heard[1], "still waiting");
    EXPECT_EQ(heard[2], "for the host's team");
}

// --- Multi-joiner: N clients on one host ---------------------------------
//
// The reported defect was two clients SHARING one slot (same agent id, half the
// updates each). These drive real, separate endpoints through the whole
// protocol and assert every per-client thing stays per client.

// One test-side client: its endpoint, its own reliable sub-stream, and what it
// has heard -- exactly the state the host keeps per joiner.
struct TestClient {
    Channel* link = nullptr;
    std::uint64_t agent_id = k_unspawned_agent_id;
    ReliableStream stream;
    std::int64_t now_ticks = 0;
    TestSnapshotReceiver receiver;          // its snapshot parts, whole ticks out
    int snapshots = 0;                      // complete snapshot ticks, i.e. its whole stream
    std::int64_t last_snapshot_ns = -1;     // newest complete snapshot tick seen
    std::vector<std::int64_t> delta_bases;  // base tick of every snapshot against a base
    std::vector<ChatLine> chat;
    std::vector<MatchEventData> match_events;
    std::optional<MatchStateData> match_state;     // newest k_match_state broadcast
    std::vector<std::int64_t> match_state_at;      // now_ticks at every k_match_state
    std::vector<MatchSummary> summaries;           // every k_match_summary received
    std::vector<std::vector<std::byte>> welcomes;  // every k_welcome received, raw
};

// Drains everything the host sent this client and pushes its reliable acks
// back, so each client's sub-stream advances independently.
void pumpClient(TestClient& client) {
    std::vector<std::vector<std::byte>> inner;
    for (auto& [from, dg] : client.link->receive()) {
        try {
            client.stream.unwrap(std::move(dg), &inner);
        } catch (std::exception const&) {
        }
    }
    for (std::vector<std::byte> const& dg : inner) {
        switch (messageType(dg)) {
            case MessageType::k_snapshot_part: {
                std::optional<ReceivedSnapshot> const got = client.receiver.receive(dg);
                if (!got) break;
                ++client.snapshots;
                EXPECT_EQ(got->sections, k_joined_snapshot_sections);
                client.last_snapshot_ns = toNanos(got->world.tick);
                if (std::optional<std::int64_t> const base =
                        decodeSnapshotPartHeader(dg).base_tick_ns)
                    client.delta_bases.push_back(*base);
                break;
            }
            case MessageType::k_chat_line:
                client.chat.push_back(decodeChatLine(dg));
                break;
            case MessageType::k_match_event:
                client.match_events.push_back(decodeMatchEvent(dg));
                break;
            case MessageType::k_match_state:
                client.match_state = decodeMatchState(dg);
                client.match_state_at.push_back(client.now_ticks);
                break;
            case MessageType::k_match_summary:
                client.summaries.push_back(decodeMatchSummary(dg));
                break;
            case MessageType::k_welcome:
                client.welcomes.push_back(dg);
                break;
            default:
                break;
        }
    }
    for (std::vector<std::byte>& out : client.stream.drainOutgoing(++client.now_ticks)) {
        client.link->send(std::move(out));
    }
}

bool clientHeard(TestClient const& client, std::string const& text) {
    return std::any_of(client.chat.begin(), client.chat.end(),
                       [&](ChatLine const& l) { return l.text == text; });
}

// ISSUE 26-12-12-08 makeHost drops the loadout's weapons and passes y as z
GameHost makeHost(GameMap const& map, WorldState initial, LoopbackLink& link) {
    return GameHost(
        map, std::move(initial), &link.server(),
        [](Loadout const& loadout, double x, double y) { return makeAgent(x, y, 0, loadout.suit); },
        256, 5);
}

// changeMap itself sends the joiners the new world's match state (with its mode), without
// waiting for a tick.
TEST(GameHostTest, MapChangeSendsTheMatchStateAtOnce) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.setModeRules(rulesFor(ModeKind::k_tdm));
    TestClient joiner{&link.client()};
    joiner.agent_id = handshakeWithTeamPick(host, link, *joiner.link, joiner.stream, 1);
    ASSERT_NE(joiner.agent_id, k_unspawned_agent_id);
    link.advance();
    pumpClient(joiner);
    joiner.match_state.reset();

    host.changeMap("ubdev_testbed", makeFlatMap(), initial);
    link.advance();
    pumpClient(joiner);
    ASSERT_TRUE(joiner.match_state.has_value()) << "no k_match_state from changeMap";
    EXPECT_EQ(joiner.match_state->mode, ModeKind::k_tdm);
    EXPECT_EQ(joiner.match_state->phase, host.matchState().phase);
}

// A joiner's k_match_state carries the overtime as soon as a tied CTF clock runs out, without
// waiting for the cadence re-broadcast.
TEST(GameHostTest, AJoinerHearsSuddenDeathOnKMatchStateAtOnce) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 0.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    ModeRules rules = rulesFor(ModeKind::k_ctf);
    rules.time_limit_s = 3;
    rules.warmup_s = 0;
    rules.overtime_min = 1;
    host.setModeRules(rules);
    ASSERT_TRUE(host.requestLocalTeam(1));
    TestClient joiner{&link.client()};
    joiner.agent_id = handshakeWithTeamPick(host, link, *joiner.link, joiner.stream, 2);
    ASSERT_NE(joiner.agent_id, k_unspawned_agent_id);
    host.forceReady(k_ego_agent_id);
    auto const run = [&] {
        link.advance();
        host.poll();
        host.tick();
        pumpClient(joiner);
    };
    for (int t = 0; t < 1000 && host.matchState().overtime == OvertimeKind::k_none; ++t) run();
    ASSERT_EQ(host.matchState().overtime, OvertimeKind::k_sudden_death)
        << "setup: the tied clock runs out";
    run();
    run();
    ASSERT_TRUE(joiner.match_state.has_value());
    EXPECT_EQ(joiner.match_state->overtime, OvertimeKind::k_sudden_death);
    EXPECT_EQ(joiner.match_state->phase_ends_ns, host.matchState().phase_ends_ns);
}

// A team score change reaches a joiner's k_match_state within a few ticks, well before the
// next cadence re-broadcast would have carried it.
TEST(GameHostTest, AJoinerHearsATeamScoreChangeOnKMatchStateAtOnce) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 0.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    ModeRules rules = rulesFor(ModeKind::k_tdm);
    rules.warmup_s = 0;
    host.setModeRules(rules);
    ASSERT_TRUE(host.requestLocalTeam(1));
    TestClient joiner{&link.client()};
    joiner.agent_id = handshakeWithTeamPick(host, link, *joiner.link, joiner.stream, 2);
    ASSERT_NE(joiner.agent_id, k_unspawned_agent_id);
    host.forceReady(k_ego_agent_id);
    auto const run = [&] {
        link.advance();
        host.poll();
        host.tick();
        pumpClient(joiner);
    };
    for (int t = 0; t < 1000 && host.matchState().phase != MatchPhase::k_live; ++t) run();
    ASSERT_EQ(host.matchState().phase, MatchPhase::k_live) << "setup: the match goes live";

    // Wait for a cadence send: a k_match_state that follows the previous one by a full cadence.
    constexpr auto k_cadence = static_cast<std::int64_t>(k_roster_rebroadcast_ticks);
    bool cadence_seen = false;
    for (int t = 0; t < 4 * static_cast<int>(k_cadence) && !cadence_seen; ++t) {
        std::size_t const before = joiner.match_state_at.size();
        run();
        cadence_seen =
            joiner.match_state_at.size() > before && before > 0 &&
            joiner.match_state_at.back() - joiner.match_state_at[before - 1] >= k_cadence - 1;
    }
    ASSERT_TRUE(cadence_seen) << "setup: a cadence k_match_state arrives";
    std::int64_t const cadence_at = joiner.match_state_at.back();

    auto const scores_before = host.matchState().team_scores;
    joiner.stream.send(encodeSuicideRequest());
    for (std::vector<std::byte>& dg : joiner.stream.drainOutgoing(10'000))
        joiner.link->send(std::move(dg));
    bool changed = false;
    for (int t = 0; t < 20 && !changed; ++t) {
        run();
        changed = host.matchState().team_scores != scores_before;
    }
    ASSERT_TRUE(changed) << "setup: the joiner's death changes a team score";
    for (int t = 0; t < 3; ++t) run();
    ASSERT_TRUE(joiner.match_state.has_value());
    EXPECT_EQ(joiner.match_state->team_scores, host.matchState().team_scores)
        << "the joiner's score row trails the host's";
    EXPECT_LT(joiner.match_state_at.back() - cadence_at, k_cadence / 2)
        << "the score change went out well before the next cadence send";
}

// Clients from one machine must not share a slot (same agent id, each seeing about half the
// updates). Three clients, the ladder-relevant count: three distinct ids, three bodies, three
// complete streams, none starved by the others.
TEST(GameHostTest, ThreeClientsAreServedDistinctlyAndInFull) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    Channel& second_link = link.addClient();
    Channel& third_link = link.addClient();
    GameHost host = makeHost(map, initial, link);

    std::vector<TestClient> clients;
    clients.push_back(TestClient{&link.client()});
    clients.push_back(TestClient{&second_link});
    clients.push_back(TestClient{&third_link});
    for (TestClient& client : clients) {
        client.agent_id = handshakeOn(host, link, *client.link);
        ASSERT_NE(client.agent_id, k_unspawned_agent_id);
    }
    EXPECT_EQ(host.joinerCount(), 3U);
    std::vector<std::uint64_t> ids = host.clientIds();
    ASSERT_EQ(ids.size(), 3U);
    std::sort(ids.begin(), ids.end());
    EXPECT_EQ(std::unique(ids.begin(), ids.end()), ids.end()) << "ids collided";
    for (TestClient const& client : clients) EXPECT_TRUE(hasAgent(host.state(), client.agent_id));

    constexpr int k_ticks = 200;
    for (int t = 0; t < k_ticks; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (TestClient& client : clients) pumpClient(client);
    }
    // Counts may differ by the one cadence snapshot a later joiner missed
    // while the earlier ones were handshaking -- never by the halving the
    // shared-slot bug produced.
    EXPECT_GE(clients[0].snapshots, k_ticks / 5 - 1);
    for (TestClient const& client : clients) {
        EXPECT_LE(std::abs(client.snapshots - clients[0].snapshots), 1) << "a client was starved";
    }
}

// Delta compression is per client: each gets deltas against the baseline IT
// acked, and a client that never acks keeps getting snapshots without a base --
// one client's ack rate can never corrupt another's reconstruction.
TEST(GameHostTest, DeltaBaselinesFollowEachClientsOwnAck) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    Channel& second_link = link.addClient();
    GameHost host = makeHost(map, initial, link);

    TestClient a{&link.client()};
    TestClient b{&second_link};
    a.agent_id = handshakeOn(host, link, *a.link);
    b.agent_id = handshakeOn(host, link, *b.link);
    ASSERT_NE(a.agent_id, k_unspawned_agent_id);
    ASSERT_NE(b.agent_id, k_unspawned_agent_id);

    auto const step = [&](int ticks) {
        for (int t = 0; t < ticks; ++t) {
            link.advance();
            host.poll();
            host.tick();
            pumpClient(a);
            pumpClient(b);
        }
    };

    // A acks its newest snapshot; B stays silent about snapshots.
    step(40);
    ASSERT_GT(a.last_snapshot_ns, 0);
    std::int64_t const a_base = a.last_snapshot_ns;
    a.link->send(encodeInputs({}, {}, host.mapGeneration(), {.snapshot_tick_ns = a_base}));
    step(120);
    ASSERT_FALSE(a.delta_bases.empty()) << "the acking client never got a delta";
    for (std::int64_t const base : a.delta_bases) EXPECT_EQ(base, a_base);
    EXPECT_TRUE(b.delta_bases.empty()) << "a client that never acked was sent a delta";

    // Now B acks a LATER baseline of its own: its deltas name its tick, A's
    // keep naming A's.
    ASSERT_GT(b.last_snapshot_ns, a_base);
    std::int64_t const b_base = b.last_snapshot_ns;
    b.link->send(encodeInputs({}, {}, host.mapGeneration(), {.snapshot_tick_ns = b_base}));
    a.delta_bases.clear();
    step(120);
    ASSERT_FALSE(b.delta_bases.empty()) << "the second client never got a delta";
    for (std::int64_t const base : b.delta_bases) EXPECT_EQ(base, b_base);
    for (std::int64_t const base : a.delta_bases) EXPECT_EQ(base, a_base);
}

// max_players is the admission limit, not just a browser display: the join
// past it is refused with a reason the client can act on, and no slot opens.
TEST(GameHostTest, RefusesAJoinPastMaxPlayers) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    Channel& second_link = link.addClient();
    GameHost host = makeHost(map, initial, link);
    // A listen-server: the host's own ego holds one of the two slots.
    host.configureServerInfo("small", "flatmap", 2, /*local_player_is_playing=*/true);

    std::uint64_t const first_id = handshakeOn(host, link, link.client());
    ASSERT_NE(first_id, k_unspawned_agent_id);
    EXPECT_EQ(host.serverInfo().player_count, 2);

    second_link.send(encodeHello());
    bool refused = false;
    bool welcomed = false;
    for (int t = 0; t < 20; ++t) {
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : second_link.receive()) {
            if (messageType(dg) == MessageType::k_join_refused) {
                EXPECT_EQ(decodeJoinRefused(dg), JoinRefusalReason::k_server_full);
                refused = true;
            }
            if (messageType(dg) == MessageType::k_welcome) welcomed = true;
        }
    }
    EXPECT_TRUE(refused) << "a full server left the joiner Helloing into silence";
    EXPECT_FALSE(welcomed) << "a refused client must not be welcomed";
    EXPECT_EQ(host.joinerCount(), 1U) << "the refused join still took a slot";

    // The served client is untouched by the refusal.
    EXPECT_TRUE(hasAgent(host.state(), first_id));
}

// The advertised and enforced player limit never exceeds k_max_players_limit: a larger value
// clamps to it, the limit itself stays.
TEST(GameHostTest, ConfigureServerInfoClampsMaxPlayersToTheLimit) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    LoopbackLink link;
    GameHost host = makeHost(map, initial, link);
    host.configureServerInfo("big", "flatmap", k_max_players_limit, false);
    EXPECT_EQ(host.serverInfo().max_players, k_max_players_limit);
    host.configureServerInfo("big", "flatmap", k_max_players_limit + 1, false);
    EXPECT_EQ(host.serverInfo().max_players, k_max_players_limit);
}

// What a peer heard from the host over a run of ticks: every join refusal (reason and the
// server version it names), and whether any Welcome or snapshot part reached it.
struct HelloReplies {
    std::vector<std::pair<JoinRefusalReason, GameVersion>> refusals;
    bool welcomed = false;
    bool snapshot_part = false;
};

GameVersion anotherGameVersion() { return k_game_versions.end()[-2].version; }

// Sends `hello` from `peer` on each of `ticks` ticks (a connecting client keeps Helloing) and
// collects what comes back. Other channels' traffic is drained and dropped.
HelloReplies helloFor(GameHost& host, LoopbackLink& link, Channel& peer,
                      std::vector<std::byte> const& hello, int ticks = 10) {
    HelloReplies replies;
    for (int t = 0; t < ticks; ++t) {
        peer.send(hello);
        link.advance();
        host.poll();
        host.tick();
        for (auto const& [from, dg] : peer.receive()) {
            switch (messageType(dg)) {
                case MessageType::k_join_refused:
                    replies.refusals.emplace_back(decodeJoinRefused(dg),
                                                  decodeJoinRefusedVersion(dg));
                    break;
                case MessageType::k_welcome:
                    replies.welcomed = true;
                    break;
                case MessageType::k_snapshot_part:
                    replies.snapshot_part = true;
                    break;
                default:
                    break;
            }
        }
    }
    return replies;
}

void expectOnlyVersionRefusals(HelloReplies const& replies) {
    EXPECT_FALSE(replies.refusals.empty()) << "a mismatched Hello went unanswered";
    for (auto const& [reason, version] : replies.refusals) {
        EXPECT_EQ(reason, JoinRefusalReason::k_version_mismatch);
        EXPECT_TRUE(version == k_game_version) << "the refusal must name the server's version";
    }
    EXPECT_FALSE(replies.welcomed) << "a refused client must not be welcomed";
    EXPECT_FALSE(replies.snapshot_part) << "a refused client must get no snapshot";
}

// A Hello naming another game version is refused with k_version_mismatch naming the server's
// version, and opens no slot.
TEST(GameHostVersionTest, AHelloOfAnotherVersionIsRefusedAndOpensNoSlot) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host = makeHost(map, initial, link);
    std::size_t const before = host.joinerCount();

    expectOnlyVersionRefusals(
        helloFor(host, link, link.client(), encodeHello(anotherGameVersion())));
    EXPECT_EQ(host.joinerCount(), before);
}

// The bare one-byte Hello of a build before the handshake names no version: refused the same.
TEST(GameHostVersionTest, ABareOneByteHelloIsRefusedAsAVersionMismatch) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host = makeHost(map, initial, link);
    std::size_t const before = host.joinerCount();

    expectOnlyVersionRefusals(helloFor(host, link, link.client(), {encodeHello()[0]}));
    EXPECT_EQ(host.joinerCount(), before);
}

// The version check comes first: a full server still answers a mismatch with
// k_version_mismatch, not k_server_full.
TEST(GameHostVersionTest, AFullServerRefusesAMismatchAsVersionNotFull) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    Channel& second_link = link.addClient();
    GameHost host = makeHost(map, initial, link);
    host.configureServerInfo("small", "flatmap", 2, /*local_player_is_playing=*/true);
    ASSERT_NE(handshakeOn(host, link, link.client()), k_unspawned_agent_id);
    ASSERT_EQ(host.serverInfo().player_count, host.serverInfo().max_players);

    expectOnlyVersionRefusals(helloFor(host, link, second_link, encodeHello(anotherGameVersion())));
    EXPECT_EQ(host.joinerCount(), 1U);
}

// A refusal leaves no state: the same peer's correct Hello afterwards is welcomed.
TEST(GameHostVersionTest, ACorrectHelloAfterARefusedOneIsWelcomed) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host = makeHost(map, initial, link);

    expectOnlyVersionRefusals(
        helloFor(host, link, link.client(), encodeHello(anotherGameVersion())));
    HelloReplies const after = helloFor(host, link, link.client(), encodeHello(), 3);
    EXPECT_TRUE(after.welcomed);
    EXPECT_TRUE(after.refusals.empty());
    EXPECT_EQ(host.joinerCount(), 1U);
}

// An admitted joiner that then sends a mismatched Hello is refused and released.
TEST(GameHostVersionTest, AnAdmittedJoinerSendingAMismatchedHelloIsReleased) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host = makeHost(map, initial, link);
    ASSERT_NE(handshakeOn(host, link, link.client()), k_unspawned_agent_id);
    std::size_t const admitted = host.joinerCount();

    HelloReplies const replies =
        helloFor(host, link, link.client(), encodeHello(anotherGameVersion()), 1);
    ASSERT_EQ(replies.refusals.size(), 1U);
    EXPECT_EQ(replies.refusals[0].first, JoinRefusalReason::k_version_mismatch);
    EXPECT_FALSE(replies.welcomed);
    EXPECT_EQ(host.joinerCount(), admitted - 1);
}

// Each refused Hello counts once; the take reports the last refused version, then resets.
TEST(GameHostVersionTest, TakeVersionRefusalsCountsEachRefusalAndResets) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host = makeHost(map, initial, link);
    EXPECT_EQ(host.takeVersionRefusals().count, 0U);

    HelloReplies const replies =
        helloFor(host, link, link.client(), encodeHello(anotherGameVersion()), 4);
    VersionRefusals const taken = host.takeVersionRefusals();
    EXPECT_EQ(taken.count, replies.refusals.size());
    EXPECT_GT(taken.count, 0U);
    ASSERT_TRUE(taken.last_version.has_value());
    EXPECT_TRUE(*taken.last_version == anotherGameVersion());

    VersionRefusals const again = host.takeVersionRefusals();
    EXPECT_EQ(again.count, 0U);
    EXPECT_FALSE(again.last_version.has_value());
}

// A version-less (bare one-byte) Hello refused last leaves last_version empty.
TEST(GameHostVersionTest, TakeVersionRefusalsLastIsNoneForAVersionlessHello) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host = makeHost(map, initial, link);

    HelloReplies const versioned =
        helloFor(host, link, link.client(), encodeHello(anotherGameVersion()), 2);
    HelloReplies const bare = helloFor(host, link, link.client(), {encodeHello()[0]}, 2);
    VersionRefusals const taken = host.takeVersionRefusals();
    EXPECT_EQ(taken.count, versioned.refusals.size() + bare.refusals.size());
    EXPECT_FALSE(taken.last_version.has_value());
}

// A Hello naming the server's own version is never counted.
TEST(GameHostVersionTest, AMatchingHelloIsNotCountedAsARefusal) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host = makeHost(map, initial, link);

    HelloReplies const after = helloFor(host, link, link.client(), encodeHello(), 3);
    ASSERT_TRUE(after.welcomed);
    VersionRefusals const taken = host.takeVersionRefusals();
    EXPECT_EQ(taken.count, 0U);
    EXPECT_FALSE(taken.last_version.has_value());
}

// Smoke: a mismatched client Helloing for a while next to a served one gets only version
// refusals, and the served client keeps its agent and its snapshot stream.
TEST(GameHostVersionTest, SmokeAMismatchedClientNeverDisturbsAServedOne) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    Channel& second_link = link.addClient();
    GameHost host = makeHost(map, initial, link);
    TestClient first{&link.client()};
    first.agent_id = handshakeOn(host, link, link.client());
    ASSERT_NE(first.agent_id, k_unspawned_agent_id);

    std::vector<std::byte> const hello = encodeHello(anotherGameVersion());
    HelloReplies replies;
    constexpr int k_ticks = 50;
    for (int t = 0; t < k_ticks; ++t) {
        second_link.send(hello);
        link.advance();
        host.poll();
        host.tick();
        pumpClient(first);
        for (auto const& [from, dg] : second_link.receive()) {
            MessageType const type = messageType(dg);
            if (type == MessageType::k_join_refused) {
                replies.refusals.emplace_back(decodeJoinRefused(dg), decodeJoinRefusedVersion(dg));
            }
            if (type == MessageType::k_welcome) replies.welcomed = true;
            if (type == MessageType::k_snapshot_part) replies.snapshot_part = true;
        }
    }
    expectOnlyVersionRefusals(replies);
    EXPECT_EQ(host.joinerCount(), 1U);
    EXPECT_TRUE(hasAgent(host.state(), first.agent_id));
    EXPECT_GT(first.snapshots, 0) << "the served client's snapshots stopped";
    EXPECT_TRUE(first.welcomes.empty()) << "the served client was re-welcomed";
}

// Liveness is per client: one going silent loses ITS body and slot on the
// timeout while everyone else keeps their agent and their stream.
TEST(GameHostTest, OneClientTimingOutLeavesTheOthersServed) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    Channel& second_link = link.addClient();
    GameHost host = makeHost(map, initial, link);

    TestClient quiet{&link.client()};
    TestClient alive{&second_link};
    quiet.agent_id = handshakeOn(host, link, *quiet.link);
    alive.agent_id = handshakeOn(host, link, *alive.link);
    ASSERT_NE(quiet.agent_id, k_unspawned_agent_id);
    ASSERT_NE(alive.agent_id, k_unspawned_agent_id);

    // Past the 500-tick silence timeout, with only one of them still talking.
    for (int t = 0; t < 600; ++t) {
        link.advance();
        alive.link->send(encodePing(t));
        host.poll();
        host.tick();
        pumpClient(quiet);
        pumpClient(alive);
    }
    ASSERT_EQ(host.joinerCount(), 1U);
    EXPECT_FALSE(hasAgent(host.state(), quiet.agent_id)) << "the silent client left a ghost body";
    EXPECT_TRUE(hasAgent(host.state(), alive.agent_id));
    ASSERT_EQ(host.clientIds().size(), 1U);
    EXPECT_EQ(host.clientIds().front(), alive.agent_id);

    // And the survivor's stream never paused across the other's removal.
    int const before = alive.snapshots;
    for (int t = 0; t < 100; ++t) {
        link.advance();
        alive.link->send(encodePing(t));
        host.poll();
        host.tick();
        pumpClient(alive);
    }
    EXPECT_GE(alive.snapshots - before, 100 / 5 - 1);
}

// A reconnect resets only the reconnecting client: its own baselines/streams
// restart, while everyone else's ack baseline and delta stream continue.
TEST(GameHostTest, AReconnectResetsOnlyThatClientsStream) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    Channel& second_link = link.addClient();
    GameHost host = makeHost(map, initial, link);

    TestClient steady{&link.client()};
    TestClient rejoiner{&second_link};
    steady.agent_id = handshakeOn(host, link, *steady.link);
    rejoiner.agent_id = handshakeOn(host, link, *rejoiner.link);
    ASSERT_NE(steady.agent_id, k_unspawned_agent_id);
    ASSERT_NE(rejoiner.agent_id, k_unspawned_agent_id);

    auto const step = [&](int ticks) {
        for (int t = 0; t < ticks; ++t) {
            link.advance();
            host.poll();
            host.tick();
            pumpClient(steady);
            pumpClient(rejoiner);
        }
    };
    step(40);
    ASSERT_GT(steady.last_snapshot_ns, 0);
    std::int64_t const steady_base = steady.last_snapshot_ns;
    steady.link->send(
        encodeInputs({}, {}, host.mapGeneration(), {.snapshot_tick_ns = steady_base}));
    step(60);
    ASSERT_FALSE(steady.delta_bases.empty());

    // The other client restarts: a fresh Hello on its own peer.
    steady.delta_bases.clear();
    rejoiner.link->send(encodeHello(k_game_version, 1));
    step(120);
    for (std::int64_t const base : steady.delta_bases) EXPECT_EQ(base, steady_base);
    EXPECT_FALSE(steady.delta_bases.empty()) << "a neighbour's reconnect stalled this stream";
    EXPECT_TRUE(hasAgent(host.state(), steady.agent_id));
    // The reconnecting client keeps its id (its slot was reused, not re-cut)
    // and is sent snapshots without a base again until it acks.
    EXPECT_EQ(host.joinerCount(), 2U);
    EXPECT_TRUE(rejoiner.delta_bases.empty()) << "a reconnect must restart without a base";
}

// Chat routing with three players: the server decides recipients per client,
// so a team line reaches the teammate's stream and nobody else's.
TEST(GameHostTest, RoutesChatPerClientAcrossThreePlayers) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    Channel& second_link = link.addClient();
    GameHost host = makeHost(map, initial, link);
    host.setModeRules(rulesFor(ModeKind::k_tdm));  // two teams, continuous life

    TestClient mate{&link.client()};
    TestClient foe{&second_link};
    mate.agent_id =
        handshakeOn(host, link, *mate.link, nullptr, suit::SuitType::k_light, 1, &mate.stream);
    foe.agent_id =
        handshakeOn(host, link, *foe.link, nullptr, suit::SuitType::k_light, 2, &foe.stream);
    ASSERT_NE(mate.agent_id, k_unspawned_agent_id);
    ASSERT_NE(foe.agent_id, k_unspawned_agent_id);

    auto const step = [&](int ticks) {
        for (int t = 0; t < ticks; ++t) {
            link.advance();
            host.poll();
            host.tick();
            pumpClient(mate);
            pumpClient(foe);
        }
    };
    ASSERT_TRUE(host.requestLocalTeam(1));
    mate.stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 1}));
    foe.stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 2}));
    step(10);

    host.postLocalChat(ChatScope::k_team, "flank left");
    host.postLocalChat(ChatScope::k_all, "good luck");
    step(20);

    EXPECT_TRUE(clientHeard(mate, "flank left")) << "a teammate must hear team chat";
    EXPECT_FALSE(clientHeard(foe, "flank left")) << "team chat crossed teams";
    EXPECT_TRUE(clientHeard(mate, "good luck"));
    EXPECT_TRUE(clientHeard(foe, "good luck"));
}

// Regression pin for the misdispatch class an untagged transport can
// cause: a foreign datagram that happened to land in the k_chat case decoded
// with an empty text (the specific ack bytes read a zero-length string), and
// nothing stopped it from becoming a visible line. GameServer::postChat's own
// refusal at the authority is the general fix: an empty-texted k_chat, no
// matter how it arrived, must never become a visible line. A joiner sending
// an actual k_chat with empty text exercises that same server code path.
TEST(GameHostTest, EmptyChatFromAJoinerReachesNoPeerAndNeverEntersTheBacklog) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host = makeHost(map, initial, link);

    ReliableStream peer_stream;
    std::uint64_t const my_id = handshake(host, link, &peer_stream);
    ASSERT_NE(my_id, k_unspawned_agent_id);

    std::int64_t peer_now_ticks = 0;
    std::vector<ChatLine> peer_lines;
    auto const pump = [&] {
        for (std::vector<std::byte>& dg : peer_stream.drainOutgoing(++peer_now_ticks)) {
            link.client().send(std::move(dg));
        }
        link.advance();
        host.poll();
        host.tick();
        link.advance();
        std::vector<std::vector<std::byte>> datagrams;
        for (auto& [from, dg] : link.client().receive()) {
            peer_stream.unwrap(std::move(dg), &datagrams);
        }
        for (std::vector<std::byte> const& dg : datagrams) {
            if (messageType(dg) == MessageType::k_chat_line) {
                peer_lines.push_back(decodeChatLine(dg));
            }
        }
    };

    peer_stream.send(encodeChat(ChatMessage{ChatScope::k_all, ""}));
    for (int i = 0; i < 4; ++i) pump();

    EXPECT_TRUE(peer_lines.empty()) << "an empty line must never come back to its own sender";
    EXPECT_TRUE(host.takeLocalChat().empty()) << "an empty line must never reach the host's ego";

    // Positive control, through the SAME harness right afterward: an ordinary
    // line must actually arrive, or the two EXPECTs above would pass
    // vacuously because nothing in this test setup delivers anything at all.
    peer_stream.send(encodeChat(ChatMessage{ChatScope::k_all, "still here"}));
    for (int i = 0; i < 4; ++i) pump();

    ASSERT_EQ(peer_lines.size(), 1U) << "an ordinary line must still reach its own sender";
    EXPECT_EQ(peer_lines[0].text, "still here");
    std::vector<ChatLine> const host_heard = host.takeLocalChat();
    ASSERT_EQ(host_heard.size(), 1U) << "an ordinary line must still reach the host's ego";
    EXPECT_EQ(host_heard[0].text, "still here");

    // Backlog check: a joiner connecting afterward gets the real line but
    // nothing from the empty one -- proof the empty line specifically never
    // entered GameServer's m_chat ring, not just that the ring is empty.
    Channel& second_link = link.addClient();
    TestClient watcher{&second_link};
    watcher.agent_id = handshakeOn(host, link, *watcher.link);
    ASSERT_NE(watcher.agent_id, k_unspawned_agent_id);
    for (int t = 0; t < 20; ++t) {
        host.tick();
        link.advance();
        pumpClient(watcher);
    }
    ASSERT_EQ(watcher.chat.size(), 1U)
        << "the backlog must hold the real line and nothing from the empty one";
    EXPECT_EQ(watcher.chat[0].text, "still here");
}

// --- Chat rate limit and team backlog --------------------------------------

constexpr char const* k_wait_prefix = "chat blocked, wait ";

// Ticks that cover `ns` of host time, plus one.
int ticksCovering(std::int64_t ns) { return static_cast<int>(ns / k_physics_tick_ns) + 1; }

// A tdm host with two spawned joiners, pumped tick by tick.
struct ChatRig {
    GameMap map = makeFlatMap();
    LoopbackLink link;
    Channel& second_link = link.addClient();
    GameHost host;
    TestClient a{&link.client()};
    TestClient b{&second_link};

    ChatRig()
        : host(makeHost(
              map,
              [] {
                  WorldState w;
                  w.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
                  return w;
              }(),
              link)) {}

    void step(int ticks) {
        for (int t = 0; t < ticks; ++t) {
            link.advance();
            host.poll();
            host.tick();
            pumpClient(a);
            pumpClient(b);
        }
    }
    // Queues `texts` on `who`'s reliable stream so they reach the host in the same poll.
    void sayAll(TestClient& who, std::vector<std::string> const& texts) {
        for (std::string const& text : texts) {
            who.stream.send(encodeChat(ChatMessage{ChatScope::k_all, text}));
        }
        for (std::vector<std::byte>& out : who.stream.drainOutgoing(++who.now_ticks)) {
            who.link->send(std::move(out));
        }
    }
};

std::vector<ChatLine> fromServer(TestClient const& c) {
    std::vector<ChatLine> out;
    for (ChatLine const& l : c.chat) {
        if (l.from_agent == k_server_chat_agent_id) out.push_back(l);
    }
    return out;
}

int timesHeard(std::vector<ChatLine> const& lines, std::string const& text) {
    return static_cast<int>(std::count_if(lines.begin(), lines.end(),
                                          [&](ChatLine const& l) { return l.text == text; }));
}

TEST(GameHostChatRateTest, ASecondLineInsideTheCooldownReachesNobodyAndDrawsOneWaitLine) {
    ChatRig rig;
    rig.a.agent_id = handshakeOn(rig.host, rig.link, *rig.a.link);
    rig.b.agent_id = handshakeOn(rig.host, rig.link, *rig.b.link);
    ASSERT_NE(rig.a.agent_id, k_unspawned_agent_id);
    ASSERT_NE(rig.b.agent_id, k_unspawned_agent_id);
    rig.step(5);
    (void)rig.host.takeLocalChat();

    rig.sayAll(rig.a, {"first", "second"});
    rig.step(10);

    std::vector<ChatLine> const host_heard = rig.host.takeLocalChat();
    EXPECT_EQ(timesHeard(host_heard, "first"), 1);
    EXPECT_EQ(timesHeard(host_heard, "second"), 0);
    EXPECT_EQ(timesHeard(rig.b.chat, "first"), 1);
    EXPECT_EQ(timesHeard(rig.b.chat, "second"), 0);
    EXPECT_EQ(timesHeard(rig.a.chat, "second"), 0);
    std::vector<ChatLine> const private_a = fromServer(rig.a);
    ASSERT_EQ(private_a.size(), 1U);
    EXPECT_EQ(private_a[0].text.rfind(k_wait_prefix, 0), 0U) << private_a[0].text;
    EXPECT_TRUE(fromServer(rig.b).empty()) << "the wait line is private to its sender";

    // After the base silence a third line is routed.
    rig.step(ticksCovering(k_chat_base_cooldown_ns));
    rig.sayAll(rig.a, {"third"});
    rig.step(10);
    EXPECT_EQ(timesHeard(rig.b.chat, "third"), 1);
    EXPECT_EQ(timesHeard(rig.host.takeLocalChat(), "third"), 1);
}

TEST(GameHostChatRateTest, TheHostsOwnLinesAreNeverLimited) {
    ChatRig rig;
    rig.b.agent_id = handshakeOn(rig.host, rig.link, *rig.b.link);
    ASSERT_NE(rig.b.agent_id, k_unspawned_agent_id);
    rig.step(5);
    (void)rig.host.takeLocalChat();

    rig.host.postLocalChat(ChatScope::k_all, "one");
    rig.host.postLocalChat(ChatScope::k_all, "two");
    rig.step(10);
    std::vector<ChatLine> const host_heard = rig.host.takeLocalChat();
    EXPECT_EQ(timesHeard(host_heard, "one"), 1);
    EXPECT_EQ(timesHeard(host_heard, "two"), 1);
    EXPECT_EQ(timesHeard(rig.b.chat, "one"), 1);
    EXPECT_EQ(timesHeard(rig.b.chat, "two"), 1);
}

TEST(GameHostChatRateTest, AnEmptyLineDoesNotCountAgainstTheCooldown) {
    ChatRig rig;
    rig.a.agent_id = handshakeOn(rig.host, rig.link, *rig.a.link);
    rig.b.agent_id = handshakeOn(rig.host, rig.link, *rig.b.link);
    ASSERT_NE(rig.a.agent_id, k_unspawned_agent_id);
    rig.step(5);

    rig.sayAll(rig.a, {"", "real"});
    rig.step(10);
    EXPECT_EQ(timesHeard(rig.b.chat, "real"), 1);
    EXPECT_TRUE(fromServer(rig.a).empty()) << "the real line drew a wait line";
}

// B Hellos while the host (team 1) has one all-line and one team-1 line in the ring, picks
// `team` and spawns. Returns every line B heard, and the lines it heard before spawning.
struct BacklogSeen {
    std::vector<ChatLine> before_spawn;
    std::vector<ChatLine> all;
};
BacklogSeen joinAfterTeamTalk(std::uint8_t team) {
    ChatRig rig;
    rig.host.setModeRules(rulesFor(ModeKind::k_tdm));
    EXPECT_TRUE(rig.host.requestLocalTeam(1));
    rig.host.postLocalChat(ChatScope::k_all, "all hands");
    rig.host.postLocalChat(ChatScope::k_team, "team one only");
    rig.step(3);

    TestClient& b = rig.b;
    b.link->send(encodeHello());
    rig.step(10);
    BacklogSeen seen;
    seen.before_spawn = b.chat;

    b.stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, team}));
    rig.step(5);
    b.link->send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
    rig.step(30);
    EXPECT_EQ(rig.host.clientIds().size(), 1U) << "test setup: B never spawned";
    seen.all = b.chat;
    return seen;
}

TEST(GameHostChatBacklogTest, ATeammateGetsTheTeamLineAfterItsIdAndTheAllLineOnce) {
    BacklogSeen const seen = joinAfterTeamTalk(1);
    EXPECT_EQ(timesHeard(seen.before_spawn, "all hands"), 1);
    EXPECT_EQ(timesHeard(seen.before_spawn, "team one only"), 0)
        << "an id-less joiner got a team line at Hello";
    EXPECT_EQ(timesHeard(seen.all, "team one only"), 1);
    EXPECT_EQ(timesHeard(seen.all, "all hands"), 1) << "the all-line was sent again";
}

TEST(GameHostChatBacklogTest, AnotherTeamNeverGetsTheTeamLine) {
    BacklogSeen const seen = joinAfterTeamTalk(2);
    EXPECT_EQ(timesHeard(seen.all, "all hands"), 1);
    EXPECT_EQ(timesHeard(seen.all, "team one only"), 0);
}

// --- Live game-event batches ---------------------------------------------

// The host fires its chaingun for several cadences; the joiner's batches each fit one
// unfragmented reliable datagram and together are every event of every tick, in order.
TEST(GameHostTest, LiveGameEventBatchesAreSplitPerDatagramAndKeepEventOrder) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 0.0, k_ego_agent_id)};
    LoopbackLink link;
    constexpr int k_period = 250;  // a long cadence so events pile up between flushes
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, k_period);
    ReliableStream stream;
    ASSERT_NE(handshake(host, link, &stream), k_unspawned_agent_id);
    // A second joiner that moves to spectators: it gets the same events.
    Channel& spectator_link = link.addClient();
    ReliableStream spectator_stream;
    ASSERT_NE(handshakeOn(host, link, spectator_link, &spectator_stream), k_unspawned_agent_id);
    spectator_stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_spectate, 0}));
    std::int64_t spectator_now = 1000;
    std::vector<NetGameEvent> spectator_received;
    // Both joiners ping every tick, so neither times out between the long cadence's flushes.
    auto const drain_spectator = [&] {
        link.client().send(encodePing(0));
        spectator_link.send(encodePing(0));
        for (std::vector<std::byte>& out : spectator_stream.drainOutgoing(++spectator_now)) {
            spectator_link.send(std::move(out));
        }
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : spectator_link.receive()) {
            spectator_stream.unwrap(std::move(dg), &inner);
        }
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) != MessageType::k_game_events) continue;
            std::vector<NetGameEvent> const batch = decodeGameEvents(dg);
            spectator_received.insert(spectator_received.end(), batch.begin(), batch.end());
        }
    };
    std::int64_t now = 1000;
    for (int t = 0; t < 2 * k_period; ++t) {  // settle the spectate and flush join-time events
        link.advance();
        host.poll();
        host.tick();
        link.advance();
        drain_spectator();
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : link.client().receive()) stream.unwrap(std::move(dg), &inner);
        for (std::vector<std::byte>& out : stream.drainOutgoing(++now)) {
            link.client().send(std::move(out));
        }
    }
    std::vector<CommandPlayer> const players = host.commandPlayers();
    ASSERT_TRUE(std::any_of(players.begin(), players.end(), [](CommandPlayer const& p) {
        return p.team == k_spectator_team;
    })) << "test setup: the second joiner did not spectate";
    spectator_received.clear();

    std::vector<NetGameEvent> produced;
    std::vector<NetGameEvent> received;
    auto const run = [&](int ticks, bool fire) {
        for (int t = 0; t < ticks; ++t) {
            PlayerInputState in;
            in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
            in.controls.fire_held = fire;
            in.intents.fire_pressed = fire;
            in.controls.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 3000 * mm};
            host.setLocalInput(in);
            link.advance();
            host.poll();
            host.tick();
            std::vector<NetGameEvent> const tick_events = toNetEvents(host.events());
            produced.insert(produced.end(), tick_events.begin(), tick_events.end());
            link.advance();
            std::vector<std::vector<std::byte>> inner;
            for (auto& [from, dg] : link.client().receive()) stream.unwrap(std::move(dg), &inner);
            for (std::vector<std::byte>& out : stream.drainOutgoing(++now)) {
                link.client().send(std::move(out));
            }
            for (std::vector<std::byte> const& dg : inner) {
                if (messageType(dg) != MessageType::k_game_events) continue;
                EXPECT_LE(dg.size(), k_reliable_chunk_bytes);
                std::vector<NetGameEvent> const batch = decodeGameEvents(dg);
                received.insert(received.end(), batch.begin(), batch.end());
            }
            drain_spectator();
        }
    };
    run(3 * k_period, true);
    run(3 * k_period, false);  // let every round land and every batch flush

    ASSERT_EQ(received.size(), produced.size());
    for (std::size_t i = 0; i < produced.size(); ++i) {
        EXPECT_EQ(received[i].kind, produced[i].kind) << i;
        EXPECT_EQ(received[i].tick, produced[i].tick) << i;
        EXPECT_EQ(received[i].projectile_id, produced[i].projectile_id) << i;
        EXPECT_EQ(received[i].owner, produced[i].owner) << i;
        EXPECT_NE(received[i].kind, NetEventKind::k_bounce) << i;
    }
    ASSERT_EQ(spectator_received.size(), produced.size()) << "the spectator missed events";
    for (std::size_t i = 0; i < produced.size(); ++i) {
        EXPECT_EQ(spectator_received[i].kind, produced[i].kind) << i;
        EXPECT_EQ(spectator_received[i].projectile_id, produced[i].projectile_id) << i;
    }
}

// A joiner that says Hello in the middle of a snapshot cadence gets exactly the game events of
// the ticks from its Hello on, while a joiner connected throughout gets every event; both in
// order.
TEST(GameHostTest, AJoinerHelloingMidCadenceGetsTheEventsFromItsHelloTickOn) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 0.0, k_ego_agent_id)};
    LoopbackLink link;
    constexpr int k_period = 50;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, k_period);
    ReliableStream stream;
    ASSERT_NE(handshake(host, link, &stream), k_unspawned_agent_id);
    Channel& late_link = link.addClient();
    ReliableStream late_stream;

    struct Receiver {
        Channel& channel;
        ReliableStream& stream;
        std::vector<NetGameEvent> received;
        std::int64_t now = 1000;
        void drain() {
            for (std::vector<std::byte>& out : stream.drainOutgoing(++now)) {
                channel.send(std::move(out));
            }
            std::vector<std::vector<std::byte>> inner;
            for (auto& [from, dg] : channel.receive()) stream.unwrap(std::move(dg), &inner);
            for (std::vector<std::byte> const& dg : inner) {
                if (messageType(dg) != MessageType::k_game_events) continue;
                std::vector<NetGameEvent> const batch = decodeGameEvents(dg);
                received.insert(received.end(), batch.begin(), batch.end());
            }
        }
    };
    Receiver early{link.client(), stream};
    Receiver late{late_link, late_stream};
    for (int t = 0; t < 2 * k_period; ++t) {
        link.advance();
        host.poll();
        host.tick();
        link.advance();
        early.drain();
    }
    early.received.clear();

    std::vector<NetGameEvent> produced;
    std::size_t produced_before_hello = 0;
    int const hello_tick = 2 * k_period + k_period / 2 + 3;
    for (int t = 0; t < 8 * k_period; ++t) {
        bool const fire = t < 5 * k_period;
        PlayerInputState in;
        in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        in.controls.fire_held = fire;
        in.intents.fire_pressed = fire;
        in.controls.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 3000 * mm};
        host.setLocalInput(in);
        if (t == hello_tick) {
            late_link.send(encodeHello());
            produced_before_hello = produced.size();
        }
        link.advance();
        host.poll();
        host.tick();
        std::vector<NetGameEvent> const tick_events = toNetEvents(host.events());
        produced.insert(produced.end(), tick_events.begin(), tick_events.end());
        link.advance();
        early.drain();
        late.drain();
    }
    ASSERT_GT(produced_before_hello, 0u) << "test setup: no event before the Hello";
    ASSERT_GT(produced.size(), produced_before_hello) << "test setup: no event after the Hello";
    auto const expect_events = [](std::vector<NetGameEvent> const& got,
                                  std::vector<NetGameEvent> const& want, char const* who) {
        ASSERT_EQ(got.size(), want.size()) << who;
        for (std::size_t i = 0; i < want.size(); ++i) {
            EXPECT_EQ(got[i].kind, want[i].kind) << who << " " << i;
            EXPECT_EQ(got[i].tick, want[i].tick) << who << " " << i;
            EXPECT_EQ(got[i].projectile_id, want[i].projectile_id) << who << " " << i;
        }
    };
    expect_events(early.received, produced, "early");
    expect_events(
        late.received,
        std::vector<NetGameEvent>(
            produced.begin() + static_cast<std::ptrdiff_t>(produced_before_hello), produced.end()),
        "late");
}

// The duel ladder with four human entrants (host ego + three joiners): every
// joiner registers on its first spawn, so the front two hold the duelist slots
// and the rest sit in spectators -- a ladder that can actually rotate.
TEST(GameHostTest, RegistersEveryJoinerOnTheDuelLadder) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    Channel& second_link = link.addClient();
    Channel& third_link = link.addClient();
    GameHost host = makeHost(map, initial, link);
    host.setModeRules(rulesFor(ModeKind::k_duel));  // round-based, two duelist slots

    // The ego is queued at CONSTRUCTION (see GameHost::GameHost) and is alone
    // on the ladder until any joiner connects, so with team_count == 2 it is
    // promoted into the free duelist slot on the very FIRST warmup tick --
    // before any joiner exists. Isolate exactly that tick: spawnPromoted must
    // never disturb a body the entrant already has, and a teleport/re-suit
    // regression would show up as a position/suit change across this ONE
    // tick. Checking position after hundreds more ticks (the rest of this
    // test) would blur that signal under ordinary physics settle, which
    // legitimately moves an unattended body that far and has nothing to do
    // with promotion.
    PlayerState const ego_before_promotion =
        *std::find_if(host.state().agents.begin(), host.state().agents.end(),
                      [](PlayerState const& a) { return a.spawn.agent_id == k_ego_agent_id; });
    host.tick();
    bool ego_promoted_this_tick = false;
    for (MatchEventData const& event : host.matchEvents()) {
        if (event.kind == MatchEventKind::k_up_next && event.subject_agent == k_ego_agent_id) {
            ego_promoted_this_tick = true;
            EXPECT_EQ(event.winner_team, 1);
        }
    }
    ASSERT_TRUE(ego_promoted_this_tick)
        << "test setup drifted: the ego's own promotion must fire on the very first warmup tick "
           "for this check to mean anything";
    PlayerState const* ego_after_promotion = nullptr;
    for (PlayerState const& a : host.state().agents) {
        if (a.spawn.agent_id == k_ego_agent_id) ego_after_promotion = &a;
    }
    ASSERT_NE(ego_after_promotion, nullptr)
        << "the ego's own promotion destroyed its standing body";
    EXPECT_EQ(toMillimeters(ego_after_promotion->live.body.position.x),
              toMillimeters(ego_before_promotion.live.body.position.x))
        << "the ego's promotion moved its body";
    // One tick of ordinary physics is a few mm at most; a teleport to
    // spawnPromoted's fallback (0, 0) point would be a ~5m jump, comfortably
    // outside this.
    EXPECT_NEAR(toMillimeters(ego_after_promotion->live.body.position.z),
                toMillimeters(ego_before_promotion.live.body.position.z), 50)
        << "the ego's promotion moved its body";
    EXPECT_EQ(ego_after_promotion->spawn.suit_type, ego_before_promotion.spawn.suit_type)
        << "the ego's promotion re-suited its body";

    std::vector<TestClient> clients;
    clients.push_back(TestClient{&link.client()});
    clients.push_back(TestClient{&second_link});
    clients.push_back(TestClient{&third_link});
    for (TestClient& client : clients) {
        client.agent_id = handshakeOn(host, link, *client.link, nullptr, suit::SuitType::k_medium,
                                      2, &client.stream);
        ASSERT_NE(client.agent_id, k_unspawned_agent_id);
    }
    for (int t = 0; t < 200; ++t) {  // long enough for a reliable resend to land
        link.advance();
        host.poll();
        host.tick();
        for (TestClient& client : clients) pumpClient(client);
    }
    EXPECT_EQ(host.clientIds().size(), 3U) << "every joiner keeps its own id";

    // Ladder order is registration order -- the ego entered at construction,
    // the joiners on their first spawn -- so the front two are promoted into
    // the duelist slots and the rest stay spectators. The promotions are
    // announced as k_up_next on the reliable stream of every client connected at
    // the time (a one-shot is never replayed to a later joiner).
    auto const promoted_slot = [&](TestClient const& client,
                                   std::uint64_t agent_id) -> std::optional<std::uint8_t> {
        for (MatchEventData const& event : client.match_events) {
            if (event.kind == MatchEventKind::k_up_next && event.subject_agent == agent_id) {
                return event.winner_team;
            }
        }
        return std::nullopt;
    };
    EXPECT_EQ(promoted_slot(clients[0], clients[0].agent_id), std::optional<std::uint8_t>{2})
        << "the first joiner was never promoted into the free duelist slot";
    for (TestClient const& client : clients) {
        EXPECT_FALSE(promoted_slot(client, clients[1].agent_id).has_value())
            << "a third entrant took a duelist slot";
        EXPECT_FALSE(promoted_slot(client, clients[2].agent_id).has_value());
    }
    EXPECT_EQ(host.localTeam(), 1);
    // A promotion is a body too: the host replays the promoted entrant's own
    // last-requested spawn the moment its k_up_next fires (GameServer's ladder
    // only ever reassigns the team). The ego already had one; the first
    // joiner gets one from the host now standing on the second duelist slot.
    // The other two joiners never left the spectator queue, so they stay
    // bodyless.
    EXPECT_EQ(host.state().agents.size(), 2U);
    EXPECT_TRUE(hasAgent(host.state(), k_ego_agent_id));
    EXPECT_TRUE(hasAgent(host.state(), clients[0].agent_id))
        << "the promoted duelist must get a body from its own host";
    EXPECT_FALSE(hasAgent(host.state(), clients[1].agent_id));
    EXPECT_FALSE(hasAgent(host.state(), clients[2].agent_id));
    // (The ego's own promotion not disturbing its standing body was already
    // checked in isolation, right when that promotion fired, above.)

    // The ladder itself reaches every client on the k_match_state broadcast --
    // the only way a spectator can show its queue position or who is up next.
    std::vector<std::uint64_t> const expected_ladder{k_ego_agent_id, clients[0].agent_id,
                                                     clients[1].agent_id, clients[2].agent_id};
    for (TestClient const& client : clients) {
        ASSERT_TRUE(client.match_state.has_value()) << "no match state ever arrived";
        EXPECT_EQ(client.match_state->team_count, 2);
        EXPECT_EQ(client.match_state->queue, expected_ladder)
            << "the ladder must reach a client in the server's own registration order";
    }
}

// THE regression for "duel: the SECOND player never gets a body":
// two remote joiners, no pre-existing ego, walk the whole
// funnel -- team pick, then spawn request -- into a fresh duel GameHost over a
// real LoopbackLink. Both must be promoted into the ladder's two duelist
// slots, both must actually get a body off their own last-requested spawn,
// and warmup must run out into a live round -- not stall forever.
TEST(GameHostTest, BothDuelJoinersGetBodiesAndTheRoundGoesLive) {
    GameMap const map = makeFlatMap();
    WorldState initial;  // no ego -- the two joiners are the whole ladder
    LoopbackLink link;
    Channel& second_link = link.addClient();
    GameHost host = makeHost(map, initial, link);
    host.setModeRules(rulesFor(ModeKind::k_duel));  // round-based, two duelist slots

    ReliableStream stream_a;
    ReliableStream stream_b;
    std::uint64_t const id_a =
        handshakeWithTeamPick(host, link, link.client(), stream_a, 1, suit::SuitType::k_medium);
    ASSERT_NE(id_a, k_unspawned_agent_id);
    std::uint64_t const id_b =
        handshakeWithTeamPick(host, link, second_link, stream_b, 2, suit::SuitType::k_medium);
    ASSERT_NE(id_b, k_unspawned_agent_id);
    EXPECT_NE(id_a, id_b);
    host.forceReady(id_a);
    std::int64_t client_ticks = 10'000;
    // Each client acks the host's reliable stream every tick, as a real client does.
    auto const ack_both = [&]() {
        ++client_ticks;
        for (auto [stream, channel] :
             {std::pair{&stream_a, &link.client()}, std::pair{&stream_b, &second_link}}) {
            std::vector<std::vector<std::byte>> arrived;
            for (auto& [from, dg] : channel->receive()) stream->unwrap(std::move(dg), &arrived);
            for (std::vector<std::byte>& dg : stream->drainOutgoing(client_ticks)) {
                channel->send(std::move(dg));
            }
        }
    };

    // 10s of warmup (1000 ticks at 100 Hz) plus margin: long enough for both
    // promotions AND for the round to actually begin. A real client sends
    // inputs every tick; this loop must too, or the host's own liveness
    // watchdog (k_client_timeout_ticks, well under 1000) drops both joiners
    // mid-wait and the test would fail for a reason that has nothing to do
    // with the ladder.
    for (int t = 0; t < 1200; ++t) {
        link.client().send(encodeInputs({PlayerControls{}}));
        second_link.send(encodeInputs({PlayerControls{}}));
        link.advance();
        host.poll();
        host.tick();
        ack_both();
    }

    EXPECT_TRUE(hasAgent(host.state(), id_a)) << "the first duelist never got a body";
    EXPECT_TRUE(hasAgent(host.state(), id_b)) << "the second duelist never got a body";
    EXPECT_EQ(host.match().phase, MatchPhase::k_live)
        << "warmup never ended: the ladder never filled both duelist slots";
}

// THE regression for "a killed duelist can enter a spawn/despawn loop that
// draws round after round": once B is
// eliminated, the round must end EXACTLY once (a clean win for the survivor,
// not a draw), and B's respawn -- fed back well away from the survivor, so
// this isolates the ROUND MACHINERY from selectSpawn's separation search --
// must not trigger any further elimination/round-end with no further kill.
TEST(GameHostTest, DuelLoserRespawnsOnceAndTheRoundDoesNotLoop) {
    GameMap const map = makeFlatMap();  // no spawn zones: the request stands as asked
    WorldState initial;                 // no ego -- both duelists are remote joiners
    LoopbackLink link;
    Channel& second_link = link.addClient();
    GameHost host = makeHost(map, initial, link);
    host.setModeRules(rulesFor(ModeKind::k_duel));  // round-based, two duelist slots

    ReliableStream stream_a;
    ReliableStream stream_b;
    std::uint64_t const id_a =
        handshakeWithTeamPick(host, link, link.client(), stream_a, 1, suit::SuitType::k_medium);
    ASSERT_NE(id_a, k_unspawned_agent_id);
    std::uint64_t const id_b =
        handshakeWithTeamPick(host, link, second_link, stream_b, 2, suit::SuitType::k_medium);
    ASSERT_NE(id_b, k_unspawned_agent_id);
    host.forceReady(id_a);
    std::int64_t client_ticks = 10'000;
    // Each client acks the host's reliable stream every tick, as a real client does.
    auto const ack_both = [&]() {
        ++client_ticks;
        for (auto [stream, channel] :
             {std::pair{&stream_a, &link.client()}, std::pair{&stream_b, &second_link}}) {
            std::vector<std::vector<std::byte>> arrived;
            for (auto& [from, dg] : channel->receive()) stream->unwrap(std::move(dg), &arrived);
            for (std::vector<std::byte>& dg : stream->drainOutgoing(client_ticks)) {
                channel->send(std::move(dg));
            }
        }
    };

    for (int t = 0; t < 1200;
         ++t) {  // same warmup margin as BothDuelJoinersGetBodiesAndTheRoundGoesLive
        link.client().send(encodeInputs({PlayerControls{}}));
        second_link.send(encodeInputs({PlayerControls{}}));
        link.advance();
        host.poll();
        host.tick();
        ack_both();
    }
    ASSERT_EQ(host.match().phase, MatchPhase::k_live) << "test setup drifted: never went live";

    auto const find_agent = [&](std::uint64_t id) -> PlayerState const* {
        for (PlayerState const& a : host.state().agents) {
            if (a.spawn.agent_id == id) return &a;
        }
        return nullptr;
    };
    PlayerState const* const survivor_before = find_agent(id_a);
    ASSERT_NE(survivor_before, nullptr);
    double const survivor_x_mm =
        static_cast<double>(toMillimeters(survivor_before->live.body.position.x));
    double const survivor_y_mm =
        static_cast<double>(toMillimeters(survivor_before->live.body.position.y));

    // B dies. The mechanism is irrelevant to the round machinery being tested
    // here -- suicide is the cleanest deterministic trigger the wire protocol
    // already offers (see AJoinersSuicideKillsOnlyItsOwnBodyAndCountsADeath).
    // Sent on B's OWN reliable stream (stream_b, already mid-sequence with the
    // host from its team pick) -- a fresh ReliableStream here would restart
    // sequence numbering from 1 and the host's sub-stream for this peer would
    // see it as a stale duplicate of the team-pick entry, never unwrapping it.
    stream_b.send(encodeSuicideRequest());
    for (std::vector<std::byte>& dg : stream_b.drainOutgoing(10'000))
        second_link.send(std::move(dg));
    link.advance();
    host.poll();
    host.tick();

    int eliminations_of_b = 0;
    int round_ends = 0;
    std::uint32_t const round_index_after_first_kill = host.matchState().round_index;
    auto const tally = [&] {
        for (MatchEventData const& e : host.matchEvents()) {
            if (e.kind == MatchEventKind::k_elimination && e.subject_agent == id_b) {
                ++eliminations_of_b;
            }
            if (e.kind == MatchEventKind::k_round_end) {
                ++round_ends;
                EXPECT_EQ(e.subject_agent, id_a)
                    << "the lone survivor must win the round outright, not draw";
            }
        }
    };
    tally();
    ASSERT_EQ(eliminations_of_b, 1) << "test setup drifted: the suicide never eliminated B";
    ASSERT_EQ(round_ends, 1) << "test setup drifted: the round never ended off B's elimination";
    ASSERT_EQ(host.match().phase, MatchPhase::k_intermission);

    // B keeps re-requesting the same far-away spot every tick it has no body
    // -- exactly a client mashing the picker -- and stops once it lands.
    for (int t = 0; t < 1200; ++t) {
        link.client().send(encodeInputs({PlayerControls{}}));
        second_link.send(encodeInputs({PlayerControls{}}));
        if (find_agent(id_b) == nullptr) {
            second_link.send(encodeSpawnRequest(
                SpawnRequestData{defaultLoadout(suit::SuitType::k_medium),
                                 static_cast<std::int64_t>(survivor_x_mm + 50000.0),
                                 static_cast<std::int64_t>(survivor_y_mm)}));
        }
        link.advance();
        host.poll();
        host.tick();
        tally();
        ack_both();
    }

    EXPECT_EQ(eliminations_of_b, 1)
        << "the loser was eliminated again with no further kill -- the spawn/despawn loop";
    EXPECT_EQ(round_ends, 1) << "the round drew/ended again with no further kill";
    // round_index only advances when a round CONCLUDES (the round end),
    // never when one begins (the round start) -- with no second kill, the second
    // round must still be running, not already scored as a second result.
    EXPECT_EQ(host.matchState().round_index, round_index_after_first_kill)
        << "the round index advanced again with no further kill -- the round drew a second time";
    EXPECT_EQ(host.match().phase, MatchPhase::k_live) << "the round never returned to live play";
    PlayerState const* const survivor_after = find_agent(id_a);
    PlayerState const* const loser_after = find_agent(id_b);
    ASSERT_NE(survivor_after, nullptr);
    ASSERT_NE(loser_after, nullptr) << "the loser never got its body back";
}

// selectSpawn has no enemy-clearance search; the spawn orb
// (AgentLive::vitals.spawn_hold_remaining_ns) protects a fresh spawn instead: an enemy
// reservation does not move a pick at all, so there is no "requesting the survivor's exact spot
// still lands clear" test here. The round-machinery regression above
// (DuelLoserRespawnsOnceAndTheRound DoesNotLoop) still covers the spawn/despawn loop itself.

// "Die and re-pick" over the wire: a joiner's k_suicide_request kills ITS body
// (and nobody else's) through the server's ordinary death path, counting a
// death; the joiner then respawns through the picker like any other death.
TEST(GameHostTest, AJoinersSuicideKillsOnlyItsOwnBodyAndCountsADeath) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);

    std::uint64_t const my_id = handshake(host, link);
    ASSERT_NE(my_id, k_unspawned_agent_id);
    auto const has_body = [&](std::uint64_t id) {
        return std::any_of(host.state().agents.begin(), host.state().agents.end(),
                           [&](PlayerState const& a) { return a.spawn.agent_id == id; });
    };
    ASSERT_TRUE(has_body(my_id));

    ReliableStream peer_stream;
    peer_stream.send(encodeSuicideRequest());
    for (std::vector<std::byte>& dg : peer_stream.drainOutgoing(1)) {
        link.client().send(std::move(dg));
    }
    link.advance();
    host.poll();
    host.tick();

    EXPECT_TRUE(std::ranges::any_of(host.events().deaths, [&](DeathEvent const& d) {
        return d.victim == my_id;
    })) << "the server owns the kill";
    EXPECT_TRUE(has_body(k_ego_agent_id)) << "nobody else dies with it";
    for (ScoreEntryData const& e : host.scores()) {
        if (e.agent_id == my_id) EXPECT_EQ(e.deaths, 1);
        if (e.agent_id == k_ego_agent_id) EXPECT_EQ(e.kills, 0);
    }

    // And the ordinary spawn path brings it back (applied at once past the spawn request limit).
    for (std::int64_t t = 0; t < k_spawn_request_min_interval_ns / k_physics_tick_ns; ++t) {
        link.advance();
        host.poll();
        host.tick();
    }
    link.client().send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 1000, 0}));
    link.advance();
    host.poll();
    host.tick();
    EXPECT_TRUE(has_body(my_id));
}

// Smoke test: a joiner holds throw_held (F) for
// 1s and releases -- the host's next k_game_events batch must carry a k_grenade
// FireEvent owned by the joiner, and a grenade owned by the joiner must
// appear in the host's authoritative world.
TEST(GameHostTest, JoinerThrowDeliversAGrenadeFireEventAndSpawnsItInTheWorld) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;  // lossless, zero latency: the wire framing is the point, not loss
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const& loadout, double x, double y) {
            PlayerState p = makeAgent(x, y, 0);
            p.spawn.suit_type = loadout.suit;
            p.spawn.loadout.weapons = loadout.weapons;
            return p;
        },
        256, 5);

    ReliableStream stream;
    std::uint64_t const my_id = handshake(host, link, &stream);
    ASSERT_NE(my_id, k_unspawned_agent_id);

    std::int64_t const base_ns = toNanos(host.state().tick);
    GameClient shooter_client(map, my_id, host.state(), 256);
    bool grenade_fire_delivered = false;
    bool grenade_in_world = false;

    // Hold F (throw_held) for 1s (100 ticks -- well past k_arm_spinup_ns's
    // 500ms), then release: the release tick is what launches the throw.
    constexpr int k_hold_ticks = 100;
    constexpr int k_ticks = k_hold_ticks + 60;  // margin for the event cadence to deliver it
    for (int t = 1; t <= k_ticks; ++t) {
        link.advance();
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : link.client().receive()) stream.unwrap(std::move(dg), &inner);
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) != MessageType::k_game_events) continue;
            for (NetGameEvent const& ev : decodeGameEvents(dg)) {
                if (ev.owner == my_id && ev.kind == NetEventKind::k_fire &&
                    weapon::projectile(ev.weapon) == weapon::ProjectileType::k_grenade) {
                    grenade_fire_delivered = true;
                }
            }
        }
        for (std::vector<std::byte>& out : stream.drainOutgoing(1000 + t)) {
            link.client().send(std::move(out));
        }

        PlayerInputState in;
        in.controls.tick = tickFromNanos(base_ns + static_cast<std::int64_t>(t) * 10'000'000);
        in.intents.throw_held = t <= k_hold_ticks;
        in.controls.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 5000 * mm};
        sendPredicted(shooter_client, in, link.client());

        host.poll();
        host.tick();

        for (ProjectileState const& p : host.state().projectiles) {
            if (p.spawn.owner == my_id && projectileBody(p) == weapon::ProjectileType::k_grenade)
                grenade_in_world = true;
        }
    }

    EXPECT_TRUE(grenade_fire_delivered)
        << "the host's k_game_events never delivered the joiner's grenade FireEvent";
    EXPECT_TRUE(grenade_in_world) << "no grenade owned by the joiner appeared in the host's world";
}

// The host's own suicide takes the same authoritative path (no local body
// removal), leaving its joiner untouched.
TEST(GameHostTest, HostSuicideKillsItsEgoThroughTheSameServerPath) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    std::uint64_t const my_id = handshake(host, link);
    ASSERT_NE(my_id, k_unspawned_agent_id);

    ASSERT_TRUE(host.killLocal());
    EXPECT_FALSE(host.killLocal()) << "already dying";
    host.tick();

    auto const has_body = [&](std::uint64_t id) {
        return std::any_of(host.state().agents.begin(), host.state().agents.end(),
                           [&](PlayerState const& a) { return a.spawn.agent_id == id; });
    };
    EXPECT_FALSE(has_body(k_ego_agent_id));
    EXPECT_TRUE(has_body(my_id));
    for (ScoreEntryData const& e : host.scores()) {
        if (e.agent_id == k_ego_agent_id) EXPECT_EQ(e.deaths, 1);
    }
}

// Smoke test: a map-authored play_bounds confines a real joiner's
// authoritative position through the whole host/tick/stepWorld path (not just the direct step()
// call physics_world_test.cc exercises), holding it inside the rectangle while the map's own
// (much larger) extent stays far out of reach.
TEST(GameHostTest, PlayBoundsConfinesTheJoinerThroughTheWholeHostPath) {
    GameMap map = makeFlatMap();                                           // 2000m x 2000m extent
    map.play_bounds = PlayBoundsMm{-20000.0, 20000.0, -20000.0, 20000.0};  // a 40m box inside it
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const& loadout, double x, double y) {
            PlayerState p = makeAgent(x, y, 0);
            p.spawn.suit_type = loadout.suit;
            p.spawn.loadout.weapons = loadout.weapons;
            return p;
        },
        256, 5);

    std::uint64_t const my_id = handshake(host, link);
    ASSERT_NE(my_id, k_unspawned_agent_id);

    std::int64_t const base = toNanos(host.state().tick);
    double last_x_mm = 0.0;
    for (int t = 0; t < 300; ++t) {  // 3s at 100Hz, held +x
        PlayerInputState input;
        input.controls.tick = tickFromNanos(base + static_cast<std::int64_t>(t + 1) * 10'000'000);
        input.controls.move_right = true;
        link.client().send(encodeInputs({input.controls}));
        link.advance();
        host.poll();
        host.tick();

        for (PlayerState const& agent : host.state().agents) {
            if (agent.spawn.agent_id != my_id) continue;
            last_x_mm = static_cast<double>(toMillimeters(agent.live.body.position.x));
            EXPECT_LE(last_x_mm, 20000.0 + 1e-6) << "tick " << t;
        }
    }
    EXPECT_GT(last_x_mm, 15000.0)
        << "the joiner never got close to the play_bounds wall -- this test proves nothing";
}

// Smoke test, other half: a round already in flight ignores an authored
// play_bounds entirely -- through the same whole host/tick/stepProjectile path -- crossing straight
// through the inset rectangle that stops a suit dead.
TEST(GameHostTest, PlayBoundsNeverStopsAnInFlightProjectile) {
    GameMap map = makeFlatMap();                                           // 2000m x 2000m extent
    map.play_bounds = PlayBoundsMm{-20000.0, 20000.0, -20000.0, 20000.0};  // a 40m box inside it
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    ProjectileState round;
    round.spawn.owner = k_ego_agent_id;
    round.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    round.live.position = Vec3Point<ExactLength>{19000 * mm, 0 * mm, 5000 * mm};
    round.live.prev_position = round.live.position;
    round.live.velocity =
        Vec3<ExactSpeed>{800'000 * mm / s, 0 * mm / s, 0 * mm / s};  // crosses in <1 tick
    initial.projectiles = {round};

    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);

    bool crossed_the_inset_bound = false;
    for (int t = 0; t < 5 && !crossed_the_inset_bound; ++t) {
        host.tick();
        for (ProjectileState const& p : host.state().projectiles) {
            if (p.spawn.owner == k_ego_agent_id && toMillimeters(p.live.position.x) > 20000.0) {
                crossed_the_inset_bound = true;
            }
        }
    }
    EXPECT_TRUE(crossed_the_inset_bound)
        << "the seeded round never crossed the play_bounds wall -- this test proves nothing";
}

// -- The designated smoke test -----------------------------

// Two joiners over a LoopbackLink on the 3-slice fixture in slice wars, both spawn-requesting at
// (0, 0): both bodies land inside their own team's spawn zone of zones[1] (the initial front,
// spawn_zones[2]/[3]); a kill (the ordinary suicide path, GameServer::killAgent, on team 2's
// duelist) moves the front and the same tick gives both held bodies at their SAME last request,
// now in zones[2]'s spawn zones (spawn_zones[4]/[5]); and the live owners the whole way ride the
// k_match_state broadcast a real client reads.
TEST(GameHostTest,
     SliceWarsSmokeBothJoinersSpawnInTheFrontAKillMovesItAndZoneOwnersRideMatchState) {
    GameMap const map = sliceWarsValidMap();
    WorldState initial;  // no ego -- both duelists are remote joiners
    initial.rules.constraint =
        freeHeading();  // duelists move along both x (team) and y (the front)
    LoopbackLink link;
    Channel& second_link = link.addClient();
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const& loadout, double x, double y) {
            PlayerState p = makeAgent(x, 0.0, 0);
            p.live.body.position.y = exactLengthFromMm(std::llround(y));
            p.live.body.prev_position = p.live.body.position;
            p.spawn.suit_type = loadout.suit;
            p.spawn.loadout.weapons = loadout.weapons;
            return p;
        },
        256, 5);
    ModeRules rules = rulesFor(ModeKind::k_slice_wars);
    rules.warmup_s = 0;
    rules.intermission_s = 0;
    host.setModeRules(rules);

    TestClient client_a{&link.client()};
    TestClient client_b{&second_link};
    client_a.agent_id = handshakeWithTeamPick(host, link, *client_a.link, client_a.stream, 1);
    ASSERT_NE(client_a.agent_id, k_unspawned_agent_id);
    client_b.agent_id = handshakeWithTeamPick(host, link, *client_b.link, client_b.stream, 2);
    ASSERT_NE(client_b.agent_id, k_unspawned_agent_id);
    EXPECT_NE(client_a.agent_id, client_b.agent_id);

    auto const position_of = [&](std::uint64_t id) -> std::optional<Vec3Point<ExactLength>> {
        for (PlayerState const& a : host.state().agents) {
            if (a.spawn.agent_id == id) return a.live.body.position;
        }
        return std::nullopt;
    };
    auto const pump_until_both_have_bodies = [&](int max_ticks) {
        for (int t = 0; t < max_ticks && (!position_of(client_a.agent_id).has_value() ||
                                          !position_of(client_b.agent_id).has_value());
             ++t) {
            link.client().send(encodeInputs({PlayerControls{}}));
            second_link.send(encodeInputs({PlayerControls{}}));
            link.advance();
            host.poll();
            host.tick();
            pumpClient(client_a);
            pumpClient(client_b);
        }
    };

    pump_until_both_have_bodies(60);
    std::optional<Vec3Point<ExactLength>> pos_a = position_of(client_a.agent_id);
    std::optional<Vec3Point<ExactLength>> pos_b = position_of(client_b.agent_id);
    ASSERT_TRUE(pos_a.has_value()) << "the first duelist never got a body";
    ASSERT_TRUE(pos_b.has_value()) << "the second duelist never got a body";
    EXPECT_TRUE(pointInPlanShape(map, map.spawn_zones[2].footprint, toMillimeters(pos_a->x),
                                 toMillimeters(pos_a->y)))
        << "team 1 must land in zones[1]'s own spawn zone (the initial front)";
    EXPECT_TRUE(pointInPlanShape(map, map.spawn_zones[3].footprint, toMillimeters(pos_b->x),
                                 toMillimeters(pos_b->y)))
        << "team 2 must land in zones[1]'s own spawn zone (the initial front)";
    host.forceReady(client_a.agent_id);
    for (int t = 0; t < 400 && host.match().phase != MatchPhase::k_live; ++t) {
        link.client().send(encodeInputs({PlayerControls{}}));
        second_link.send(encodeInputs({PlayerControls{}}));
        link.advance();
        host.poll();
        host.tick();
        pumpClient(client_a);
        pumpClient(client_b);
    }
    ASSERT_EQ(host.match().phase, MatchPhase::k_live);

    // Team 2's duelist dies -- through the ordinary suicide path (GameServer::killAgent) -- so
    // team 1 wins the round, moving the front toward zones[2]; the round end takes the winner's
    // body and gives it a held round-end-respawn body, the loser gets its held death-respawn body.
    client_b.stream.send(encodeSuicideRequest());
    for (int t = 0; t < 10; ++t) {
        link.advance();
        host.poll();
        host.tick();
        pumpClient(client_a);
        pumpClient(client_b);
    }
    EXPECT_TRUE(position_of(client_a.agent_id).has_value())
        << "the winner gets a held body back at every slice-wars round end";
    EXPECT_TRUE(position_of(client_b.agent_id).has_value());

    // Both held bodies stand at their SAME last request, placed under the moved front.
    pos_a = position_of(client_a.agent_id);
    pos_b = position_of(client_b.agent_id);
    ASSERT_TRUE(pos_a.has_value()) << "the first duelist has no body after the round end";
    ASSERT_TRUE(pos_b.has_value()) << "the second duelist has no body after the round end";
    EXPECT_TRUE(pointInPlanShape(map, map.spawn_zones[4].footprint, toMillimeters(pos_a->x),
                                 toMillimeters(pos_a->y)))
        << "team 1 must now land in zones[2]'s own spawn zone (the new front)";
    EXPECT_TRUE(pointInPlanShape(map, map.spawn_zones[5].footprint, toMillimeters(pos_b->x),
                                 toMillimeters(pos_b->y)))
        << "team 2 must now land in zones[2]'s own spawn zone (the new front)";

    // The live owners ride k_match_state the whole way through -- closed everywhere but the new
    // front (zones[2]) once it has moved.
    for (int t = 0;
         t < 300 && (!client_a.match_state.has_value() ||
                     client_a.match_state->zone_owners != std::vector<std::uint8_t>{255, 255, 0});
         ++t) {
        link.advance();
        host.poll();
        host.tick();
        pumpClient(client_a);
    }
    ASSERT_TRUE(client_a.match_state.has_value()) << "no k_match_state ever arrived";
    EXPECT_EQ(client_a.match_state->zone_owners, (std::vector<std::uint8_t>{255, 255, 0}));
}

// Every k_game_events batch carries the host's map generation, and a
// map change raises it, so a client can drop a batch produced before the change.
TEST(GameHostTest, GameEventBatchesAfterAMapChangeCarryAHigherGeneration) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    PlayerState ego = makeAgent(0.0, 0.0, k_ego_agent_id);
    initial.agents = {ego};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    ReliableStream stream;
    ASSERT_NE(handshake(host, link, &stream), k_unspawned_agent_id);

    std::int64_t now = 1000;
    auto fire_and_collect = [&](int ticks) {
        std::vector<std::uint32_t> generations;
        for (int t = 0; t < ticks; ++t) {
            PlayerInputState in;
            in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
            in.controls.fire_held = true;
            in.intents.fire_pressed = true;
            in.controls.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 3000 * mm};
            host.setLocalInput(in);
            link.advance();
            host.poll();
            host.tick();
            std::vector<std::vector<std::byte>> inner;
            for (auto& [from, dg] : link.client().receive()) stream.unwrap(std::move(dg), &inner);
            for (std::vector<std::byte>& out : stream.drainOutgoing(++now)) {
                link.client().send(std::move(out));
            }
            for (std::vector<std::byte> const& dg : inner) {
                if (messageType(dg) != MessageType::k_game_events) continue;
                if (!decodeGameEvents(dg).empty()) {
                    generations.push_back(decodeGameEventsMapGeneration(dg));
                }
            }
        }
        return generations;
    };
    std::vector<std::uint32_t> const before = fire_and_collect(60);
    ASSERT_FALSE(before.empty()) << "test setup: the host's shots produced no event batch";

    host.changeMap("flat", map, initial);
    std::vector<std::uint32_t> const after = fire_and_collect(60);
    ASSERT_FALSE(after.empty()) << "no event batch reached the joiner after the map change";
    std::uint32_t const old_max = *std::max_element(before.begin(), before.end());
    EXPECT_GT(*std::min_element(after.begin(), after.end()), old_max);
}

// --- held-until-release re-spawns and k_spawn_release
// ------------------------------

constexpr std::int64_t k_factory_hold_ns = 3 * k_physics_tick_ns;

// A host whose spawn factory gives every body a short hold, as the real factory does.
GameHost makeHoldingHost(GameMap const& map, WorldState initial, LoopbackLink& link) {
    return GameHost(
        map, std::move(initial), &link.server(),
        [](Loadout const&, double x, double y) {
            PlayerState p = makeAgent(x, y, 0);
            p.live.vitals.spawn_hold_remaining_ns = k_factory_hold_ns * ns;
            return p;
        },
        256, 5);
}

PlayerState const* agentIn(WorldState const& world, std::uint64_t id) {
    for (PlayerState const& a : world.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

// Like handshakeOn, but the spawn request sent after the first Welcome is `request`; the
// joiner's reliable stream is pumped throughout.
std::uint64_t handshakeRequesting(GameHost& host, LoopbackLink& link, Channel& client,
                                  ReliableStream& reliable, SpawnRequestData const& request) {
    client.send(encodeHello());
    std::uint64_t my_id = k_unspawned_agent_id;
    std::int64_t ticks = 0;
    for (int t = 0; t < 200 && my_id == k_unspawned_agent_id; ++t) {
        link.advance();
        host.poll();
        host.tick();
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : client.receive()) reliable.unwrap(std::move(dg), &inner);
        for (std::vector<std::byte>& out : reliable.drainOutgoing(++ticks))
            client.send(std::move(out));
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id == k_unspawned_agent_id) {
                client.send(encodeSpawnRequest(request));
            } else {
                my_id = id;
            }
        }
    }
    return my_id;
}

void runTicks(GameHost& host, LoopbackLink& link, int ticks) {
    for (int t = 0; t < ticks; ++t) {
        link.advance();
        host.poll();
        host.tick();
    }
}

void sendReliable(ReliableStream& stream, Channel& client, std::vector<std::byte> message) {
    stream.send(std::move(message));
    for (std::vector<std::byte>& dg : stream.drainOutgoing(100'000)) client.send(std::move(dg));
}

// Kills the joiner's live body and runs the host past the spawn request limit, so its next
// spawn request respawns it at once.
void killForRespawn(GameHost& host, LoopbackLink& link, ReliableStream& stream, Channel& client) {
    sendReliable(stream, client, encodeSuicideRequest());
    runTicks(host, link, static_cast<int>(k_spawn_request_min_interval_ns / k_physics_tick_ns));
}

SpawnRequestData holdingRequest(std::int64_t x_mm) {
    SpawnRequestData request{defaultLoadout(suit::SuitType::k_light), x_mm, 0};
    request.hold_until_release = true;
    return request;
}

// Held (hold above 0, flag set) well past the factory's hold.
void expectHeldUntilRelease(WorldState const& world, std::uint64_t id) {
    PlayerState const* a = agentIn(world, id);
    ASSERT_NE(a, nullptr) << id;
    EXPECT_TRUE(a->spawn.hold_until_release) << id;
    EXPECT_GT(a->live.vitals.spawn_hold_remaining_ns, 0 * ns) << id;
}

TEST(GameHostSpawnHoldTest, AFirstSpawnNeverHoldsUntilRelease) {
    GameMap const map = makeFlatMap();
    LoopbackLink link;
    GameHost host = makeHoldingHost(map, WorldState{}, link);
    ReliableStream stream;
    std::uint64_t const id =
        handshakeRequesting(host, link, link.client(), stream, holdingRequest(0));
    ASSERT_NE(id, k_unspawned_agent_id);
    runTicks(host, link, 20);
    PlayerState const* a = agentIn(host.state(), id);
    ASSERT_NE(a, nullptr);
    EXPECT_FALSE(a->spawn.hold_until_release);
    EXPECT_EQ(a->live.vitals.spawn_hold_remaining_ns, 0 * ns);
}

TEST(GameHostSpawnHoldTest, AJoinersReSpawnStampsTheFlagFromTheRequest) {
    GameMap const map = makeFlatMap();
    LoopbackLink link;
    GameHost host = makeHoldingHost(map, WorldState{}, link);
    ReliableStream stream;
    std::uint64_t const id =
        handshakeRequesting(host, link, link.client(), stream,
                            SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0});
    ASSERT_NE(id, k_unspawned_agent_id);
    runTicks(host, link, 10);

    killForRespawn(host, link, stream, link.client());
    link.client().send(encodeSpawnRequest(holdingRequest(2000)));
    runTicks(host, link, 30);
    expectHeldUntilRelease(host.state(), id);

    // A re-spawn without the flag is an ordinary held spawn that runs out.
    link.client().send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 1000, 0}));
    runTicks(host, link, 30);
    PlayerState const* a = agentIn(host.state(), id);
    ASSERT_NE(a, nullptr);
    EXPECT_FALSE(a->spawn.hold_until_release);
    EXPECT_EQ(a->live.vitals.spawn_hold_remaining_ns, 0 * ns);
}

TEST(GameHostSpawnHoldTest, AJoinersReleaseFreesItsOwnBodyOnly) {
    GameMap const map = makeFlatMap();
    LoopbackLink link;
    Channel& second_link = link.addClient();
    GameHost host = makeHoldingHost(map, WorldState{}, link);
    ReliableStream stream_a;
    ReliableStream stream_b;
    SpawnRequestData const plain{defaultLoadout(suit::SuitType::k_light), 0, 0};
    std::uint64_t const id_a = handshakeRequesting(host, link, link.client(), stream_a, plain);
    std::uint64_t const id_b = handshakeRequesting(host, link, second_link, stream_b, plain);
    ASSERT_NE(id_a, k_unspawned_agent_id);
    ASSERT_NE(id_b, k_unspawned_agent_id);

    killForRespawn(host, link, stream_a, link.client());
    killForRespawn(host, link, stream_b, second_link);
    link.client().send(encodeSpawnRequest(holdingRequest(-3000)));
    second_link.send(encodeSpawnRequest(holdingRequest(3000)));
    runTicks(host, link, 30);
    expectHeldUntilRelease(host.state(), id_a);
    expectHeldUntilRelease(host.state(), id_b);

    sendReliable(stream_a, link.client(), encodeSpawnRelease());
    runTicks(host, link, 10);
    PlayerState const* a = agentIn(host.state(), id_a);
    ASSERT_NE(a, nullptr);
    EXPECT_FALSE(a->spawn.hold_until_release);
    EXPECT_EQ(a->live.vitals.spawn_hold_remaining_ns, 0 * ns) << "the sender is live";
    expectHeldUntilRelease(host.state(), id_b);
}

TEST(GameHostSpawnHoldTest, AReleaseFromAPeerWithoutAnAgentDoesNothing) {
    GameMap const map = makeFlatMap();
    LoopbackLink link;
    Channel& idle_link = link.addClient();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    GameHost host = makeHoldingHost(map, initial, link);
    ReliableStream stream_a;
    std::uint64_t const id_a =
        handshakeRequesting(host, link, link.client(), stream_a,
                            SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0});
    ASSERT_NE(id_a, k_unspawned_agent_id);
    killForRespawn(host, link, stream_a, link.client());
    link.client().send(encodeSpawnRequest(holdingRequest(-3000)));
    PlayerState ego = makeAgent(3000.0, 5000.0, k_ego_agent_id);
    ego.live.vitals.spawn_hold_remaining_ns = k_factory_hold_ns * ns;
    ego.spawn.hold_until_release = true;
    host.respawnLocal(ego, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false);
    runTicks(host, link, 30);
    expectHeldUntilRelease(host.state(), id_a);
    expectHeldUntilRelease(host.state(), k_ego_agent_id);

    // A peer that said Hello and never spawned.
    idle_link.send(encodeHello());
    runTicks(host, link, 5);
    ReliableStream idle_stream;
    sendReliable(idle_stream, idle_link, encodeSpawnRelease());
    runTicks(host, link, 10);
    expectHeldUntilRelease(host.state(), id_a);
    expectHeldUntilRelease(host.state(), k_ego_agent_id);
}

TEST(GameHostSpawnHoldTest, TheHostsOwnReleaseFreesTheEgoOnce) {
    GameMap const map = makeFlatMap();
    LoopbackLink link;
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    GameHost host = makeHoldingHost(map, initial, link);
    EXPECT_FALSE(host.releaseLocalSpawnHold()) << "a live ego is not held until release";

    PlayerState ego = makeAgent(1000.0, 5000.0, k_ego_agent_id);
    ego.live.vitals.spawn_hold_remaining_ns = k_factory_hold_ns * ns;
    ego.spawn.hold_until_release = true;
    host.respawnLocal(ego, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false);
    runTicks(host, link, 30);
    expectHeldUntilRelease(host.state(), k_ego_agent_id);

    EXPECT_TRUE(host.releaseLocalSpawnHold());
    EXPECT_FALSE(host.releaseLocalSpawnHold());
    runTicks(host, link, 2);
    PlayerState const* a = agentIn(host.state(), k_ego_agent_id);
    ASSERT_NE(a, nullptr);
    EXPECT_EQ(a->live.vitals.spawn_hold_remaining_ns, 0 * ns);
}

// respawnLocal on a point a same-side reservation blocks rebuilds the ego at the relocated point
// through the factory and keeps the request's hold_until_release.
TEST(GameHostSpawnHoldTest, ARelocatedHostRespawnKeepsHoldUntilRelease) {
    GameMap const map = makeFlatMap();  // no zones: only the reservation relocates
    LoopbackLink link;
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    GameHost host = makeHoldingHost(map, initial, link);
    constexpr double k_min_mm = 4000.0;
    host.setSpawnReservationDistance(k_min_mm / 1000.0);
    ReliableStream stream;
    std::uint64_t const joiner_id =
        handshakeRequesting(host, link, link.client(), stream,
                            SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0});
    ASSERT_NE(joiner_id, k_unspawned_agent_id);

    // Teamless host and joiner are the same side, so the joiner's (0, 0) blocks the ego's pick.
    PlayerState ego = makeAgent(0.0, 0.0, k_ego_agent_id);
    ego.live.vitals.spawn_hold_remaining_ns = k_factory_hold_ns * ns;
    ego.spawn.hold_until_release = true;
    host.respawnLocal(ego, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false);
    std::optional<SpawnMarkerData> ego_marker;
    for (SpawnMarkerEntryData const& m : host.spawnMarkers()) {
        if (m.agent_id == k_ego_agent_id) ego_marker = m.marker;
    }
    ASSERT_TRUE(ego_marker.has_value());
    double const dx = static_cast<double>(ego_marker->x_mm);
    double const dy = static_cast<double>(ego_marker->y_mm);
    ASSERT_GE(dx * dx + dy * dy, k_min_mm * k_min_mm) << "setup: the ego's pick is relocated";

    runTicks(host, link, 30);
    expectHeldUntilRelease(host.state(), k_ego_agent_id);
    PlayerState const* a = agentIn(host.state(), k_ego_agent_id);
    ASSERT_NE(a, nullptr);
    EXPECT_EQ(toMillimeters(a->live.body.position.x), ego_marker->x_mm)
        << "the body is rebuilt at the relocated point";
}

// --- Voice lines -----------------------------------------------------------

// One joiner as the voice tests see it: its endpoint, reliable stream, id, and the voice lines
// and chat lines it received.
struct VoiceJoiner {
    Channel* link = nullptr;
    ReliableStream stream;
    std::int64_t now_ticks = 0;
    std::uint64_t agent_id = k_unspawned_agent_id;
    std::vector<VoiceDelivery> voice;
    std::vector<ChatLine> chat;
};

void pumpVoiceJoiner(VoiceJoiner& joiner) {
    std::vector<std::vector<std::byte>> inner;
    for (auto& [from, dg] : joiner.link->receive()) {
        try {
            joiner.stream.unwrap(std::move(dg), &inner);
        } catch (std::exception const&) {
        }
    }
    for (std::vector<std::byte> const& dg : inner) {
        if (messageType(dg) == MessageType::k_voice_line)
            joiner.voice.push_back(decodeVoiceLine(dg));
        if (messageType(dg) == MessageType::k_chat_line) joiner.chat.push_back(decodeChatLine(dg));
    }
    for (std::vector<std::byte>& out : joiner.stream.drainOutgoing(++joiner.now_ticks)) {
        joiner.link->send(std::move(out));
    }
}

constexpr VoiceCall k_voice_all{VoiceLineId::k_shazbot, VoiceAudience::k_all,
                                VoicePlacement::k_radio};
constexpr VoiceCall k_voice_nearby{VoiceLineId::k_shazbot, VoiceAudience::k_nearby,
                                   VoicePlacement::k_positional};

// A host whose ego stands at the origin's row and whose joiners spawn, in join order, next to the
// ego (`near`) and three hearing radii away (`far`), ignoring the spawn point.
struct VoiceSession {
    LoopbackLink link;
    int spawns = 0;
    GameHost host;
    VoiceJoiner near;
    VoiceJoiner far;

    explicit VoiceSession(bool listen_host) : VoiceSession(listen_host, listen_host) {}

    // `ego_body`: whether the world holds the host's ego, independent of whether it plays.
    VoiceSession(bool listen_host, bool ego_body)
        : host(
              makeFlatMap(), egoWorld(ego_body), &link.server(),
              [this](Loadout const&, double, double) {
                  double const x = spawns++ == 0
                                       ? 1'000.0
                                       : 3.0 * static_cast<double>(k_voice_hearing_radius_mm);
                  return makeAgent(x, 5'000.0, 0);
              },
              256, 5) {
        host.configureServerInfo("voice", "maps/ubdev_testbed.map.ubd", 8, listen_host);
        near.link = &link.client();
        far.link = &link.addClient();
        near.agent_id = handshakeOn(host, link, *near.link, &near.stream);
        far.agent_id = handshakeOn(host, link, *far.link, &far.stream);
        pump(4);
        near.voice.clear();
        far.voice.clear();
        near.chat.clear();
        far.chat.clear();
        (void)host.takeLocalVoiceLines();
        (void)host.takeLocalChat();
    }

    static WorldState egoWorld(bool ego_body) {
        WorldState initial;
        if (ego_body) initial.agents = {makeAgent(0.0, 5'000.0, k_ego_agent_id)};
        return initial;
    }

    void pump(int ticks) {
        for (int i = 0; i < ticks; ++i) {
            link.advance();
            host.poll();
            host.tick();
            link.advance();
            pumpVoiceJoiner(near);
            pumpVoiceJoiner(far);
        }
    }
};

TEST(GameHostVoiceTest, AnAllCallReachesEveryJoinerOnceAndTheListenHostsEgo) {
    VoiceSession s(/*listen_host=*/true);
    ASSERT_NE(s.near.agent_id, k_unspawned_agent_id);
    ASSERT_NE(s.far.agent_id, k_unspawned_agent_id);
    s.host.postLocalVoiceCall(k_voice_all);
    s.pump(6);
    VoiceDelivery const expected{k_ego_agent_id, k_voice_all};
    EXPECT_EQ(s.near.voice, std::vector<VoiceDelivery>{expected});
    EXPECT_EQ(s.far.voice, std::vector<VoiceDelivery>{expected});
    EXPECT_EQ(s.host.takeLocalVoiceLines(), std::vector<VoiceDelivery>{expected});
    EXPECT_TRUE(s.host.takeLocalVoiceLines().empty()) << "drained";
}

TEST(GameHostVoiceTest, ADedicatedServerQueuesNoLocalVoiceLine) {
    VoiceSession s(/*listen_host=*/false);
    ASSERT_NE(s.near.agent_id, k_unspawned_agent_id);
    s.host.routeVoiceCall(s.near.agent_id, k_voice_all);
    s.pump(6);
    EXPECT_EQ(s.near.voice.size(), 1u);
    EXPECT_EQ(s.far.voice.size(), 1u);
    EXPECT_TRUE(s.host.takeLocalVoiceLines().empty());
}

TEST(GameHostVoiceTest, ANearbyCallReachesTheNearJoinerOnly) {
    VoiceSession s(/*listen_host=*/true);
    ASSERT_NE(s.near.agent_id, k_unspawned_agent_id);
    ASSERT_NE(s.far.agent_id, k_unspawned_agent_id);
    s.host.postLocalVoiceCall(k_voice_nearby);
    s.pump(6);
    EXPECT_EQ(s.near.voice.size(), 1u);
    EXPECT_TRUE(s.far.voice.empty());
    EXPECT_EQ(s.host.takeLocalVoiceLines().size(), 1u) << "the speaker hears itself";
}

TEST(GameHostVoiceTest, ADroppedCallSendsNothing) {
    VoiceSession s(/*listen_host=*/true);
    s.host.requestLocalSpectate();  // a spectator's call is refused
    s.host.postLocalVoiceCall(k_voice_all);
    s.pump(6);
    EXPECT_TRUE(s.near.voice.empty());
    EXPECT_TRUE(s.far.voice.empty());
    EXPECT_TRUE(s.host.takeLocalVoiceLines().empty());
    EXPECT_TRUE(s.host.takeLocalChat().empty());
}

TEST(GameHostVoiceTest, ARateLimitedCallTellsOnlyTheSpeakerAndSendsNoLine) {
    VoiceSession s(/*listen_host=*/true);
    ASSERT_NE(s.near.agent_id, k_unspawned_agent_id);
    for (std::size_t i = 0; i < k_voice_rate_max_lines; ++i) {
        s.host.routeVoiceCall(s.near.agent_id, k_voice_all);
    }
    s.pump(6);
    ASSERT_EQ(s.far.voice.size(), k_voice_rate_max_lines);
    s.near.voice.clear();
    s.far.voice.clear();
    s.near.chat.clear();
    s.far.chat.clear();
    (void)s.host.takeLocalVoiceLines();
    (void)s.host.takeLocalChat();

    s.host.routeVoiceCall(s.near.agent_id, k_voice_all);
    s.pump(6);
    EXPECT_TRUE(s.near.voice.empty());
    EXPECT_TRUE(s.far.voice.empty());
    EXPECT_TRUE(s.host.takeLocalVoiceLines().empty());
    ASSERT_EQ(s.near.chat.size(), 1u);
    EXPECT_EQ(s.near.chat[0].from_agent, k_server_chat_agent_id);
    EXPECT_TRUE(s.far.chat.empty());
    EXPECT_TRUE(s.host.takeLocalChat().empty());
}

TEST(GameHostVoiceTest, AJoinersVoiceCallRoutesUnderItsOwnAgentId) {
    VoiceSession s(/*listen_host=*/true);
    ASSERT_NE(s.near.agent_id, k_unspawned_agent_id);
    s.near.stream.send(encodeVoiceCall(k_voice_all));
    s.pump(8);
    VoiceDelivery const expected{s.near.agent_id, k_voice_all};
    EXPECT_EQ(s.far.voice, std::vector<VoiceDelivery>{expected});
    EXPECT_EQ(s.near.voice, std::vector<VoiceDelivery>{expected});
    EXPECT_EQ(s.host.takeLocalVoiceLines(), std::vector<VoiceDelivery>{expected});
}

TEST(GameHostVoiceTest, AJoinerWithoutAnAgentIdIsIgnored) {
    VoiceSession s(/*listen_host=*/true);
    VoiceJoiner lurker;
    lurker.link = &s.link.addClient();
    lurker.link->send(encodeHello());  // never asks to spawn: no agent id
    s.pump(4);
    lurker.stream.send(encodeVoiceCall(k_voice_all));
    for (std::vector<std::byte>& out : lurker.stream.drainOutgoing(++lurker.now_ticks)) {
        lurker.link->send(std::move(out));
    }
    s.pump(6);
    EXPECT_TRUE(s.near.voice.empty());
    EXPECT_TRUE(s.far.voice.empty());
    EXPECT_TRUE(s.host.takeLocalVoiceLines().empty());
}

std::vector<VoiceDelivery> fedVoiceLines(GameHost& host) {
    std::vector<VoiceDelivery> out;
    for (std::vector<std::byte> const& dg : host.takeRecordFeed()) {
        if (messageType(dg) == MessageType::k_voice_line) out.push_back(decodeVoiceLine(dg));
    }
    return out;
}

void startRecordFeed(GameHost& host) {
    host.setRecordFeed(true);
    (void)host.takeRecordFeed();
}

TEST(GameHostVoiceRecordFeedTest, AJoinersSaidCallIsFedOnceAsItsEncodedVoiceLine) {
    VoiceSession s(/*listen_host=*/true);
    ASSERT_NE(s.near.agent_id, k_unspawned_agent_id);
    startRecordFeed(s.host);
    s.near.stream.send(encodeVoiceCall(k_voice_all));
    s.pump(8);
    ASSERT_EQ(s.far.voice.size(), 1u) << "test setup: the call was not said";
    std::vector<std::vector<std::byte>> lines;
    for (std::vector<std::byte> const& dg : s.host.takeRecordFeed()) {
        if (messageType(dg) == MessageType::k_voice_line) lines.push_back(dg);
    }
    ASSERT_EQ(lines.size(), 1u);
    EXPECT_EQ(lines[0], encodeVoiceLine(VoiceDelivery{s.near.agent_id, k_voice_all}));
}

TEST(GameHostVoiceRecordFeedTest, TheHostsOwnCallIsFedWhenTheHostDoesNotPlay) {
    VoiceSession s(/*listen_host=*/false, /*ego_body=*/true);
    startRecordFeed(s.host);
    s.host.postLocalVoiceCall(k_voice_all);
    s.pump(6);
    EXPECT_TRUE(s.host.takeLocalVoiceLines().empty());
    EXPECT_EQ(fedVoiceLines(s.host),
              (std::vector<VoiceDelivery>{VoiceDelivery{k_ego_agent_id, k_voice_all}}));
}

TEST(GameHostVoiceRecordFeedTest, ATeamCallWithNoRecipientIsStillFedOnce) {
    LoopbackLink link;
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5'000.0, k_ego_agent_id)};
    GameHost host(
        makeFlatMap(), std::move(initial), &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.configureServerInfo("voice", "maps/ubdev_testbed.map.ubd", 8,
                             /*local_player_is_playing=*/false);
    host.tick();
    startRecordFeed(host);
    VoiceCall const team{VoiceLineId::k_shazbot, VoiceAudience::k_team, VoicePlacement::k_radio};
    host.postLocalVoiceCall(team);
    host.tick();
    EXPECT_TRUE(host.takeLocalVoiceLines().empty()) << "no one hears it";
    EXPECT_EQ(fedVoiceLines(host),
              (std::vector<VoiceDelivery>{VoiceDelivery{k_ego_agent_id, team}}));
}

TEST(GameHostVoiceRecordFeedTest, AMutedSpeakersCallIsNotFed) {
    VoiceSession s(/*listen_host=*/true);
    ASSERT_NE(s.near.agent_id, k_unspawned_agent_id);
    ASSERT_TRUE(s.host.setMuted(s.near.agent_id, true));
    startRecordFeed(s.host);
    s.host.routeVoiceCall(s.near.agent_id, k_voice_all);
    s.pump(6);
    EXPECT_TRUE(s.far.voice.empty()) << "test setup: the call was said";
    EXPECT_TRUE(fedVoiceLines(s.host).empty());
}

TEST(GameHostVoiceRecordFeedTest, ASpectatorsRefusedCallIsNotFed) {
    VoiceSession s(/*listen_host=*/true);
    s.host.requestLocalSpectate();
    s.pump(2);
    startRecordFeed(s.host);
    s.host.postLocalVoiceCall(k_voice_all);
    s.pump(6);
    EXPECT_TRUE(s.far.voice.empty()) << "test setup: the call was said";
    EXPECT_TRUE(fedVoiceLines(s.host).empty());
}

TEST(GameHostVoiceRecordFeedTest, AMalformedRefusedCallIsNotFed) {
    VoiceSession s(/*listen_host=*/true);
    ASSERT_NE(s.near.agent_id, k_unspawned_agent_id);
    startRecordFeed(s.host);
    // A line without a time argument given a time step: voiceCallAllowed rejects it.
    VoiceCall const malformed{VoiceLineId::k_shazbot,  VoiceAudience::k_all,
                              VoicePlacement::k_radio, VoiceDirection::k_none,
                              VoiceDirection::k_none,  1};
    s.host.routeVoiceCall(s.near.agent_id, malformed);
    s.pump(6);
    EXPECT_TRUE(s.far.voice.empty()) << "test setup: the call was said";
    EXPECT_TRUE(fedVoiceLines(s.host).empty());
}

TEST(GameHostVoiceRecordFeedTest, ARateLimitedCallIsNotFed) {
    VoiceSession s(/*listen_host=*/true);
    ASSERT_NE(s.near.agent_id, k_unspawned_agent_id);
    startRecordFeed(s.host);
    for (std::size_t i = 0; i < k_voice_rate_max_lines; ++i) {
        s.host.routeVoiceCall(s.near.agent_id, k_voice_all);
    }
    s.pump(6);
    ASSERT_EQ(fedVoiceLines(s.host).size(), k_voice_rate_max_lines);
    s.far.voice.clear();
    s.host.routeVoiceCall(s.near.agent_id, k_voice_all);
    s.pump(6);
    ASSERT_TRUE(s.far.voice.empty()) << "test setup: the call was not rate-limited";
    EXPECT_TRUE(fedVoiceLines(s.host).empty());
}

TEST(GameHostVoiceRecordFeedTest, ACallSaidWhileTheFeedWasOffIsNeverFed) {
    VoiceSession s(/*listen_host=*/true);
    s.host.postLocalVoiceCall(k_voice_all);
    s.pump(6);
    ASSERT_EQ(s.far.voice.size(), 1u) << "test setup: the call was not said";
    s.host.setRecordFeed(true);
    EXPECT_TRUE(fedVoiceLines(s.host).empty());
    s.pump(6);
    EXPECT_TRUE(fedVoiceLines(s.host).empty());
}

TEST(GameHostVoiceRecordFeedTest, TwoCallsInOneTickAreFedAsTwoLinesInCallOrder) {
    VoiceSession s(/*listen_host=*/true);
    ASSERT_NE(s.near.agent_id, k_unspawned_agent_id);
    ASSERT_NE(s.far.agent_id, k_unspawned_agent_id);
    startRecordFeed(s.host);
    VoiceCall const second{VoiceLineId::k_quiet, VoiceAudience::k_all, VoicePlacement::k_radio};
    s.host.routeVoiceCall(s.far.agent_id, second);
    s.host.routeVoiceCall(s.near.agent_id, k_voice_all);
    s.pump(1);
    EXPECT_EQ(fedVoiceLines(s.host),
              (std::vector<VoiceDelivery>{VoiceDelivery{s.far.agent_id, second},
                                          VoiceDelivery{s.near.agent_id, k_voice_all}}));
}

// routeVoiceCall's verdict.
TEST(GameHostVoiceVerdictTest, AnAllowedCallIsSaidAndFedOnce) {
    VoiceSession s(/*listen_host=*/true);
    ASSERT_NE(s.near.agent_id, k_unspawned_agent_id);
    startRecordFeed(s.host);
    EXPECT_EQ(s.host.routeVoiceCall(s.near.agent_id, k_voice_all),
              GameServer::VoiceAdmissionKind::k_said);
    s.pump(1);
    EXPECT_EQ(fedVoiceLines(s.host),
              (std::vector<VoiceDelivery>{VoiceDelivery{s.near.agent_id, k_voice_all}}));
}

TEST(GameHostVoiceVerdictTest, AMutedSpeakersCallIsRefused) {
    VoiceSession s(/*listen_host=*/true);
    ASSERT_NE(s.near.agent_id, k_unspawned_agent_id);
    ASSERT_TRUE(s.host.setMuted(s.near.agent_id, true));
    EXPECT_EQ(s.host.routeVoiceCall(s.near.agent_id, k_voice_all),
              GameServer::VoiceAdmissionKind::k_refused);
}

TEST(GameHostVoiceVerdictTest, ARoleLineFromASpeakerWithoutThatRoleIsRefused) {
    VoiceSession s(/*listen_host=*/true);
    ASSERT_NE(s.near.agent_id, k_unspawned_agent_id);
    VoiceCall const grab_time{VoiceLineId::k_grab_time, VoiceAudience::k_team,
                              VoicePlacement::k_radio,  VoiceDirection::k_none,
                              VoiceDirection::k_none,   4};
    EXPECT_EQ(s.host.routeVoiceCall(s.near.agent_id, grab_time),
              GameServer::VoiceAdmissionKind::k_refused);
}

TEST(GameHostVoiceVerdictTest, TheCallAfterTheRateBudgetIsRateLimited) {
    VoiceSession s(/*listen_host=*/true);
    ASSERT_NE(s.near.agent_id, k_unspawned_agent_id);
    for (std::size_t i = 0; i < k_voice_rate_max_lines; ++i) {
        ASSERT_EQ(s.host.routeVoiceCall(s.near.agent_id, k_voice_all),
                  GameServer::VoiceAdmissionKind::k_said)
            << i;
    }
    EXPECT_EQ(s.host.routeVoiceCall(s.near.agent_id, k_voice_all),
              GameServer::VoiceAdmissionKind::k_rate_limited);
}

// Smoke: CTF at score limit 1 on a flat map with one flag stand per team, two joiners and a
// bodiless one. Joiner A (team 2) spawns within touch of both stands, so it takes team 1's flag
// and then scores it at its own; every joiner, the bodiless one included, receives the k_map
// summary, which credits A with the grab, the capture and the fastest-grab award; the record
// feed carries it once.
TEST(GameHostTest, CtfCaptureSmokeEveryJoinerReceivesTheMapSummary) {
    GameMap map = makeFlatMap();
    MapObjective stand1;
    stand1.kind = ObjectiveKind::k_flag_stand;
    stand1.team_id = 1;
    stand1.x_mm = 0.0;
    map.objectives.push_back(stand1);
    MapObjective stand2 = stand1;
    stand2.team_id = 2;
    stand2.x_mm = 2000.0;
    map.objectives.push_back(stand2);

    WorldState initial;
    initial.agents = {makeAgent(0.0, 60000.0, k_ego_agent_id)};
    LoopbackLink link;
    Channel& second_link = link.addClient();
    Channel& third_link = link.addClient();
    auto host_ptr = std::make_shared<GameHost const*>(nullptr);
    auto joining = std::make_shared<bool>(false);
    GameHost host(
        map, initial, &link.server(),
        [host_ptr, joining](Loadout const&, double, double) {
            // The ego's go-live respawn where its initial body stood; the first joiner's body
            // between the stands (only the ego is present yet); any later one far off.
            if (!*joining) return makeAgent(0.0, 60000.0, 0);
            bool const first = *host_ptr != nullptr && (*host_ptr)->state().agents.size() <= 1;
            double const y = first ? 0.0 : 90000.0;
            PlayerState p = makeAgent(1000.0, 0.0, 0);
            p.live.body.position.y = exactLengthFromMm(std::llround(y));
            p.live.body.prev_position = p.live.body.position;
            return p;
        },
        256, 5);
    *host_ptr = &host;
    ModeRules rules = rulesFor(ModeKind::k_ctf);
    rules.score_limit = 1;
    rules.warmup_s = 0;
    rules.time_limit_s = 0;
    host.setModeRules(rules);
    ASSERT_TRUE(host.requestLocalTeam(1));
    host.setRecordFeed(true);
    host.forceReady(k_ego_agent_id);
    for (int t = 0; t < 400 && host.matchState().phase != MatchPhase::k_live; ++t) host.tick();
    ASSERT_EQ(host.matchState().phase, MatchPhase::k_live) << "setup: live before anyone joins";
    *joining = true;

    TestClient a{&link.client()};
    TestClient b{&second_link};
    TestClient watcher{&third_link};
    std::size_t fed = 0;
    auto const count_feed = [&] {
        for (std::vector<std::byte> const& dg : host.takeRecordFeed()) {
            if (messageType(dg) == MessageType::k_match_summary) ++fed;
        }
    };
    // B and the bodiless watcher connect first and stay connected; A's capture can land inside
    // its own handshake's ticks, so the summary is counted from the feed and the clients.
    third_link.send(encodeHello());
    b.link->send(encodeHello());
    for (int t = 0; t < 5; ++t) {
        link.advance();
        host.poll();
        host.tick();
        pumpClient(b);
        pumpClient(watcher);
    }
    a.agent_id = handshakeWithTeamPick(host, link, *a.link, a.stream, 2);
    ASSERT_NE(a.agent_id, k_unspawned_agent_id);

    for (int t = 0; t < 400 && fed == 0; ++t) {
        link.advance();
        host.poll();
        host.tick();
        count_feed();
        pumpClient(a);
        pumpClient(b);
        pumpClient(watcher);
    }
    for (int t = 0; t < 100; ++t) {  // let every reliable stream catch up (resends ride ticks)
        link.advance();
        host.poll();
        host.tick();
        pumpClient(a);
        pumpClient(b);
        pumpClient(watcher);
    }
    count_feed();
    EXPECT_EQ(fed, 1u) << "fed to the record feed once";
    for (TestClient const* client : {&a, &b, &watcher}) {
        ASSERT_EQ(client->summaries.size(), 1u) << (client == &a   ? "joiner A"
                                                    : client == &b ? "joiner B"
                                                                   : "watcher");
        EXPECT_EQ(client->summaries[0].kind, MatchSummaryKind::k_map);
    }
    MatchSummary const& s = a.summaries[0];
    EXPECT_EQ(s.winner_team, 2);
    auto const row = std::find_if(s.rows.begin(), s.rows.end(),
                                  [&](SummaryRow const& r) { return r.agent_id == a.agent_id; });
    ASSERT_NE(row, s.rows.end());
    EXPECT_EQ(row->stats.grabs, 1);
    EXPECT_EQ(row->base.captures, 1);
    auto const fastest = std::find_if(s.awards.begin(), s.awards.end(), [](Award const& w) {
        return w.kind == AwardKind::k_fastest_grab;
    });
    ASSERT_NE(fastest, s.awards.end());
    EXPECT_EQ(fastest->agent_id, a.agent_id);
}

// ============================================================================
// Forfeit and the k_lives spawn refusal through the host
// ============================================================================

void tickHost(GameHost& host, LoopbackLink& link, std::vector<TestClient*> const& clients) {
    link.advance();
    host.poll();
    host.tick();
    for (TestClient* c : clients) pumpClient(*c);
}

bool localHeard(std::vector<ChatLine> const& lines, std::string_view text) {
    return std::any_of(lines.begin(), lines.end(),
                       [&](ChatLine const& l) { return l.text == text; });
}

bool isDuelistIn(MatchState const& match, std::uint64_t id) {
    std::size_t const slots = std::min<std::size_t>(match.rules.team_count, match.queue.size());
    return std::find(match.queue.begin(), match.queue.begin() + static_cast<std::ptrdiff_t>(slots),
                     id) != match.queue.begin() + static_cast<std::ptrdiff_t>(slots);
}

ModeRules hostDuelRules(std::int32_t warmup_s) {
    ModeRules rules = rulesFor(ModeKind::k_duel);
    rules.warmup_s = warmup_s;
    rules.intermission_s = 1;
    rules.time_limit_s = 0;
    rules.match_limit = 0;
    rules.map_time_limit_s = 0;
    return rules;
}

TEST(GameHostForfeitTest, ALocalSpectateRequestOfAWarmupDuelistIsAnAcceptedForfeit) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    Channel& second_link = link.addClient();
    GameHost host = makeHost(map, initial, link);
    host.setModeRules(hostDuelRules(600));
    TestClient a{&link.client()};
    TestClient c{&second_link};
    a.agent_id = handshakeOn(host, link, *a.link, nullptr, suit::SuitType::k_medium, 2, &a.stream);
    c.agent_id = handshakeOn(host, link, *c.link, nullptr, suit::SuitType::k_medium, 2, &c.stream);
    ASSERT_NE(c.agent_id, k_unspawned_agent_id);
    tickHost(host, link, {&a, &c});
    ASSERT_EQ(host.match().phase, MatchPhase::k_warmup);
    ASSERT_TRUE(isDuelistIn(host.match(), k_ego_agent_id)) << "setup: the ego holds a slot";

    EXPECT_FALSE(host.requestLocalSpectate()) << "a duelist's spectate is a forfeit";
    tickHost(host, link, {&a, &c});
    EXPECT_FALSE(isDuelistIn(host.match(), k_ego_agent_id));
    EXPECT_TRUE(isDuelistIn(host.match(), c.agent_id));
    EXPECT_EQ(host.localTeam(), k_spectator_team);
}

TEST(GameHostForfeitTest, ALiveDuelistsSpectateRequestIsRefusedWithThePrivateLine) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host = makeHost(map, initial, link);
    host.setModeRules(hostDuelRules(1));
    TestClient a{&link.client()};
    a.agent_id = handshakeOn(host, link, *a.link, nullptr, suit::SuitType::k_medium, 2, &a.stream);
    ASSERT_NE(a.agent_id, k_unspawned_agent_id);
    host.forceReady(k_ego_agent_id);
    for (int t = 0; t < 2000 && host.match().phase != MatchPhase::k_live; ++t) {
        if (!hasAgent(host.state(), k_ego_agent_id)) {
            host.respawnLocal(makeAgent(0.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0}, false);
        }
        tickHost(host, link, {&a});
    }
    ASSERT_EQ(host.match().phase, MatchPhase::k_live);
    (void)host.takeLocalChat();

    EXPECT_FALSE(host.requestLocalSpectate());
    EXPECT_TRUE(localHeard(host.takeLocalChat(), k_forfeit_refused_line));
    EXPECT_TRUE(isDuelistIn(host.match(), k_ego_agent_id));
    EXPECT_TRUE(hasAgent(host.state(), k_ego_agent_id)) << "a refused forfeit keeps the body";

    EXPECT_FALSE(host.requestForfeit(a.agent_id));
    for (int t = 0; t < 50 && !clientHeard(a, std::string(k_forfeit_refused_line)); ++t) {
        tickHost(host, link, {&a});
    }
    EXPECT_TRUE(clientHeard(a, std::string(k_forfeit_refused_line)));
    EXPECT_TRUE(isDuelistIn(host.match(), a.agent_id));
}

TEST(GameHostForfeitTest, ASpectateRequestOutsideARoundBasedModeIsAPlainSpectate) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host = makeHost(map, initial, link);
    host.setModeRules(rulesFor(ModeKind::k_tdm));
    ASSERT_TRUE(host.requestLocalTeam(1));
    host.tick();
    EXPECT_TRUE(host.requestLocalSpectate());
    EXPECT_EQ(host.localTeam(), k_spectator_team);
}

TEST(GameHostLivesTest, TheLocalRespawnOfATeamOutOfLivesIsRefusedWithTheLine) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    Channel& second_link = link.addClient();
    GameHost host = makeHost(map, initial, link);
    ModeRules rules = rulesFor(ModeKind::k_tdm);
    ASSERT_EQ(rules.scoring, ScoringKind::k_lives);
    rules.score_limit = 1;
    rules.warmup_s = 0;
    rules.time_limit_s = 0;
    host.setModeRules(rules);
    ASSERT_TRUE(host.requestLocalTeam(1));
    TestClient ally{&link.client()};
    TestClient enemy{&second_link};
    ally.agent_id = handshakeWithTeamPick(host, link, *ally.link, ally.stream, 1);
    enemy.agent_id = handshakeWithTeamPick(host, link, *enemy.link, enemy.stream, 2);
    ASSERT_NE(enemy.agent_id, k_unspawned_agent_id);
    if (!hasAgent(host.state(), k_ego_agent_id)) {
        host.respawnLocal(makeAgent(0.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0}, false);
    }
    host.forceReady(k_ego_agent_id);
    for (int t = 0; t < 400 && host.match().phase != MatchPhase::k_live; ++t) {
        tickHost(host, link, {&ally, &enemy});
    }
    ASSERT_EQ(host.match().phase, MatchPhase::k_live);

    ASSERT_TRUE(host.killLocal());
    tickHost(host, link, {&ally, &enemy});
    ASSERT_EQ(host.match().phase, MatchPhase::k_live) << "the ally still stands for team 1";
    ASSERT_EQ(host.match().team_scores[1], 0);
    (void)host.takeLocalChat();

    host.respawnLocal(makeAgent(0.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0}, false);
    EXPECT_FALSE(hasAgent(host.state(), k_ego_agent_id));
    EXPECT_TRUE(localHeard(host.takeLocalChat(),
                           spawnRefusalLine(SpawnRefusal{SpawnRefusalKind::k_no_lives, 1})));
}

void sendTeamRequest(TestClient& client, TeamRequestKind kind, std::uint8_t team) {
    client.stream.send(encodeTeamRequest(TeamRequestData{kind, team}));
}

// Ego, A and C on a duel ladder in that order (the ego first, joiners by first spawn).
struct WireDuel {
    GameMap map = makeFlatMap();
    LoopbackLink link;
    Channel& c_link = link.addClient();
    GameHost host;
    TestClient a{&link.client()};
    TestClient c{&c_link};

    explicit WireDuel(std::int32_t warmup_s)
        : host(makeHost(
              map,
              [] {
                  WorldState w;
                  w.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
                  return w;
              }(),
              link)) {
        host.setModeRules(hostDuelRules(warmup_s));
        a.agent_id =
            handshakeOn(host, link, *a.link, nullptr, suit::SuitType::k_medium, 2, &a.stream);
        c.agent_id =
            handshakeOn(host, link, *c.link, nullptr, suit::SuitType::k_medium, 2, &c.stream);
    }
    void tick() { tickHost(host, link, {&a, &c}); }
};

// --- replyToRequester ------------------------------------------------------------------

TEST(GameHostReplyTest, AConnectedJoinerAloneHearsItsReply) {
    WireDuel d(600);
    std::array<std::string, 1> const line{"failed to load nowhere"};
    d.host.replyToRequester(d.a.agent_id, line);
    for (int t = 0; t < 5; ++t) d.tick();
    EXPECT_TRUE(clientHeard(d.a, line[0]));
    EXPECT_FALSE(clientHeard(d.c, line[0]));
}

TEST(GameHostReplyTest, AReplyWhoseRequesterIsGoneReachesEveryone) {
    WireDuel d(600);
    (void)d.host.takeLocalChat();
    std::array<std::string, 1> const line{"failed to load nowhere"};
    d.host.replyToRequester(d.c.agent_id + 100, line);
    for (int t = 0; t < 5; ++t) d.tick();
    EXPECT_TRUE(clientHeard(d.a, line[0]));
    EXPECT_TRUE(clientHeard(d.c, line[0]));
    std::vector<ChatLine> const local = d.host.takeLocalChat();
    EXPECT_TRUE(std::ranges::any_of(local, [&](ChatLine const& l) { return l.text == line[0]; }));
}

TEST(GameHostReplyTest, TheEgosReplyIsPrivateOnlyOnAListenServer) {
    std::array<std::string, 1> const line{"failed to load nowhere"};
    {
        WireDuel d(600);
        d.host.configureServerInfo("listen", "flat", 8, true);
        (void)d.host.takeLocalChat();
        d.host.replyToRequester(k_ego_agent_id, line);
        for (int t = 0; t < 5; ++t) d.tick();
        EXPECT_FALSE(clientHeard(d.a, line[0])) << "the listen host reads its own line";
        std::vector<ChatLine> const local = d.host.takeLocalChat();
        EXPECT_TRUE(std::ranges::any_of(local, [&](ChatLine const& l) {
            return l.text == line[0];
        })) << "the ego reads its reply";
    }
    {
        WireDuel d(600);
        d.host.configureServerInfo("dedicated", "flat", 8, false);
        d.host.replyToRequester(k_ego_agent_id, line);
        for (int t = 0; t < 5; ++t) d.tick();
        EXPECT_TRUE(clientHeard(d.a, line[0])) << "a dedicated server has no ego to read it";
    }
}

// A map change clears every spawn pick and body. C waits on the ladder without a pick when A's
// forfeit promotes it: the server picks a default spawn for it, a body in a suit the duel allows.
TEST(GameHostForfeitTest, AnEntrantPromotedWithNoSpawnPickOnRecordGetsADefaultBody) {
    WireDuel d(600);
    ASSERT_NE(d.c.agent_id, k_unspawned_agent_id);
    d.tick();
    ASSERT_TRUE(isDuelistIn(d.host.match(), d.a.agent_id)) << "setup: A holds a slot";
    ASSERT_FALSE(isDuelistIn(d.host.match(), d.c.agent_id)) << "setup: C waits";
    d.host.changeMap("flat", d.map, WorldState{});
    for (int t = 0; t < 5; ++t) d.tick();
    ASSERT_EQ(d.host.match().phase, MatchPhase::k_warmup);
    ASSERT_FALSE(hasAgent(d.host.state(), d.c.agent_id));

    sendTeamRequest(d.a, TeamRequestKind::k_spectate, 0);
    for (int t = 0; t < 20 && !isDuelistIn(d.host.match(), d.c.agent_id); ++t) d.tick();
    ASSERT_TRUE(isDuelistIn(d.host.match(), d.c.agent_id)) << "setup: A's forfeit promotes C";
    for (int t = 0; t < 5 && !hasAgent(d.host.state(), d.c.agent_id); ++t) d.tick();
    ASSERT_TRUE(hasAgent(d.host.state(), d.c.agent_id)) << "the promotion built a body";
    for (PlayerState const& agent : d.host.state().agents) {
        if (agent.spawn.agent_id != d.c.agent_id) continue;
        EXPECT_NE(
            d.host.match().rules.suit_cap_thirds[static_cast<std::size_t>(agent.spawn.suit_type)],
            0)
            << "a suit the duel allows";
    }
}

TEST(GameHostForfeitTest, ADuelistJoinersSpectateRequestInWarmupForfeits) {
    WireDuel d(600);
    ASSERT_NE(d.c.agent_id, k_unspawned_agent_id);
    d.tick();
    ASSERT_EQ(d.host.match().phase, MatchPhase::k_warmup);
    ASSERT_TRUE(isDuelistIn(d.host.match(), d.a.agent_id)) << "setup: A holds the second slot";

    sendTeamRequest(d.a, TeamRequestKind::k_spectate, 0);
    for (int t = 0; t < 20; ++t) d.tick();
    EXPECT_FALSE(isDuelistIn(d.host.match(), d.a.agent_id));
    EXPECT_TRUE(isDuelistIn(d.host.match(), d.c.agent_id));
    EXPECT_EQ(d.host.match().queue.back(), d.a.agent_id);
    EXPECT_FALSE(clientHeard(d.a, std::string(k_forfeit_refused_line)));
}

TEST(GameHostForfeitTest, ADuelistJoinersSpectateRequestInLiveIsRefusedPrivately) {
    WireDuel d(1);
    ASSERT_NE(d.c.agent_id, k_unspawned_agent_id);
    d.host.forceReady(k_ego_agent_id);
    for (int t = 0; t < 2000 && d.host.match().phase != MatchPhase::k_live; ++t) {
        if (!hasAgent(d.host.state(), k_ego_agent_id)) {
            d.host.respawnLocal(makeAgent(0.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0},
                                false);
        }
        if (isDuelistIn(d.host.match(), d.a.agent_id) && !hasAgent(d.host.state(), d.a.agent_id)) {
            d.a.link->send(encodeSpawnRequest(
                SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
        }
        d.tick();
    }
    ASSERT_EQ(d.host.match().phase, MatchPhase::k_live);
    ASSERT_TRUE(isDuelistIn(d.host.match(), d.a.agent_id));
    std::uint8_t const team = d.host.match().teams.at(d.a.agent_id);

    sendTeamRequest(d.a, TeamRequestKind::k_spectate, 0);
    for (int t = 0; t < 20 && !clientHeard(d.a, std::string(k_forfeit_refused_line)); ++t) {
        d.tick();
    }
    EXPECT_TRUE(clientHeard(d.a, std::string(k_forfeit_refused_line)));
    EXPECT_FALSE(clientHeard(d.c, std::string(k_forfeit_refused_line))) << "that joiner alone";
    EXPECT_TRUE(isDuelistIn(d.host.match(), d.a.agent_id));
    EXPECT_EQ(d.host.match().teams.at(d.a.agent_id), team);
    EXPECT_TRUE(hasAgent(d.host.state(), d.a.agent_id));
}

// The duel's queue is the ego and A, still in the slots, once C, which waited behind them, is gone.
void expectOnlyTheDuelistsQueue(WireDuel& d, std::uint64_t gone) {
    std::vector<std::uint64_t> const expected{k_ego_agent_id, d.a.agent_id};
    EXPECT_EQ(d.host.match().queue, expected) << "agent " << gone << " must be off the queue";
    EXPECT_EQ(d.host.joinerCount(), 1u);
    EXPECT_FALSE(d.host.requestForfeit(d.a.agent_id)) << "nobody waits to take A's slot";
}

TEST(GameHostDuelQueueTest, AWaitingJoinerThatLeavesIsOffTheQueue) {
    WireDuel d(600);
    d.tick();
    ASSERT_EQ(d.host.match().queue.size(), 3u);
    ASSERT_FALSE(isDuelistIn(d.host.match(), d.c.agent_id)) << "setup: C waits";

    d.c.link->send(encodeLeave(/*stream_epoch=*/0));  // the nonce of its Hello
    for (int t = 0; t < 5; ++t) d.tick();
    expectOnlyTheDuelistsQueue(d, d.c.agent_id);
}

TEST(GameHostDuelQueueTest, AWaitingJoinerThatTimesOutIsOffTheQueue) {
    WireDuel d(600);
    d.tick();
    ASSERT_EQ(d.host.match().queue.size(), 3u);
    ASSERT_FALSE(isDuelistIn(d.host.match(), d.c.agent_id)) << "setup: C waits";

    for (int t = 0; t < k_client_timeout_ticks + 10; ++t) {
        if (t % 50 == 0) d.a.link->send(encodePing(t));  // A stays, C is silent
        tickHost(d.host, d.link, {&d.a});
    }
    expectOnlyTheDuelistsQueue(d, d.c.agent_id);
}

// tdm with 0 lives per team: both teams stand on bodies, so the match stays live; a joiner who
// switches teams loses its body and its spawn request is refused.
TEST(GameHostLivesTest, AJoinersSpawnRequestOnATeamAtZeroLivesGetsTheLineAndNoBody) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    Channel& second_link = link.addClient();
    GameHost host = makeHost(map, initial, link);
    ModeRules rules = rulesFor(ModeKind::k_tdm);
    ASSERT_EQ(rules.scoring, ScoringKind::k_lives);
    rules.score_limit = 0;
    rules.warmup_s = 1;  // everyone is in before go-live: a bodiless team at 0 lives is out
    rules.time_limit_s = 0;
    host.setModeRules(rules);
    ASSERT_TRUE(host.requestLocalTeam(1));
    if (!hasAgent(host.state(), k_ego_agent_id)) {
        host.respawnLocal(makeAgent(0.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0}, false);
    }
    TestClient mover{&link.client()};
    TestClient enemy{&second_link};
    mover.agent_id = handshakeWithTeamPick(host, link, *mover.link, mover.stream, 1);
    enemy.agent_id = handshakeWithTeamPick(host, link, *enemy.link, enemy.stream, 2);
    ASSERT_NE(mover.agent_id, k_unspawned_agent_id) << "a first spawn is never refused";
    ASSERT_NE(enemy.agent_id, k_unspawned_agent_id);
    host.forceReady(k_ego_agent_id);
    for (int t = 0; t < 2000 && host.match().phase != MatchPhase::k_live; ++t) {
        tickHost(host, link, {&mover, &enemy});
    }
    ASSERT_EQ(host.match().phase, MatchPhase::k_live);
    ASSERT_EQ(host.match().team_scores[2], 0);

    sendTeamRequest(mover, TeamRequestKind::k_join_team, 2);
    for (int t = 0; t < 20 && hasAgent(host.state(), mover.agent_id); ++t) {
        tickHost(host, link, {&mover, &enemy});
    }
    ASSERT_FALSE(hasAgent(host.state(), mover.agent_id)) << "setup: the switch drops the body";
    ASSERT_EQ(host.match().phase, MatchPhase::k_live);

    std::string const line = spawnRefusalLine(SpawnRefusal{SpawnRefusalKind::k_no_lives, 2});
    mover.link->send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
    for (int t = 0; t < 20 && !clientHeard(mover, line); ++t) {
        tickHost(host, link, {&mover, &enemy});
    }
    EXPECT_TRUE(clientHeard(mover, line));
    EXPECT_FALSE(clientHeard(enemy, line));
    EXPECT_FALSE(hasAgent(host.state(), mover.agent_id));
}

// ============================================================================
// Suit caps through the host
// ============================================================================

// Hello, an optional team pick, then a `suit` SpawnRequest on every Welcome without an id, for
// up to `ticks` ticks or until a Welcome carries an id; returns that id (k_unspawned_agent_id
// when none came). Everything the host sends is unwrapped through the client's own stream, so
// private chat lines land in client.chat.
std::uint64_t joinAsking(GameHost& host, LoopbackLink& link, TestClient& client,
                         std::optional<std::uint8_t> team, suit::SuitType suit, int ticks = 120) {
    client.link->send(encodeHello());
    if (team.has_value()) {
        client.stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, *team}));
    }
    std::uint64_t id = k_unspawned_agent_id;
    for (int t = 0; t < ticks && id == k_unspawned_agent_id; ++t) {
        for (std::vector<std::byte>& out : client.stream.drainOutgoing(++client.now_ticks)) {
            client.link->send(std::move(out));
        }
        link.advance();
        host.poll();
        host.tick();
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : client.link->receive()) {
            try {
                client.stream.unwrap(std::move(dg), &inner);
            } catch (std::exception const&) {
            }
        }
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) == MessageType::k_chat_line) {
                client.chat.push_back(decodeChatLine(dg));
            } else if (messageType(dg) == MessageType::k_welcome) {
                id = decodeWelcomeAgentId(dg);
                if (id == k_unspawned_agent_id) {
                    client.link->send(
                        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit), 0, 0}));
                }
            }
        }
    }
    client.agent_id = id;
    return id;
}

std::string suitFullLine(std::uint8_t team, suit::SuitType s, std::size_t cap) {
    return spawnRefusalLine(SpawnRefusal{SpawnRefusalKind::k_suit_full, team, s, cap});
}

bool heardAnyFullLine(TestClient const& client) {
    return std::any_of(client.chat.begin(), client.chat.end(), [](ChatLine const& l) {
        return l.text.find(" is full on ") != std::string::npos;
    });
}

// Duel is medium only (preset thirds {0, 3, 0}): a closed suit's cap is 0.
TEST(GameHostSuitCapTest, AnIdlessDuelJoinerAskingLightGetsTheLineAndNoId) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id, suit::SuitType::k_medium)};
    LoopbackLink link;
    GameHost host = makeHost(map, initial, link);
    host.setModeRules(hostDuelRules(600));
    std::size_t const bodies_before = host.state().agents.size();

    TestClient a{&link.client()};
    EXPECT_EQ(joinAsking(host, link, a, std::uint8_t{1}, suit::SuitType::k_light),
              k_unspawned_agent_id);
    EXPECT_TRUE(clientHeard(a, suitFullLine(1, suit::SuitType::k_light, 0)))
        << "an id-less joiner asks for its funnel team";
    EXPECT_EQ(host.state().agents.size(), bodies_before) << "no body was built";
}

TEST(GameHostSuitCapTest, AnIdlessDuelJoinerAskingMediumSpawns) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id, suit::SuitType::k_medium)};
    LoopbackLink link;
    GameHost host = makeHost(map, initial, link);
    host.setModeRules(hostDuelRules(600));

    TestClient a{&link.client()};
    std::uint64_t const id = joinAsking(host, link, a, std::uint8_t{2}, suit::SuitType::k_medium);
    ASSERT_NE(id, k_unspawned_agent_id);
    for (int t = 0; t < 20 && !hasAgent(host.state(), id); ++t) tickHost(host, link, {&a});
    EXPECT_TRUE(hasAgent(host.state(), id));
    EXPECT_FALSE(heardAnyFullLine(a));
}

// The ego and A hold the duelist slots, C waits; C's remembered request turns heavy, then A
// forfeits in warmup and C's promotion replays the heavy request.
TEST(GameHostSuitCapTest, APromotedDuelistWhoseRequestWasHeavyGetsTheLineAndNoBody) {
    WireDuel d(600);
    ASSERT_NE(d.a.agent_id, k_unspawned_agent_id);
    ASSERT_NE(d.c.agent_id, k_unspawned_agent_id);
    d.tick();
    ASSERT_EQ(d.host.match().phase, MatchPhase::k_warmup);
    ASSERT_TRUE(isDuelistIn(d.host.match(), d.a.agent_id));
    ASSERT_FALSE(isDuelistIn(d.host.match(), d.c.agent_id)) << "setup: C waits on the ladder";

    d.c.link->send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_heavy), 0, 0}));
    for (std::int64_t t = 0; t <= k_spawn_request_min_interval_ns / k_physics_tick_ns; ++t) {
        d.tick();
    }
    ASSERT_FALSE(hasAgent(d.host.state(), d.c.agent_id));

    sendTeamRequest(d.a, TeamRequestKind::k_spectate, 0);
    for (int t = 0; t < 20 && !isDuelistIn(d.host.match(), d.c.agent_id); ++t) d.tick();
    ASSERT_TRUE(isDuelistIn(d.host.match(), d.c.agent_id)) << "setup: A's forfeit promotes C";
    std::string const line =
        suitFullLine(d.host.match().teams.at(d.c.agent_id), suit::SuitType::k_heavy, 0);
    for (int t = 0; t < 30 && !clientHeard(d.c, line); ++t) d.tick();
    EXPECT_TRUE(clientHeard(d.c, line));
    EXPECT_FALSE(clientHeard(d.a, line)) << "that joiner alone";
    EXPECT_FALSE(hasAgent(d.host.state(), d.c.agent_id));
}

// The listen host's own player in a medium-only duel: a bodiless ego asking light or heavy
// through respawnLocal gets the line locally and no body; medium spawns.
TEST(GameHostSuitCapTest, TheEgosRespawnInAClosedDuelSuitIsRefusedWithTheLine) {
    WireDuel d(600);
    d.tick();
    ASSERT_TRUE(isDuelistIn(d.host.match(), k_ego_agent_id)) << "setup: the ego holds a slot";
    ASSERT_TRUE(d.host.killLocal());
    for (int t = 0; t < 5 && hasAgent(d.host.state(), k_ego_agent_id); ++t) d.tick();
    ASSERT_FALSE(hasAgent(d.host.state(), k_ego_agent_id));
    std::uint8_t const team = d.host.match().teams.at(k_ego_agent_id);
    (void)d.host.takeLocalChat();

    for (suit::SuitType const s : {suit::SuitType::k_light, suit::SuitType::k_heavy}) {
        d.host.respawnLocal(makeAgent(0.0, 5000.0, k_ego_agent_id, s), Vec3d{1.0, 0.0, 0.0}, false);
        EXPECT_TRUE(localHeard(d.host.takeLocalChat(), suitFullLine(team, s, 0)))
            << static_cast<int>(s);
        EXPECT_FALSE(hasAgent(d.host.state(), k_ego_agent_id)) << static_cast<int>(s);
    }
    d.host.respawnLocal(makeAgent(0.0, 5000.0, k_ego_agent_id, suit::SuitType::k_medium),
                        Vec3d{1.0, 0.0, 0.0}, false);
    EXPECT_TRUE(hasAgent(d.host.state(), k_ego_agent_id));
}

ModeRules hostTdmRules() {
    ModeRules rules = rulesFor(ModeKind::k_tdm);
    rules.suit_cap_thirds = {3, 2, 1};  // set here, not read from the preset
    rules.warmup_s = 600;
    rules.time_limit_s = 0;
    return rules;
}

// TDM heavy at one third: a two-player team fields one heavy (ceil(2 / 3) = 1).
TEST(GameHostSuitCapTest, TheSecondHeavyOfATwoPlayerTdmTeamIsRefused) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    Channel& second_link = link.addClient();
    GameHost host = makeHost(map, initial, link);
    host.setModeRules(hostTdmRules());
    ASSERT_TRUE(host.requestLocalTeam(2));  // the ego stays off team 1

    TestClient first{&link.client()};
    TestClient second{&second_link};
    std::uint64_t const first_id = joinAsking(host, link, first, 1, suit::SuitType::k_heavy);
    ASSERT_NE(first_id, k_unspawned_agent_id) << "one heavy fits";
    for (int t = 0; t < 20 && !hasAgent(host.state(), first_id); ++t) {
        tickHost(host, link, {&first});
    }
    ASSERT_TRUE(hasAgent(host.state(), first_id));

    EXPECT_EQ(joinAsking(host, link, second, 1, suit::SuitType::k_heavy), k_unspawned_agent_id);
    EXPECT_TRUE(clientHeard(second, suitFullLine(1, suit::SuitType::k_heavy, 1)));
    EXPECT_FALSE(heardAnyFullLine(first));
}

// A bot's body counts toward its team's cap like any other body.
TEST(GameHostSuitCapTest, AHeavyBotFillsATwoPlayerTeamsHeavySlot) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host = makeHost(map, initial, link);
    host.setModeRules(hostTdmRules());
    ASSERT_TRUE(host.requestLocalTeam(2));
    PlayerState bot = makeAgent(-3000.0, 5000.0, 0, suit::SuitType::k_heavy);
    bot.spawn.team_id = 1;
    std::uint64_t const bot_id = host.addBot(bot);
    host.tick();
    ASSERT_EQ(host.match().teams.at(bot_id), 1) << "setup: the bot plays on team 1";

    TestClient joiner{&link.client()};
    EXPECT_EQ(joinAsking(host, link, joiner, 1, suit::SuitType::k_heavy), k_unspawned_agent_id);
    EXPECT_TRUE(clientHeard(joiner, suitFullLine(1, suit::SuitType::k_heavy, 1)));
}

// ============================================================================
// Smoke: suit caps on a TDM team through the host
// ============================================================================

// The plan's scenario: TDM, team 1 holds the host's own player and four joiners. One joiner spawns
// light; three then ask heavy in turn: two spawn heavy, the third gets "Heavy is full on CORE (2
// of 2)" and no body, then asks medium and spawns.
TEST(GameHostSmokeTest, ATdmTeamFieldsTwoHeaviesOfFiveAndTheThirdTakesMedium) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    Channel& l2 = link.addClient();
    Channel& l3 = link.addClient();
    Channel& l4 = link.addClient();
    GameHost host = makeHost(map, initial, link);
    host.setModeRules(hostTdmRules());
    ASSERT_TRUE(host.requestLocalTeam(1));
    if (!hasAgent(host.state(), k_ego_agent_id)) {
        host.respawnLocal(makeAgent(0.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0}, false);
    }

    TestClient light{&link.client()};
    TestClient h1{&l2};
    TestClient h2{&l3};
    TestClient h3{&l4};
    std::vector<TestClient*> const all{&light, &h1, &h2, &h3};
    auto settle = [&](std::uint64_t id) {
        for (int t = 0; t < 20 && !hasAgent(host.state(), id); ++t) tickHost(host, link, all);
        return hasAgent(host.state(), id);
    };
    ASSERT_NE(joinAsking(host, link, light, 1, suit::SuitType::k_light), k_unspawned_agent_id);
    ASSERT_TRUE(settle(light.agent_id));
    ASSERT_NE(joinAsking(host, link, h1, 1, suit::SuitType::k_heavy), k_unspawned_agent_id);
    ASSERT_TRUE(settle(h1.agent_id));
    ASSERT_NE(joinAsking(host, link, h2, 1, suit::SuitType::k_heavy), k_unspawned_agent_id);
    ASSERT_TRUE(settle(h2.agent_id));

    EXPECT_EQ(joinAsking(host, link, h3, 1, suit::SuitType::k_heavy), k_unspawned_agent_id);
    EXPECT_TRUE(clientHeard(h3, "Heavy is full on CORE (2 of 2)"));

    std::uint64_t const id = joinAsking(host, link, h3, 1, suit::SuitType::k_medium);
    ASSERT_NE(id, k_unspawned_agent_id);
    ASSERT_TRUE(settle(id));
    for (PlayerState const& p : host.state().agents) {
        if (p.spawn.agent_id == id) EXPECT_EQ(p.spawn.suit_type, suit::SuitType::k_medium);
        if (p.spawn.agent_id == h1.agent_id || p.spawn.agent_id == h2.agent_id) {
            EXPECT_EQ(p.spawn.suit_type, suit::SuitType::k_heavy);
        }
    }
}

// ============================================================================
// Smoke: a duel map through the host
// ============================================================================

// The plan's map scenario through GameHost as the app drives it: a duel with score_limit 1,
// match_limit 2 and one-second clocks; A and C are wire joiners, the listen host's own player is B
// (the host's killLocal is the one entry point that kills a player). B joins the ladder behind A,
// C behind B. A beats B (B to the back), C forfeits in the next warmup (B takes the slot back), A
// beats B again: the map ends with k_map_end for A with two set wins, and every joiner receives
// exactly one k_map summary.
TEST(GameHostSmokeTest, ADuelMapEndsAfterTwoSetsWithAForfeitBetween) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    Channel& c_link = link.addClient();
    GameHost host = makeHost(map, initial, link);
    ModeRules rules = rulesFor(ModeKind::k_duel);
    rules.score_limit = 1;
    rules.match_limit = 2;
    rules.warmup_s = 1;
    rules.intermission_s = 1;
    rules.time_limit_s = 0;
    rules.map_time_limit_s = 0;
    host.setModeRules(rules);
    host.spectateLocal();  // B steps aside so A takes the ladder front

    TestClient a{&link.client()};
    TestClient c{&c_link};
    a.agent_id = handshakeOn(host, link, *a.link, nullptr, suit::SuitType::k_medium, 2, &a.stream);
    ASSERT_NE(a.agent_id, k_unspawned_agent_id);
    ASSERT_TRUE(host.requestLocalTeam(1));  // B joins behind A
    c.agent_id = handshakeOn(host, link, *c.link, nullptr, suit::SuitType::k_medium, 2, &c.stream);
    ASSERT_NE(c.agent_id, k_unspawned_agent_id);
    std::vector<TestClient*> const clients{&a, &c};

    std::vector<MatchEventData> events;
    bool forfeited = false;
    int sets_won = 0;
    bool map_ended = false;
    for (int t = 0; t < 6000 && !map_ended; ++t) {
        MatchState const& m = host.match();
        if (isDuelistIn(m, k_ego_agent_id) && !hasAgent(host.state(), k_ego_agent_id) &&
            m.phase != MatchPhase::k_live) {
            host.respawnLocal(makeAgent(0.0, 5000.0, k_ego_agent_id, suit::SuitType::k_medium),
                              Vec3d{1.0, 0.0, 0.0}, false);
        }
        for (TestClient* client : clients) {
            if (isDuelistIn(m, client->agent_id) && !hasAgent(host.state(), client->agent_id)) {
                client->link->send(encodeSpawnRequest(
                    SpawnRequestData{defaultLoadout(suit::SuitType::k_medium), 0, 0}));
            }
        }
        if (sets_won == 1 && !forfeited && m.phase == MatchPhase::k_warmup &&
            isDuelistIn(m, c.agent_id)) {
            ASSERT_TRUE(host.requestForfeit(c.agent_id));
            forfeited = true;
        }
        if (m.phase == MatchPhase::k_warmup && !m.ready_forced) host.forceReady(k_ego_agent_id);
        if (m.phase == MatchPhase::k_live && hasAgent(host.state(), k_ego_agent_id) &&
            isDuelistIn(m, k_ego_agent_id)) {
            ASSERT_TRUE(host.killLocal());
        }
        tickHost(host, link, clients);
        for (MatchEventData const& e : host.matchEvents()) {
            events.push_back(e);
            if (e.kind == MatchEventKind::k_match_end) ++sets_won;
            if (e.kind == MatchEventKind::k_map_end) map_ended = true;
        }
    }
    ASSERT_TRUE(map_ended);
    EXPECT_TRUE(forfeited) << "C never held a slot in the second warmup";

    std::vector<std::uint64_t> set_winners;
    for (MatchEventData const& e : events) {
        if (e.kind == MatchEventKind::k_match_end) set_winners.push_back(e.subject_agent);
    }
    EXPECT_EQ(set_winners, (std::vector<std::uint64_t>{a.agent_id, a.agent_id}));
    auto const map_end = std::find_if(events.begin(), events.end(), [](MatchEventData const& e) {
        return e.kind == MatchEventKind::k_map_end;
    });
    ASSERT_NE(map_end, events.end());
    EXPECT_EQ(map_end->subject_agent, a.agent_id);
    EXPECT_EQ(map_end->value, 2);

    for (int t = 0; t < 100; ++t) tickHost(host, link, clients);  // reliable streams catch up
    for (TestClient const* client : clients) {
        std::size_t maps = 0;
        for (MatchSummary const& s : client->summaries) {
            if (s.kind == MatchSummaryKind::k_map) ++maps;
        }
        EXPECT_EQ(maps, 1u) << "joiner " << client->agent_id;
    }
}

// The ready gate end to end: a tdm listen host (CORE) and one joiner (DEEP) both type /ready; the
// session runs each queued ReadyCommand as toggleReady, and the joiner hears the countdown down to
// 0, then sees the live phase in the match state.
TEST(GameHostSmokeTest, BothSidesTypeReadyAndTheJoinerHearsTheCountdownIntoLive) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host(
        map, initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    ModeRules rules = rulesFor(ModeKind::k_tdm);
    rules.warmup_s = 5;
    host.setModeRules(rules);
    ASSERT_TRUE(host.requestLocalTeam(1));

    TestClient joiner{&link.client()};
    joiner.agent_id = handshakeWithTeamPick(host, link, *joiner.link, joiner.stream, 2);
    ASSERT_NE(joiner.agent_id, k_unspawned_agent_id);
    auto const run = [&](int ticks) {
        for (int t = 0; t < ticks; ++t) {
            link.advance();
            host.poll();
            host.tick();
            for (PendingCommand const& p : host.takePendingCommands()) {
                if (auto const* ready = std::get_if<ReadyCommand>(&p.command)) {
                    host.toggleReady(ready->agent_id);
                }
            }
            pumpClient(joiner);
        }
    };
    run(10);
    ASSERT_EQ(host.match().phase, MatchPhase::k_warmup);
    ASSERT_FALSE(readyPassed(host.match())) << "two counting humans, nobody ready";

    host.postLocalChat(ChatScope::k_all, "/ready");
    joiner.stream.send(encodeChat(ChatMessage{ChatScope::k_all, "/ready"}));
    run(10);
    ASSERT_TRUE(isReady(host.match(), k_ego_agent_id));
    ASSERT_TRUE(isReady(host.match(), joiner.agent_id));

    int const budget_ticks = static_cast<int>((rules.warmup_s + k_ready_countdown_s + 2) *
                                              k_second_ns / k_physics_tick_ns);
    for (int t = 0; t < budget_ticks && host.match().countdown_left == 0; ++t) run(1);
    ASSERT_GT(host.match().countdown_left, 0) << "setup: the ready countdown starts";
    run(2);
    ASSERT_TRUE(joiner.match_state.has_value());
    EXPECT_NE(joiner.match_state->phase_ends_ns, 0);
    EXPECT_EQ(joiner.match_state->phase_ends_ns, host.matchState().phase_ends_ns)
        << "the countdown's end reaches the joiner as soon as it starts";

    for (int t = 0; t < budget_ticks && host.match().phase != MatchPhase::k_live; ++t) run(1);
    run(2);
    ASSERT_EQ(host.match().phase, MatchPhase::k_live);

    std::vector<std::int32_t> heard;
    for (MatchEventData const& e : joiner.match_events) {
        if (e.kind == MatchEventKind::k_countdown) heard.push_back(e.value);
    }
    std::vector<std::int32_t> expected;
    for (std::int32_t n = k_ready_countdown_s; n >= 0; --n) expected.push_back(n);
    EXPECT_EQ(heard, expected);
    ASSERT_TRUE(joiner.match_state.has_value());
    EXPECT_EQ(joiner.match_state->phase, MatchPhase::k_live);
}

// ============================================================================
// No body before a team
// ============================================================================

// What one joiner saw: every Welcome id after its SpawnRequest went out, and every chat line.
struct ProbeResult {
    std::vector<std::uint64_t> welcomes_after_request;
    std::vector<ChatLine> chat;
};

// Hello, then `teams` on the joiner's own reliable stream, then exactly one `request` once the
// first id-less Welcome arrived; ticks `ticks` times in all. `others` are pumped alongside.
ProbeResult probeJoin(GameHost& host, LoopbackLink& link, TestClient& client,
                      std::vector<TeamRequestData> const& teams, SpawnRequestData const& request,
                      std::vector<TestClient*> const& others = {}, int ticks = 120) {
    ProbeResult out;
    client.link->send(encodeHello());
    for (TeamRequestData const& team : teams) client.stream.send(encodeTeamRequest(team));
    bool requested = false;
    for (int t = 0; t < ticks; ++t) {
        for (std::vector<std::byte>& dg : client.stream.drainOutgoing(++client.now_ticks)) {
            client.link->send(std::move(dg));
        }
        link.advance();
        host.poll();
        host.tick();
        for (TestClient* other : others) pumpClient(*other);
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : client.link->receive()) {
            try {
                client.stream.unwrap(std::move(dg), &inner);
            } catch (std::exception const&) {
            }
        }
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) == MessageType::k_chat_line) {
                out.chat.push_back(decodeChatLine(dg));
            } else if (messageType(dg) == MessageType::k_welcome) {
                std::uint64_t const id = decodeWelcomeAgentId(dg);
                if (requested) {
                    out.welcomes_after_request.push_back(id);
                } else if (id == k_unspawned_agent_id) {
                    client.link->send(encodeSpawnRequest(request));
                    requested = true;
                }
            }
        }
    }
    client.chat = out.chat;
    return out;
}

std::size_t countLines(std::vector<ChatLine> const& chat, std::string_view text) {
    return static_cast<std::size_t>(
        std::count_if(chat.begin(), chat.end(), [&](ChatLine const& l) { return l.text == text; }));
}

SpawnRequestData requestFor(suit::SuitType suit) {
    return SpawnRequestData{defaultLoadout(suit), 0, 0};
}

// The id the last Welcome after the request carried that was not k_unspawned_agent_id.
std::uint64_t mintedId(ProbeResult const& r) {
    std::uint64_t id = k_unspawned_agent_id;
    for (std::uint64_t const w : r.welcomes_after_request) {
        if (w != k_unspawned_agent_id) id = w;
    }
    return id;
}

std::optional<std::uint8_t> bodyTeam(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& p : w.agents) {
        if (p.spawn.agent_id == id) return p.spawn.team_id;
    }
    return std::nullopt;
}

// The refusal every "no team picked" case shares: no id, no body, no marker, no ladder entry,
// one k_pick_team_first_line, a Welcome with k_unspawned_agent_id.
void expectPickTeamFirst(GameHost& host, LoopbackLink& link,
                         std::vector<TeamRequestData> const& teams, SpawnRequestData const& request,
                         std::string const& label) {
    std::size_t const bodies = host.state().agents.size();
    std::size_t const markers = host.spawnMarkers().size();
    std::vector<std::uint64_t> const ladder = host.match().queue;
    TestClient a{&link.client()};
    ProbeResult const r = probeJoin(host, link, a, teams, request);
    EXPECT_EQ(host.state().agents.size(), bodies) << label;
    EXPECT_EQ(countLines(r.chat, k_pick_team_first_line), 1u) << label;
    ASSERT_FALSE(r.welcomes_after_request.empty()) << label;
    for (std::uint64_t const id : r.welcomes_after_request) {
        EXPECT_EQ(id, k_unspawned_agent_id) << label;
    }
    EXPECT_EQ(host.spawnMarkers().size(), markers) << label << ": no spawn marker";
    EXPECT_EQ(host.match().queue, ladder) << label << ": no ladder entry";
}

TEST(GameHostTeamFirstTest, ASpawnRequestWithoutATeamPickInATeamModeGetsTheLineAndNoBody) {
    for (ModeKind const kind : {ModeKind::k_tdm, ModeKind::k_duel}) {
        bool const duel = kind == ModeKind::k_duel;
        GameMap const map = makeFlatMap();
        WorldState initial;
        initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id, suit::SuitType::k_medium)};
        LoopbackLink link;
        GameHost host = makeHost(map, initial, link);
        host.setModeRules(duel ? hostDuelRules(600) : rulesFor(kind));
        ASSERT_GT(host.match().rules.team_count, 0u);
        expectPickTeamFirst(host, link, {},
                            requestFor(duel ? suit::SuitType::k_medium : suit::SuitType::k_light),
                            duel ? "duel" : "tdm");
    }
}

TEST(GameHostTeamFirstTest, ASpectateRequestThenASpawnRequestGetsTheSameRefusal) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host = makeHost(map, initial, link);
    host.setModeRules(rulesFor(ModeKind::k_tdm));
    expectPickTeamFirst(host, link, {TeamRequestData{TeamRequestKind::k_spectate, 0}},
                        requestFor(suit::SuitType::k_light), "spectate");
}

TEST(GameHostTeamFirstTest, AReserveOnlyRequestWithoutATeamGetsNoLineAndNoId) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host = makeHost(map, initial, link);
    host.setModeRules(rulesFor(ModeKind::k_tdm));
    std::size_t const bodies = host.state().agents.size();
    SpawnRequestData request = requestFor(suit::SuitType::k_light);
    request.reserve_only = true;
    TestClient a{&link.client()};
    ProbeResult const r = probeJoin(host, link, a, {}, request);
    EXPECT_EQ(countLines(r.chat, k_pick_team_first_line), 0u);
    EXPECT_EQ(mintedId(r), k_unspawned_agent_id);
    EXPECT_EQ(host.state().agents.size(), bodies);
}

TEST(GameHostTeamFirstTest, AfterATeamPickTheSameRequestSpawnsOnThePickedTeam) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host = makeHost(map, initial, link);
    host.setModeRules(rulesFor(ModeKind::k_tdm));
    TestClient a{&link.client()};
    ProbeResult const r =
        probeJoin(host, link, a, {TeamRequestData{TeamRequestKind::k_join_team, 1}},
                  requestFor(suit::SuitType::k_light));
    EXPECT_EQ(countLines(r.chat, k_pick_team_first_line), 0u);
    std::uint64_t const id = mintedId(r);
    ASSERT_NE(id, k_unspawned_agent_id);
    EXPECT_EQ(bodyTeam(host.state(), id), std::optional<std::uint8_t>{1});
}

// The join order in a team mode: a spawn request the host gets before the team pick is refused
// and only remembered; the team pick that follows builds no body from it, and the next spawn
// request spawns the joiner on the picked team.
TEST(GameHostTeamFirstTest, ARequestBeforeTheTeamPickIsNotReplayedByThePick) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host = makeHost(map, initial, link);
    host.setModeRules(rulesFor(ModeKind::k_tdm));
    SpawnRequestData const request = requestFor(suit::SuitType::k_light);
    TestClient a{&link.client()};
    ProbeResult const refused = probeJoin(host, link, a, {}, request);
    ASSERT_EQ(countLines(refused.chat, k_pick_team_first_line), 1u);
    std::size_t const bodies = host.state().agents.size();
    auto const run = [&](int ticks) {
        for (int t = 0; t < ticks; ++t) {
            pumpClient(a);
            link.advance();
            host.poll();
            host.tick();
        }
    };

    a.stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 1}));
    run(60);
    EXPECT_EQ(host.state().agents.size(), bodies) << "the team pick built a body";
    EXPECT_TRUE(host.clientIds().empty()) << "the team pick minted an id";

    a.link->send(encodeSpawnRequest(request));
    run(60);
    std::vector<std::uint64_t> const ids = host.clientIds();
    ASSERT_EQ(ids.size(), 1u);
    EXPECT_EQ(bodyTeam(host.state(), ids.front()), std::optional<std::uint8_t>{1});
}

TEST(GameHostTeamFirstTest, ATeamlessModeSpawnsAJoinerWithoutAPickOnTeamZero) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host = makeHost(map, initial, link);
    host.setModeRules(rulesFor(ModeKind::k_roam));
    ASSERT_EQ(host.match().rules.team_count, 0u);
    TestClient a{&link.client()};
    ProbeResult const r = probeJoin(host, link, a, {}, requestFor(suit::SuitType::k_light));
    EXPECT_EQ(countLines(r.chat, k_pick_team_first_line), 0u);
    std::uint64_t const id = mintedId(r);
    ASSERT_NE(id, k_unspawned_agent_id);
    EXPECT_EQ(bodyTeam(host.state(), id), std::optional<std::uint8_t>{0});
}

TEST(GameHostTeamFirstTest, TheEgoGetsNoBodyAfterSpectateLocalUntilItPicksATeam) {
    for (ModeKind const kind : {ModeKind::k_tdm, ModeKind::k_roam}) {
        std::uint8_t const team = kind == ModeKind::k_tdm ? 1 : 0;
        GameMap const map = makeFlatMap();
        WorldState initial;
        initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
        LoopbackLink link;
        GameHost host = makeHost(map, initial, link);
        host.setModeRules(rulesFor(kind));
        host.spectateLocal();
        host.respawnLocal(makeAgent(0.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0}, false);
        EXPECT_FALSE(hasAgent(host.state(), k_ego_agent_id)) << int(kind);
        ASSERT_TRUE(host.requestLocalTeam(team)) << int(kind);
        host.respawnLocal(makeAgent(0.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0}, false);
        EXPECT_EQ(bodyTeam(host.state(), k_ego_agent_id), std::optional<std::uint8_t>{team})
            << int(kind);
    }
}

// tdm with one life a team: the ego (team 2) dies in live while its teammate stands, so team 2 is
// at 0 lives with a body alive and team 1 keeps its life.
TEST(GameHostLivesTest, AnIdlessJoinerPickingATeamOutOfLivesIsRefusedAndOneWithLivesSpawns) {
    for (std::uint8_t const pick : {std::uint8_t{2}, std::uint8_t{1}}) {
        GameMap const map = makeFlatMap();
        WorldState initial;
        initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
        LoopbackLink link;
        Channel& second_link = link.addClient();
        Channel& probe_link = link.addClient();
        GameHost host = makeHost(map, initial, link);
        ModeRules rules = rulesFor(ModeKind::k_tdm);
        ASSERT_EQ(rules.scoring, ScoringKind::k_lives);
        rules.score_limit = 1;
        rules.warmup_s = 0;
        rules.time_limit_s = 0;
        host.setModeRules(rules);
        ASSERT_TRUE(host.requestLocalTeam(2));
        TestClient mate{&link.client()};
        TestClient enemy{&second_link};
        mate.agent_id = handshakeWithTeamPick(host, link, *mate.link, mate.stream, 2);
        enemy.agent_id = handshakeWithTeamPick(host, link, *enemy.link, enemy.stream, 1);
        ASSERT_NE(mate.agent_id, k_unspawned_agent_id);
        ASSERT_NE(enemy.agent_id, k_unspawned_agent_id);
        if (!hasAgent(host.state(), k_ego_agent_id)) {
            host.respawnLocal(makeAgent(0.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0}, false);
        }
        host.forceReady(k_ego_agent_id);
        for (int t = 0; t < 400 && host.match().phase != MatchPhase::k_live; ++t) {
            tickHost(host, link, {&mate, &enemy});
        }
        ASSERT_EQ(host.match().phase, MatchPhase::k_live);
        ASSERT_TRUE(host.killLocal());
        tickHost(host, link, {&mate, &enemy});
        ASSERT_EQ(host.match().phase, MatchPhase::k_live) << "the mate still stands for team 2";
        ASSERT_EQ(host.match().team_scores[2], 0);
        ASSERT_GT(host.match().team_scores[1], 0);
        ASSERT_TRUE(hasAgent(host.state(), mate.agent_id));

        TestClient probe{&probe_link};
        ProbeResult const r =
            probeJoin(host, link, probe, {TeamRequestData{TeamRequestKind::k_join_team, pick}},
                      requestFor(suit::SuitType::k_light), {&mate, &enemy}, 60);
        std::string const line = spawnRefusalLine(SpawnRefusal{SpawnRefusalKind::k_no_lives, 2});
        ASSERT_FALSE(r.welcomes_after_request.empty()) << int(pick);
        std::uint64_t const id = mintedId(r);
        if (pick == 2) {
            EXPECT_EQ(countLines(r.chat, line), 1u);
            EXPECT_EQ(id, k_unspawned_agent_id);
        } else {
            EXPECT_EQ(countLines(r.chat, line), 0u);
            ASSERT_NE(id, k_unspawned_agent_id);
            EXPECT_EQ(bodyTeam(host.state(), id), std::optional<std::uint8_t>{1});
        }
    }
}

// ---------------------------------------------------------------------------
// Every agent's loadout on the reliable stream after a Hello and after a map change.
// ---------------------------------------------------------------------------

// What one client saw over its reliable stream: every k_agent_loadouts row by agent id (a later row
// for an id overwrites an earlier one), the row count of each message, whether a Welcome carried
// in a k_reliable bundle had arrived before the first loadout message, and whether every loadout
// message came in a k_reliable bundle.
struct LoadoutsSeen {
    std::map<std::uint64_t, AgentLoadout> rows;
    std::vector<std::size_t> message_sizes;
    bool welcome_before_first_loadouts = false;
    bool all_loadouts_reliable = true;
};

// Runs `ticks` host ticks, unwrapping everything the client receives through `reliable` (acks go
// back out) and collecting the loadout rows in arrival order.
LoadoutsSeen collectLoadouts(GameHost& host, LoopbackLink& link, ReliableStream& reliable,
                             std::int64_t& reliable_ticks, int ticks) {
    LoadoutsSeen seen;
    bool welcome_seen = false;
    for (int t = 0; t < ticks; ++t) {
        link.advance();
        host.poll();
        host.tick();
        // Each received datagram's inner messages, flagged by whether a k_reliable bundle
        // carried them (a plain datagram passes unwrap unchanged).
        std::vector<std::pair<bool, std::vector<std::byte>>> inner;
        for (auto& [from, dg] : link.client().receive()) {
            bool const wrapped = messageType(dg) == MessageType::k_reliable;
            std::vector<std::vector<std::byte>> out;
            reliable.unwrap(std::move(dg), &out);
            for (std::vector<std::byte>& one : out) inner.emplace_back(wrapped, std::move(one));
        }
        for (std::vector<std::byte>& out : reliable.drainOutgoing(++reliable_ticks)) {
            link.client().send(std::move(out));
        }
        for (auto const& [wrapped, dg] : inner) {
            if (wrapped && messageType(dg) == MessageType::k_welcome) welcome_seen = true;
            if (messageType(dg) != MessageType::k_agent_loadouts) continue;
            if (!wrapped) seen.all_loadouts_reliable = false;
            if (seen.message_sizes.empty()) seen.welcome_before_first_loadouts = welcome_seen;
            std::vector<AgentLoadoutEntryData> const rows = decodeAgentLoadouts(dg);
            seen.message_sizes.push_back(rows.size());
            for (AgentLoadoutEntryData const& row : rows) seen.rows[row.agent_id] = row.loadout;
        }
    }
    return seen;
}

// An agent at a spread position whose small slot holds `weapon`.
PlayerState agentWithWeapon(std::uint64_t id, weapon::WeaponType weapon) {
    PlayerState agent = makeAgent(static_cast<double>(id) * 3.0, 5000.0, id);
    agent.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] = weapon;
    return agent;
}

// The ego and two bots, each with a different small-slot weapon.
WorldState egoAndTwoBotsOfDistinctLoadouts() {
    WorldState world;
    world.agents = {agentWithWeapon(k_ego_agent_id, weapon::WeaponType::k_chaingun_s),
                    agentWithWeapon(11, weapon::WeaponType::k_disc_launcher_s),
                    agentWithWeapon(12, weapon::WeaponType::k_pistol)};
    return world;
}

// Every agent of `world` has a row in `rows` equal to its spawn loadout, and no row names an agent
// the world lacks.
void expectRowsMatchWorld(std::map<std::uint64_t, AgentLoadout> const& rows,
                          WorldState const& world) {
    EXPECT_EQ(rows.size(), world.agents.size());
    for (PlayerState const& agent : world.agents) {
        auto const it = rows.find(agent.spawn.agent_id);
        ASSERT_NE(it, rows.end()) << "no loadout row for agent " << agent.spawn.agent_id;
        EXPECT_EQ(it->second.weapons, agent.spawn.loadout.weapons)
            << "agent " << agent.spawn.agent_id;
    }
}

TEST(GameHostLoadoutsOnJoin, HelloDeliversEveryAgentsLoadoutOnTheReliableStream) {
    WorldState const initial = egoAndTwoBotsOfDistinctLoadouts();
    LoopbackLink link;
    GameHost host(
        makeFlatMap(), initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    ReliableStream reliable;
    std::int64_t reliable_ticks = 0;
    link.client().send(encodeHello());

    // No spawn request: the joiner gets no body, so the world's agents stay the initial ones.
    LoadoutsSeen const seen = collectLoadouts(host, link, reliable, reliable_ticks, 30);
    ASSERT_FALSE(seen.message_sizes.empty()) << "no k_agent_loadouts after the Hello";
    EXPECT_TRUE(seen.all_loadouts_reliable) << "loadouts must ride the reliable stream";
    expectRowsMatchWorld(seen.rows, host.state());
}

TEST(GameHostLoadoutsOnJoin, HelloLoadoutsLeaveOnlyWithTheNextTick) {
    LoopbackLink link;
    GameHost host(
        makeFlatMap(), egoAndTwoBotsOfDistinctLoadouts(), &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    ReliableStream reliable;
    link.client().send(encodeHello());
    link.advance();
    host.poll();
    link.advance();

    bool welcome_before_tick = false;
    for (auto& [from, dg] : link.client().receive()) {
        std::vector<std::vector<std::byte>> inner;
        reliable.unwrap(std::move(dg), &inner);
        for (std::vector<std::byte> const& one : inner) {
            EXPECT_NE(messageType(one), MessageType::k_agent_loadouts)
                << "loadouts left before any tick";
            if (messageType(one) == MessageType::k_welcome) welcome_before_tick = true;
        }
    }
    EXPECT_TRUE(welcome_before_tick) << "the unreliable Welcome precedes the loadouts";

    std::int64_t reliable_ticks = 0;
    LoadoutsSeen const seen = collectLoadouts(host, link, reliable, reliable_ticks, 1);
    EXPECT_FALSE(seen.message_sizes.empty()) << "the next tick's drain carries the loadouts";
    EXPECT_TRUE(seen.all_loadouts_reliable);
}

TEST(GameHostLoadoutsOnJoin, MapChangeDeliversEveryAgentsLoadoutAfterTheWelcome) {
    WorldState const initial = egoAndTwoBotsOfDistinctLoadouts();
    LoopbackLink link;
    GameHost host(
        makeFlatMap(), initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    ReliableStream reliable;
    std::int64_t reliable_ticks = 0;
    link.client().send(encodeHello());
    ASSERT_FALSE(collectLoadouts(host, link, reliable, reliable_ticks, 30).message_sizes.empty());

    WorldState next = egoAndTwoBotsOfDistinctLoadouts();
    next.agents[1].spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_shotgun;
    host.changeMap("ubdev_testbed", makeFlatMap(), next);
    WorldState const after_change = host.state();

    LoadoutsSeen const seen = collectLoadouts(host, link, reliable, reliable_ticks, 30);
    ASSERT_FALSE(seen.message_sizes.empty()) << "no k_agent_loadouts after changeMap";
    EXPECT_TRUE(seen.welcome_before_first_loadouts)
        << "the map change's loadouts must follow its reliable Welcome";
    EXPECT_TRUE(seen.all_loadouts_reliable);
    expectRowsMatchWorld(seen.rows, after_change);
}

TEST(GameHostLoadoutsOnJoin, ManyAgentsSplitIntoMessagesOfAtMost255Rows) {
    WorldState initial;
    for (std::uint64_t id = 0; id < 300; ++id) {
        initial.agents.push_back(agentWithWeapon(
            id, id % 2 == 0 ? weapon::WeaponType::k_chaingun_s : weapon::WeaponType::k_shotgun));
    }
    LoopbackLink link;
    GameHost host(
        makeFlatMap(), initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    ReliableStream reliable;
    std::int64_t reliable_ticks = 0;
    link.client().send(encodeHello());

    LoadoutsSeen const seen = collectLoadouts(host, link, reliable, reliable_ticks, 30);
    ASSERT_FALSE(seen.message_sizes.empty()) << "no k_agent_loadouts after the Hello";
    for (std::size_t const size : seen.message_sizes) EXPECT_LE(size, 255u);
    expectRowsMatchWorld(seen.rows, host.state());
}

// ============================================================================
// Go-live respawn: the warmup -> live edge gives every body a fresh one
// ============================================================================

// A hold no other path stamps: a body carrying exactly this was built by the factory this tick
// (the sim counts it down every tick after).
constexpr NanosecondI64 k_go_live_hold = 300'000'000 * ns;

// The go-live factory: suit and weapons from the loadout, at the given column on the floor, with
// the recognisable hold.
GameHost::SpawnFactory goLiveFactory() {
    return [](Loadout const& loadout, double x, double y) {
        PlayerState p = makeAgent(x, 0.0, 0, loadout.suit);
        p.spawn.loadout.weapons = loadout.weapons;
        p.live.body.position.y = exactLengthFromMm(std::llround(y));
        p.live.body.prev_position = p.live.body.position;
        p.live.vitals.spawn_hold_remaining_ns = k_go_live_hold;
        return p;
    };
}

// flatFloor with one unlinked spawn zone per team: team 1 around (-5000, 0), team 2 around
// (5000, 0); the origin lies in neither.
GameMap twoSpawnZoneMap() {
    GameMap map = flatFloor();
    for (std::uint8_t team : {std::uint8_t{1}, std::uint8_t{2}}) {
        SpawnZone zone;
        zone.footprint.shape = RegionShape::k_circle;
        zone.footprint.center_x_mm = team == 1 ? -5000.0 : 5000.0;
        zone.footprint.center_y_mm = 0.0;
        zone.footprint.radius_mm = 1500.0;
        zone.team_id = team;
        map.spawn_zones.push_back(zone);
    }
    return map;
}

bool insideTeamSpawnZone(GameMap const& map, PlayerState const& agent, std::uint8_t team) {
    double const x = static_cast<double>(toMillimeters(agent.live.body.position.x));
    double const y = static_cast<double>(toMillimeters(agent.live.body.position.y));
    for (SpawnZone const& z : map.spawn_zones) {
        if (!zoneServesTeam(z, team)) continue;
        double const dx = x - z.footprint.center_x_mm;
        double const dy = y - z.footprint.center_y_mm;
        if (std::sqrt(dx * dx + dy * dy) <= z.footprint.radius_mm) return true;
    }
    return false;
}

TEST(GameHostForfeitTest, APromotedEntrantWithNoPickGetsTheDefaultLoadoutInItsTeamsZone) {
    GameMap const map = twoSpawnZoneMap();
    LoopbackLink link;
    Channel& c_link = link.addClient();
    std::vector<Loadout> built;  // every loadout the spawn factory received, in call order
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    GameHost host(
        map, std::move(initial), &link.server(),
        [&built](Loadout const& loadout, double x, double y) {
            built.push_back(loadout);
            PlayerState p = makeAgent(x, 0.0, 0, loadout.suit);
            p.live.body.position.y = exactLengthFromMm(std::llround(y));
            p.live.body.prev_position = p.live.body.position;
            return p;
        },
        256, 5);
    host.setModeRules(hostDuelRules(600));
    TestClient a{&link.client()};
    TestClient c{&c_link};
    a.agent_id = handshakeOn(host, link, *a.link, nullptr, suit::SuitType::k_medium, 2, &a.stream);
    c.agent_id = handshakeOn(host, link, *c.link, nullptr, suit::SuitType::k_medium, 2, &c.stream);
    auto const tick = [&] { tickHost(host, link, {&a, &c}); };
    ASSERT_NE(c.agent_id, k_unspawned_agent_id);
    tick();
    ASSERT_TRUE(isDuelistIn(host.match(), a.agent_id)) << "test setup: A holds a slot";
    ASSERT_FALSE(isDuelistIn(host.match(), c.agent_id)) << "test setup: C waits";
    host.changeMap("flat", map, WorldState{});
    for (int t = 0; t < 5; ++t) tick();
    ASSERT_EQ(host.match().phase, MatchPhase::k_warmup);
    ASSERT_FALSE(hasAgent(host.state(), c.agent_id)) << "test setup: the map change cleared C";

    std::size_t const calls_before = built.size();
    sendTeamRequest(a, TeamRequestKind::k_spectate, 0);
    for (int t = 0; t < 20 && !isDuelistIn(host.match(), c.agent_id); ++t) tick();
    ASSERT_TRUE(isDuelistIn(host.match(), c.agent_id)) << "test setup: A's forfeit promotes C";
    for (int t = 0; t < 5 && !hasAgent(host.state(), c.agent_id); ++t) tick();
    PlayerState const* body = nullptr;
    for (PlayerState const& agent : host.state().agents) {
        if (agent.spawn.agent_id == c.agent_id) body = &agent;
    }
    ASSERT_NE(body, nullptr) << "the promotion built a body";
    ASSERT_EQ(built.size(), calls_before + 1) << "test setup: the promotion is the only new body";
    ASSERT_NE(body->spawn.team_id, 0) << "test setup: C stands on a numbered team";
    suit::SuitType const first = k_unpicked_entrant_suits[0];
    EXPECT_EQ(built.back().suit, first);
    EXPECT_EQ(built.back().weapons, defaultLoadout(first).weapons);
    EXPECT_TRUE(insideTeamSpawnZone(map, *body, body->spawn.team_id));
}

bool freshFromFactory(PlayerState const& agent) {
    return agent.live.vitals.spawn_hold_remaining_ns == k_go_live_hold;
}

std::vector<std::uint64_t> welcomeIds(TestClient const& client) {
    std::vector<std::uint64_t> ids;
    for (std::vector<std::byte> const& dg : client.welcomes)
        ids.push_back(decodeWelcomeAgentId(dg));
    return ids;
}

// What one go-live run observed: the world on the tick before the edge, the edge tick and the
// live ticks after it, and every client's welcomes on the edge tick and after it.
struct GoLiveObserved {
    bool reached_live = false;
    WorldState before_edge;  // after the last warmup tick
    WorldState at_edge;      // after the tick that went live
    std::vector<WorldState> after_edge;
    std::vector<std::vector<std::uint64_t>> welcomes_at_edge;     // per client
    std::vector<std::vector<std::uint64_t>> welcomes_after_edge;  // per client
};

// One tick with every client sending a keep-alive input and pumped; welcomes of earlier ticks
// are dropped first.
void goLiveTick(GameHost& host, LoopbackLink& link, std::vector<TestClient*> const& clients) {
    for (TestClient* c : clients) {
        c->welcomes.clear();
        c->link->send(encodeInputs({PlayerControls{}}));
    }
    tickHost(host, link, clients);
}

// Ticks `host` until a tick moves the match from warmup to live, then `live_ticks` more.
GoLiveObserved runToGoLive(GameHost& host, LoopbackLink& link,
                           std::vector<TestClient*> const& clients, int live_ticks = 30) {
    GoLiveObserved seen;
    for (int t = 0; t < 3000; ++t) {
        seen.before_edge = host.state();
        goLiveTick(host, link, clients);
        if (host.match().phase == MatchPhase::k_live) {
            seen.reached_live = true;
            break;
        }
    }
    if (!seen.reached_live) return seen;
    seen.at_edge = host.state();
    for (TestClient* c : clients) seen.welcomes_at_edge.push_back(welcomeIds(*c));
    seen.welcomes_after_edge.resize(clients.size());
    for (int t = 0; t < live_ticks; ++t) {
        goLiveTick(host, link, clients);
        seen.after_edge.push_back(host.state());
        for (std::size_t i = 0; i < clients.size(); ++i) {
            for (std::uint64_t id : welcomeIds(*clients[i]))
                seen.welcomes_after_edge[i].push_back(id);
        }
    }
    return seen;
}

// A mode on two spawn zones: the ego (team 1 where the mode has teams, with a recorded respawnLocal
// inside its zone), a joiner (team 2, last request inside its zone), a team-2 bot standing at the
// origin (outside every zone) and a bodiless watcher.
struct ContinuousGoLive {
    GameMap map = twoSpawnZoneMap();
    LoopbackLink link;
    Channel& watcher_link = link.addClient();
    GameHost host;
    TestClient joiner{&link.client()};
    TestClient watcher{&watcher_link};
    std::uint64_t bot_id = 0;
    static constexpr std::int64_t k_ego_x = -5000;
    static constexpr std::int64_t k_ego_y = 300;
    static constexpr std::int64_t k_joiner_x = 5000;
    static constexpr std::int64_t k_joiner_y = 400;

    explicit ContinuousGoLive(ModeKind mode)
        : host(
              map,
              [] {
                  WorldState w;
                  w.agents = {makeAgent(0.0, 0.0, k_ego_agent_id)};
                  return w;
              }(),
              &link.server(), goLiveFactory(), 256, 5) {
        ModeRules rules = rulesFor(mode);
        rules.warmup_s = 1;
        rules.time_limit_s = 0;
        host.setModeRules(rules);
        bool const teams = rules.team_count > 0;  // roam: everyone on team 0
        if (teams) EXPECT_TRUE(host.requestLocalTeam(1));
        host.respawnLocal(
            goLiveFactory()(defaultLoadout(suit::SuitType::k_medium), static_cast<double>(k_ego_x),
                            static_cast<double>(k_ego_y)),
            Vec3d{1.0, 0.0, 0.0}, false);
        PlayerState bot = makeAgent(0.0, 0.0, 0, suit::SuitType::k_medium);
        bot.spawn.team_id = teams ? 2 : 0;
        bot_id = host.addBot(bot);

        watcher_link.send(encodeHello());
        joiner.agent_id = teams
                              ? handshakeWithTeamPick(host, link, *joiner.link, joiner.stream, 2,
                                                      suit::SuitType::k_medium)
                              : handshakeOn(host, link, *joiner.link, nullptr,
                                            suit::SuitType::k_medium, std::nullopt, &joiner.stream);
        // The joiner's last request: a point inside its team's zone, nobody of its team near,
        // sent once the spawn request limit has passed.
        for (std::int64_t t = 0; t < k_spawn_request_min_interval_ns / k_physics_tick_ns; ++t) {
            goLiveTick(host, link, {&joiner, &watcher});
        }
        joiner.link->send(encodeSpawnRequest(
            SpawnRequestData{defaultLoadout(suit::SuitType::k_medium), k_joiner_x, k_joiner_y}));
        for (int t = 0; t < 5; ++t) goLiveTick(host, link, {&joiner, &watcher});
    }
};

void expectGoLiveRespawnInContinuousMode(ModeKind mode) {
    ContinuousGoLive rig(mode);
    ASSERT_NE(rig.joiner.agent_id, k_unspawned_agent_id);
    ASSERT_EQ(rig.host.match().phase, MatchPhase::k_warmup) << "setup";
    std::uint64_t const ids[] = {k_ego_agent_id, rig.joiner.agent_id, rig.bot_id};
    for (std::uint64_t id : ids) ASSERT_TRUE(hasAgent(rig.host.state(), id)) << "setup " << id;
    std::size_t const bodies_before = rig.host.state().agents.size();
    std::map<std::uint64_t, std::uint8_t> const teams_before(rig.host.match().teams.begin(),
                                                             rig.host.match().teams.end());
    rig.host.forceReady(k_ego_agent_id);

    GoLiveObserved const seen = runToGoLive(rig.host, rig.link, {&rig.joiner, &rig.watcher});
    ASSERT_TRUE(seen.reached_live) << "setup: the forced-ready warmup never went live";

    for (std::uint64_t id : ids) {
        PlayerState const* before = agentIn(seen.before_edge, id);
        PlayerState const* at = agentIn(seen.at_edge, id);
        ASSERT_NE(before, nullptr) << id;
        ASSERT_NE(at, nullptr) << "a bodied agent lost its body at go-live: " << id;
        EXPECT_FALSE(freshFromFactory(*before)) << "replaced before the edge: " << id;
        EXPECT_TRUE(freshFromFactory(*at)) << "not given a fresh factory body at the edge: " << id;
        EXPECT_FALSE(at->spawn.hold_until_release) << id;
        EXPECT_EQ(rig.host.match().teams.at(id), teams_before.at(id)) << id;
        for (WorldState const& w : seen.after_edge) {
            PlayerState const* later = agentIn(w, id);
            ASSERT_NE(later, nullptr) << id;
            EXPECT_FALSE(freshFromFactory(*later)) << "replaced again on a live tick: " << id;
        }
    }
    EXPECT_EQ(seen.at_edge.agents.size(), bodies_before) << "the bodiless watcher got a body";

    // Welcomes: the joiner exactly one with its id at the edge; the watcher none; none after.
    EXPECT_EQ(seen.welcomes_at_edge[0], std::vector<std::uint64_t>{rig.joiner.agent_id});
    EXPECT_TRUE(seen.welcomes_at_edge[1].empty());
    EXPECT_TRUE(seen.welcomes_after_edge[0].empty());
    EXPECT_TRUE(seen.welcomes_after_edge[1].empty());

    // Placement: the joiner and the ego at their own last requests, the bot inside its zone.
    PlayerState const* joiner = agentIn(seen.at_edge, rig.joiner.agent_id);
    EXPECT_EQ(toMillimeters(joiner->live.body.position.x), ContinuousGoLive::k_joiner_x);
    EXPECT_EQ(toMillimeters(joiner->live.body.position.y), ContinuousGoLive::k_joiner_y);
    PlayerState const* ego = agentIn(seen.at_edge, k_ego_agent_id);
    EXPECT_EQ(toMillimeters(ego->live.body.position.x), ContinuousGoLive::k_ego_x);
    EXPECT_EQ(toMillimeters(ego->live.body.position.y), ContinuousGoLive::k_ego_y);
    PlayerState const* bot = agentIn(seen.at_edge, rig.bot_id);
    EXPECT_TRUE(insideTeamSpawnZone(rig.map, *bot, 2))
        << "the bot was not placed in a zone of its team";
    bool marker_seen = false;
    for (SpawnMarkerEntryData const& m : rig.host.spawnMarkers()) {
        if (m.agent_id != rig.joiner.agent_id) continue;
        marker_seen = true;
        EXPECT_EQ(m.marker.x_mm, ContinuousGoLive::k_joiner_x);
        EXPECT_EQ(m.marker.y_mm, ContinuousGoLive::k_joiner_y);
    }
    EXPECT_TRUE(marker_seen);
}

TEST(GameHostGoLiveTest, TdmGoLiveGivesEveryBodyAFreshOneAtItsSpawnAndWelcomesTheJoinerOnce) {
    expectGoLiveRespawnInContinuousMode(ModeKind::k_tdm);
}

// Roam has no warmup, so nothing ever triggers the go-live respawn.
TEST(GameHostGoLiveTest, RoamNeverReplacesABody) {
    ContinuousGoLive rig(ModeKind::k_roam);
    ASSERT_NE(rig.joiner.agent_id, k_unspawned_agent_id);
    for (int t = 0; t < 600; ++t) {
        goLiveTick(rig.host, rig.link, {&rig.joiner, &rig.watcher});
        ASSERT_NE(rig.host.match().phase, MatchPhase::k_warmup);
        for (PlayerState const& agent : rig.host.state().agents) {
            ASSERT_FALSE(freshFromFactory(agent))
                << "tick " << t << " agent " << agent.spawn.agent_id;
        }
        ASSERT_TRUE(rig.joiner.welcomes.empty()) << "tick " << t;
        ASSERT_TRUE(rig.watcher.welcomes.empty()) << "tick " << t;
    }
}

// --- go-live respawn builds the last spawn request's loadout ---

// Sends the rig's joiner a reserve-only spawn request at its usual spot with `loadout`, a few
// ticks pumped so the host has it.
void sendReserveOnlyPick(ContinuousGoLive& rig, Loadout const& loadout) {
    SpawnRequestData request{loadout, ContinuousGoLive::k_joiner_x, ContinuousGoLive::k_joiner_y};
    request.reserve_only = true;
    rig.joiner.link->send(encodeSpawnRequest(request));
    for (int t = 0; t < 5; ++t) goLiveTick(rig.host, rig.link, {&rig.joiner, &rig.watcher});
}

// The weapons the go-live factory gives a body of `loadout`.
std::array<weapon::WeaponType, k_inventory_slot_count> factoryWeapons(Loadout const& loadout) {
    return goLiveFactory()(loadout, 0.0, 0.0).spawn.loadout.weapons;
}

// A medium loadout whose weapons differ from the medium default's.
Loadout otherMediumLoadout() {
    Loadout b = defaultLoadout(suit::SuitType::k_medium);
    b.weapons = defaultLoadout(suit::SuitType::k_light).weapons;
    return sanitizeLoadout(b);
}

TEST(GameHostGoLiveTest, AJoinersReserveOnlyPickOfAnotherSuitIsTheBodyItGoesLiveIn) {
    ContinuousGoLive rig(ModeKind::k_tdm);
    ASSERT_NE(rig.joiner.agent_id, k_unspawned_agent_id);
    PlayerState const* before = agentIn(rig.host.state(), rig.joiner.agent_id);
    ASSERT_NE(before, nullptr);
    ASSERT_EQ(before->spawn.suit_type, suit::SuitType::k_medium) << "setup: alive in A";
    Loadout const b = defaultLoadout(suit::SuitType::k_light);
    sendReserveOnlyPick(rig, b);
    ASSERT_EQ(agentIn(rig.host.state(), rig.joiner.agent_id)->spawn.suit_type,
              suit::SuitType::k_medium)
        << "a reserve-only request must not touch the body";
    rig.host.forceReady(k_ego_agent_id);

    GoLiveObserved const seen = runToGoLive(rig.host, rig.link, {&rig.joiner, &rig.watcher});
    ASSERT_TRUE(seen.reached_live);
    PlayerState const* at = agentIn(seen.at_edge, rig.joiner.agent_id);
    ASSERT_NE(at, nullptr);
    EXPECT_TRUE(freshFromFactory(*at));
    EXPECT_EQ(at->spawn.suit_type, suit::SuitType::k_light);
    EXPECT_EQ(at->spawn.loadout.weapons, factoryWeapons(b));
    EXPECT_EQ(seen.welcomes_at_edge[0], std::vector<std::uint64_t>{rig.joiner.agent_id});
    EXPECT_TRUE(seen.welcomes_after_edge[0].empty());
}

TEST(GameHostGoLiveTest, AJoinersReserveOnlyPickOfTheSameSuitGoesLiveWithItsWeapons) {
    ContinuousGoLive rig(ModeKind::k_ctf);
    ASSERT_NE(rig.joiner.agent_id, k_unspawned_agent_id);
    Loadout const b = otherMediumLoadout();
    ASSERT_NE(factoryWeapons(b),
              agentIn(rig.host.state(), rig.joiner.agent_id)->spawn.loadout.weapons)
        << "setup: B's weapons must differ from the body's";
    sendReserveOnlyPick(rig, b);
    rig.host.forceReady(k_ego_agent_id);

    GoLiveObserved const seen = runToGoLive(rig.host, rig.link, {&rig.joiner, &rig.watcher});
    ASSERT_TRUE(seen.reached_live);
    PlayerState const* at = agentIn(seen.at_edge, rig.joiner.agent_id);
    ASSERT_NE(at, nullptr);
    EXPECT_TRUE(freshFromFactory(*at));
    EXPECT_EQ(at->spawn.suit_type, suit::SuitType::k_medium);
    EXPECT_EQ(at->spawn.loadout.weapons, factoryWeapons(b));
}

TEST(GameHostGoLiveTest, TheEgosReserveOnlyRespawnLocalIsTheBodyItGoesLiveIn) {
    ContinuousGoLive rig(ModeKind::k_tdm);
    Loadout const b = defaultLoadout(suit::SuitType::k_light);
    rig.host.respawnLocal(goLiveFactory()(b, static_cast<double>(ContinuousGoLive::k_ego_x),
                                          static_cast<double>(ContinuousGoLive::k_ego_y)),
                          Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/true);
    ASSERT_EQ(agentIn(rig.host.state(), k_ego_agent_id)->spawn.suit_type, suit::SuitType::k_medium)
        << "a reserve-only respawnLocal must not touch the body";
    rig.host.forceReady(k_ego_agent_id);

    GoLiveObserved const seen = runToGoLive(rig.host, rig.link, {&rig.joiner, &rig.watcher});
    ASSERT_TRUE(seen.reached_live);
    PlayerState const* ego = agentIn(seen.at_edge, k_ego_agent_id);
    ASSERT_NE(ego, nullptr);
    EXPECT_TRUE(freshFromFactory(*ego));
    EXPECT_EQ(ego->spawn.suit_type, suit::SuitType::k_light);
    EXPECT_EQ(ego->spawn.loadout.weapons, factoryWeapons(b));
}

TEST(GameHostGoLiveTest, ABotGoesLiveInItsOwnSuitAndWeapons) {
    ContinuousGoLive rig(ModeKind::k_tdm);
    PlayerState const* bot = agentIn(rig.host.state(), rig.bot_id);
    ASSERT_NE(bot, nullptr);
    suit::SuitType const suit = bot->spawn.suit_type;
    auto const weapons = bot->spawn.loadout.weapons;
    rig.host.forceReady(k_ego_agent_id);

    GoLiveObserved const seen = runToGoLive(rig.host, rig.link, {&rig.joiner, &rig.watcher});
    ASSERT_TRUE(seen.reached_live);
    PlayerState const* at = agentIn(seen.at_edge, rig.bot_id);
    ASSERT_NE(at, nullptr);
    EXPECT_TRUE(freshFromFactory(*at));
    EXPECT_EQ(at->spawn.suit_type, suit);
    EXPECT_EQ(at->spawn.loadout.weapons, factoryWeapons(Loadout{suit, weapons}));
}

// Heavy closed (0 thirds, as the duel preset closes it): the reserve-only heavy pick is refused at
// go-live and the joiner is still respawned, in its body's loadout.
TEST(GameHostGoLiveTest, AReserveOnlyPickOverTheSuitCapGoesLiveInTheBodysLoadout) {
    ContinuousGoLive rig(ModeKind::k_tdm);
    ModeRules rules = rulesFor(ModeKind::k_tdm);
    rules.warmup_s = 1;
    rules.time_limit_s = 0;
    rules.suit_cap_thirds[static_cast<std::size_t>(suit::SuitType::k_heavy)] = 0;
    rig.host.setModeRules(rules);
    for (int t = 0; t < 5; ++t) goLiveTick(rig.host, rig.link, {&rig.joiner, &rig.watcher});
    ASSERT_EQ(rig.host.match().phase, MatchPhase::k_warmup) << "setup";
    PlayerState const* before = agentIn(rig.host.state(), rig.joiner.agent_id);
    ASSERT_NE(before, nullptr) << "setup: the rules change kept the joiner's body";
    suit::SuitType const a_suit = before->spawn.suit_type;
    auto const a_weapons = before->spawn.loadout.weapons;
    sendReserveOnlyPick(rig, defaultLoadout(suit::SuitType::k_heavy));
    rig.host.forceReady(k_ego_agent_id);

    GoLiveObserved const seen = runToGoLive(rig.host, rig.link, {&rig.joiner, &rig.watcher});
    ASSERT_TRUE(seen.reached_live);
    PlayerState const* at = agentIn(seen.at_edge, rig.joiner.agent_id);
    ASSERT_NE(at, nullptr);
    EXPECT_TRUE(freshFromFactory(*at)) << "the refused pick must not cost the fresh body";
    EXPECT_EQ(at->spawn.suit_type, a_suit);
    EXPECT_EQ(at->spawn.loadout.weapons, factoryWeapons(Loadout{a_suit, a_weapons}));
}

// Smoke: a listen host and one joiner in tdm warmup over the loopback link. Both pick a second
// loadout while alive through their spawn-request paths, both type /ready; on the go-live tick
// both bodies carry the picked suit and sit in the spawn hold, and the joiner was welcomed once.
TEST(GameHostSmokeTest, WarmupLoadoutPicksWhileAliveAreTheBodiesTheMatchGoesLiveIn) {
    ContinuousGoLive rig(ModeKind::k_tdm);
    ASSERT_NE(rig.joiner.agent_id, k_unspawned_agent_id);
    Loadout const pick = defaultLoadout(suit::SuitType::k_light);
    rig.host.respawnLocal(goLiveFactory()(pick, static_cast<double>(ContinuousGoLive::k_ego_x),
                                          static_cast<double>(ContinuousGoLive::k_ego_y)),
                          Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/true);
    sendReserveOnlyPick(rig, pick);

    std::vector<TestClient*> const clients{&rig.joiner, &rig.watcher};
    std::vector<std::uint64_t> joiner_welcomes;
    auto const tick = [&] {
        for (TestClient* c : clients) {
            c->welcomes.clear();
            c->link->send(encodeInputs({PlayerControls{}}));
        }
        tickHost(rig.host, rig.link, clients);
        for (std::uint64_t id : welcomeIds(rig.joiner)) joiner_welcomes.push_back(id);
        for (PendingCommand const& p : rig.host.takePendingCommands()) {
            if (auto const* ready = std::get_if<ReadyCommand>(&p.command)) {
                rig.host.toggleReady(ready->agent_id);
            }
        }
    };
    rig.host.postLocalChat(ChatScope::k_all, "/ready");
    rig.joiner.stream.send(encodeChat(ChatMessage{ChatScope::k_all, "/ready"}));
    bool live = false;
    for (int t = 0; t < 6000 && !live; ++t) {
        tick();
        live = rig.host.match().phase == MatchPhase::k_live;
    }
    ASSERT_TRUE(live) << "the readied warmup never went live";
    for (std::uint64_t id : {k_ego_agent_id, rig.joiner.agent_id}) {
        PlayerState const* at = agentIn(rig.host.state(), id);
        ASSERT_NE(at, nullptr) << id;
        EXPECT_EQ(at->spawn.suit_type, suit::SuitType::k_light) << id;
        EXPECT_TRUE(freshFromFactory(*at)) << "not in the go-live spawn hold: " << id;
    }
    EXPECT_EQ(joiner_welcomes, std::vector<std::uint64_t>{rig.joiner.agent_id});
}

// The ego and joiner A on the ladder of a host whose factory stamps the go-live hold; C behind.
struct DuelGoLive {
    GameMap map = makeFlatMap();
    LoopbackLink link;
    Channel& c_link = link.addClient();
    GameHost host;
    TestClient a{&link.client()};
    TestClient c{&c_link};

    explicit DuelGoLive(std::int32_t warmup_s)
        : host(
              map,
              [] {
                  WorldState w;
                  w.agents = {makeAgent(0.0, 0.0, k_ego_agent_id, suit::SuitType::k_medium)};
                  return w;
              }(),
              &link.server(), goLiveFactory(), 256, 5) {
        host.setModeRules(hostDuelRules(warmup_s));
        a.agent_id =
            handshakeOn(host, link, *a.link, nullptr, suit::SuitType::k_medium, 2, &a.stream);
        c.agent_id =
            handshakeOn(host, link, *c.link, nullptr, suit::SuitType::k_medium, 2, &c.stream);
        for (int t = 0; t < 5; ++t) goLiveTick(host, link, {&a, &c});
    }
};

TEST(GameHostGoLiveTest, DuelGoLiveRespawnsBothDuelistsAndLeavesTheLadderEntrantBodiless) {
    DuelGoLive d(1);
    ASSERT_NE(d.a.agent_id, k_unspawned_agent_id);
    ASSERT_NE(d.c.agent_id, k_unspawned_agent_id);
    ASSERT_TRUE(isDuelistIn(d.host.match(), d.a.agent_id)) << "setup: A holds the second slot";
    ASSERT_FALSE(isDuelistIn(d.host.match(), d.c.agent_id)) << "setup: C waits on the ladder";
    d.host.forceReady(k_ego_agent_id);

    GoLiveObserved const seen = runToGoLive(d.host, d.link, {&d.a, &d.c});
    ASSERT_TRUE(seen.reached_live) << "setup: the forced-ready duel warmup never went live";
    for (std::uint64_t id : {k_ego_agent_id, d.a.agent_id}) {
        PlayerState const* before = agentIn(seen.before_edge, id);
        PlayerState const* at = agentIn(seen.at_edge, id);
        ASSERT_NE(before, nullptr) << id;
        ASSERT_NE(at, nullptr) << id;
        EXPECT_FALSE(freshFromFactory(*before)) << "replaced before the edge: " << id;
        EXPECT_TRUE(freshFromFactory(*at)) << "not given a fresh factory body at the edge: " << id;
        EXPECT_FALSE(at->spawn.hold_until_release) << id;
        for (WorldState const& w : seen.after_edge) {
            if (PlayerState const* later = agentIn(w, id)) {
                EXPECT_FALSE(freshFromFactory(*later)) << "replaced again on a live tick: " << id;
            }
        }
    }
    EXPECT_EQ(agentIn(seen.at_edge, d.c.agent_id), nullptr) << "the ladder entrant got a body";
    EXPECT_EQ(seen.welcomes_at_edge[0], std::vector<std::uint64_t>{d.a.agent_id});
    EXPECT_TRUE(seen.welcomes_at_edge[1].empty()) << "the ladder entrant was welcomed";
    EXPECT_TRUE(seen.welcomes_after_edge[0].empty());
    EXPECT_TRUE(seen.welcomes_after_edge[1].empty());
}

// A queued duel joiner that already sent a spawn request is promoted when duelist A forfeits; the
// tick that promotes it also sends it the Welcome whose world holds its new body.
TEST(GameHostGoLiveTest, APromotedDuelJoinerIsWelcomedWithItsBodyOnThePromotingTick) {
    DuelGoLive d(600);
    ASSERT_NE(d.c.agent_id, k_unspawned_agent_id);
    ASSERT_FALSE(isDuelistIn(d.host.match(), d.c.agent_id)) << "setup: C waits on the ladder";
    ASSERT_FALSE(hasAgent(d.host.state(), d.c.agent_id)) << "setup: C is bodiless while queued";

    sendTeamRequest(d.a, TeamRequestKind::k_spectate, 0);
    bool promoted = false;
    for (int t = 0; t < 50 && !promoted; ++t) {
        goLiveTick(d.host, d.link, {&d.a, &d.c});
        promoted = isDuelistIn(d.host.match(), d.c.agent_id);
    }
    ASSERT_TRUE(promoted) << "setup: A's forfeit never promoted C";
    ASSERT_TRUE(hasAgent(d.host.state(), d.c.agent_id)) << "setup: the promotion built no body";
    ASSERT_EQ(welcomeIds(d.c), std::vector<std::uint64_t>{d.c.agent_id})
        << "the promoting tick must send C exactly one Welcome with its id";
    EXPECT_TRUE(hasAgent(decodeWelcomeWorld(d.c.welcomes[0]), d.c.agent_id));
}

// Smoke: a dedicated-server duel (no ego body), two joiners promoted and spawned in warmup, forced
// ready into live. Each joiner is welcomed at go-live; A's own fire actions, aimed at B, damage B
// only once B's hold has run out, and B's death ends the round for A's team.
TEST(GameHostSmokeTest, DuelGoLiveWelcomesBothJoinersAndAJoinersFireEndsTheRound) {
    GameMap const map = flatFloor();
    LoopbackLink link;
    Channel& b_link = link.addClient();
    GameHost host(
        map, WorldState{}, &link.server(),
        [](Loadout const& loadout, double x, double y) {
            PlayerState p = goLiveFactory()(loadout, x, y);
            p.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
                weapon::WeaponType::k_chaingun_s;
            return p;
        },
        256, 5);
    host.setModeRules(hostDuelRules(1));
    TestClient a{&link.client()};
    TestClient b{&b_link};
    a.agent_id = handshakeWithTeamPick(host, link, *a.link, a.stream, 1, suit::SuitType::k_medium);
    b.agent_id = handshakeWithTeamPick(host, link, *b.link, b.stream, 2, suit::SuitType::k_medium);
    ASSERT_NE(a.agent_id, k_unspawned_agent_id);
    ASSERT_NE(b.agent_id, k_unspawned_agent_id);
    // Apart on the floor, so the go-live respawn keeps them apart.
    a.link->send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_medium), -3000, 0}));
    b.link->send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_medium), 3000, 0}));
    for (int t = 0; t < 5; ++t) goLiveTick(host, link, {&a, &b});
    ASSERT_EQ(host.match().phase, MatchPhase::k_warmup) << "setup";
    ASSERT_TRUE(hasAgent(host.state(), a.agent_id)) << "setup: A spawned in warmup";
    ASSERT_TRUE(hasAgent(host.state(), b.agent_id)) << "setup: B spawned in warmup";
    host.forceReady(a.agent_id);

    GoLiveObserved const seen = runToGoLive(host, link, {&a, &b}, 0);
    ASSERT_TRUE(seen.reached_live) << "the forced-ready duel never went live";
    EXPECT_EQ(seen.welcomes_at_edge[0], std::vector<std::uint64_t>{a.agent_id});
    EXPECT_EQ(seen.welcomes_at_edge[1], std::vector<std::uint64_t>{b.agent_id});

    // A fires the chaingun at B every tick from go-live on, as its client predicts it.
    PlayerState const* b_body = agentIn(host.state(), b.agent_id);
    ASSERT_NE(b_body, nullptr);
    ASSERT_GT(b_body->live.vitals.spawn_hold_remaining_ns, 0 * ns) << "setup: B starts held";
    std::int32_t pool = b_body->live.vitals.armor + b_body->live.vitals.shield;
    bool damaged = false;
    bool round_over = false;
    std::uint64_t next_action_seq = 1;
    for (int t = 0; t < 3000 && !round_over; ++t) {
        b_body = agentIn(host.state(), b.agent_id);
        if (b_body == nullptr) break;
        PlayerInputState in;
        in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        in.controls.fire_held = true;
        in.intents.fire_pressed = true;
        in.controls.aim_target = b_body->live.body.position;
        GameClient client(map, a.agent_id, host.state(), 64, next_action_seq);
        sendPredicted(client, in, *a.link);
        next_action_seq = client.nextActionSeq();
        b.link->send(encodeInputs({PlayerControls{}}));
        tickHost(host, link, {&a, &b});

        if (PlayerState const* now = agentIn(host.state(), b.agent_id)) {
            std::int32_t const now_pool = now->live.vitals.armor + now->live.vitals.shield;
            if (now_pool < pool && !damaged) {
                damaged = true;
                EXPECT_EQ(now->live.vitals.spawn_hold_remaining_ns, 0 * ns)
                    << "B took damage while its spawn hold was still running";
            }
            pool = now_pool;
        } else {
            damaged = true;  // killed outright within one tick
        }
        for (MatchEventData const& e : a.match_events) {
            if (e.kind == MatchEventKind::k_round_end) round_over = true;
        }
    }
    for (int t = 0; t < 20; ++t) tickHost(host, link, {&a, &b});  // reliable catch-up
    EXPECT_TRUE(damaged) << "A's fire never damaged B";
    auto const round_end =
        std::find_if(a.match_events.begin(), a.match_events.end(),
                     [](MatchEventData const& e) { return e.kind == MatchEventKind::k_round_end; });
    ASSERT_NE(round_end, a.match_events.end()) << "B's death never ended the round";
    EXPECT_EQ(round_end->winner_team, 1) << "the round must go to the shooter's team";
    EXPECT_EQ(round_end->subject_agent, a.agent_id);
}

// ============================================================================
// Shootout through the host
// ============================================================================

ModeRules hostShootoutRules(std::uint32_t time_limit_s) {
    ModeRules rules = rulesFor(ModeKind::k_shootout);
    rules.warmup_s = 0;  // warmup holds until the humans ready
    rules.time_limit_s = time_limit_s;
    rules.intermission_s = 1;
    return rules;
}

PlayerState const* bodyOf(WorldState const& world, std::uint64_t id) {
    for (PlayerState const& p : world.agents) {
        if (p.spawn.agent_id == id) return &p;
    }
    return nullptr;
}

std::optional<MatchEventData> firstEvent(std::vector<MatchEventData> const& events,
                                         MatchEventKind kind) {
    for (MatchEventData const& e : events) {
        if (e.kind == kind) return e;
    }
    return std::nullopt;
}

// The ego (pre-composed body, so the first ladder entrant) and joiner A on team 1, joiner B
// alone on team 2; every joiner spawned in warmup through its own spawn request.
struct WireShootout {
    GameMap map = makeFlatMap();
    LoopbackLink link;
    Channel& b_link = link.addClient();
    GameHost host;
    TestClient a{&link.client()};
    TestClient b{&b_link};

    explicit WireShootout(std::uint32_t time_limit_s, NanosecondI64 factory_hold = 0 * ns)
        : host(
              map,
              [] {
                  WorldState w;
                  w.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
                  return w;
              }(),
              &link.server(),
              [factory_hold](Loadout const& loadout, double x, double y) {
                  PlayerState p = makeAgent(x, y, 0, loadout.suit);
                  p.spawn.loadout.weapons = loadout.weapons;
                  p.live.vitals.spawn_hold_remaining_ns = factory_hold;
                  return p;
              },
              256, 5) {
        host.setModeRules(hostShootoutRules(time_limit_s));
        EXPECT_TRUE(host.requestLocalTeam(1));
        a.agent_id =
            handshakeOn(host, link, *a.link, nullptr, suit::SuitType::k_light, 1, &a.stream);
        b.agent_id =
            handshakeOn(host, link, *b.link, nullptr, suit::SuitType::k_light, 2, &b.stream);
    }
    void tick() { tickHost(host, link, {&a, &b}); }
    [[nodiscard]] std::uint64_t fighter(std::uint8_t team) const {
        return shootoutFighter(host.match(), team).value_or(k_unspawned_agent_id);
    }
    [[nodiscard]] std::uint64_t teamMateOf(std::uint64_t id) const {
        return id == k_ego_agent_id ? a.agent_id : k_ego_agent_id;
    }
    void kill(std::uint64_t id) {
        if (id == k_ego_agent_id) {
            EXPECT_TRUE(host.killLocal());
        } else {
            a.stream.send(encodeSuicideRequest());
        }
    }
    // Readies everyone and ticks to the go-live tick; false when it never comes.
    bool goLive() {
        host.forceReady(k_ego_agent_id);
        for (int t = 0; t < 1000; ++t) {
            tick();
            if (host.match().phase == MatchPhase::k_live) return true;
        }
        return false;
    }
};

void expectFreshFighterBody(WorldState const& world, std::uint64_t id) {
    PlayerState const* p = bodyOf(world, id);
    ASSERT_NE(p, nullptr) << "fighter " << id << " has a body";
    EXPECT_FALSE(p->spawn.hold_until_release);
    EXPECT_EQ(p->live.vitals.armor, suit::describe(p->spawn.suit_type).armor);
}

// Smoke: going live, a replacement mid-round, the round end and the next round's fresh bodies,
// all through the host's own tick.
TEST(GameHostShootoutTest, FightersStandFreshAtEachRoundAndAReplacementLeavesTheSurvivorAlone) {
    WireShootout s(1);
    ASSERT_NE(s.a.agent_id, k_unspawned_agent_id);
    ASSERT_NE(s.b.agent_id, k_unspawned_agent_id);
    s.host.respawnLocal(makeAgent(0.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0}, false);
    s.tick();
    ASSERT_EQ(s.host.match().phase, MatchPhase::k_warmup);
    std::size_t const b_welcomes = s.b.welcomes.size();

    // 1. Going live: exactly the two fighters stand, fresh and unheld.
    ASSERT_TRUE(s.goLive());
    std::uint64_t const first = s.fighter(1);
    ASSERT_TRUE(first == k_ego_agent_id || first == s.a.agent_id);
    ASSERT_EQ(s.fighter(2), s.b.agent_id);
    EXPECT_EQ(s.host.state().agents.size(), 2u);
    expectFreshFighterBody(s.host.state(), first);
    expectFreshFighterBody(s.host.state(), s.b.agent_id);
    for (int t = 0; t < 5; ++t) s.tick();
    EXPECT_GT(s.b.welcomes.size(), b_welcomes) << "B got a body at go-live";

    // 2. Let the bout clock drain B, then team 1's fighter falls and its mate replaces it.
    std::int32_t const b_full = suit::describe(suit::SuitType::k_light).armor;
    for (int t = 0; t < 2000 && bodyOf(s.host.state(), s.b.agent_id) != nullptr &&
                    bodyOf(s.host.state(), s.b.agent_id)->live.vitals.armor == b_full;
         ++t) {
        s.tick();
    }
    ASSERT_NE(bodyOf(s.host.state(), s.b.agent_id), nullptr);
    ASSERT_LT(bodyOf(s.host.state(), s.b.agent_id)->live.vitals.armor, b_full);
    ASSERT_EQ(s.fighter(1), first);
    std::uint64_t const second = s.teamMateOf(first);
    std::size_t const a_welcomes = s.a.welcomes.size();
    s.kill(first);
    PlayerState b_before = *bodyOf(s.host.state(), s.b.agent_id);
    for (int t = 0; t < 50 && hasAgent(s.host.state(), first); ++t) {
        b_before = *bodyOf(s.host.state(), s.b.agent_id);
        s.tick();
    }
    ASSERT_FALSE(hasAgent(s.host.state(), first));
    for (int t = 0; t < 10 && !hasAgent(s.host.state(), second); ++t) s.tick();
    ASSERT_EQ(s.fighter(1), second);
    PlayerState const* replacement = bodyOf(s.host.state(), second);
    ASSERT_NE(replacement, nullptr) << "the replacement fighter gets a body";
    EXPECT_FALSE(replacement->spawn.hold_until_release);
    PlayerState const* b_after = bodyOf(s.host.state(), s.b.agent_id);
    ASSERT_NE(b_after, nullptr);
    EXPECT_EQ(b_after->live.vitals.armor, b_before.live.vitals.armor)
        << "the survivor is not healed";
    EXPECT_QUANTITY_EQ(b_after->live.body.position.x, b_before.live.body.position.x);
    EXPECT_QUANTITY_EQ(b_after->live.body.position.z, b_before.live.body.position.z);
    if (second == s.a.agent_id) {
        for (int t = 0; t < 5; ++t) s.tick();
        EXPECT_GT(s.a.welcomes.size(), a_welcomes) << "A got a body, so a k_welcome";
    }

    // 3. Team 1's last fighter falls: the round goes to team 2.
    s.kill(second);
    std::optional<MatchEventData> round_end;
    for (int t = 0; t < 50 && !round_end; ++t) {
        s.tick();
        round_end = firstEvent(s.host.matchEvents(), MatchEventKind::k_round_end);
    }
    ASSERT_TRUE(round_end.has_value());
    EXPECT_EQ(round_end->winner_team, 2);
    ASSERT_EQ(s.host.match().phase, MatchPhase::k_intermission);

    // 4. Through the intermission: B opens the next round in a fresh, full body.
    for (int t = 0; t < 1000 && s.host.match().phase != MatchPhase::k_live; ++t) s.tick();
    ASSERT_EQ(s.host.match().phase, MatchPhase::k_live);
    ASSERT_EQ(s.fighter(2), s.b.agent_id);
    expectFreshFighterBody(s.host.state(), s.b.agent_id);
    expectFreshFighterBody(s.host.state(), s.fighter(1));
    EXPECT_EQ(s.host.state().agents.size(), 2u);
}

// The fighter spawn uses the factory's timed hold, never hold_until_release: at go-live and for
// a mid-round replacement.
TEST(GameHostShootoutTest, AFreshFighterBodyIsInTheSpawnFactorysTimedHold) {
    WireShootout s(0, 250'000'000 * ns);
    ASSERT_NE(s.b.agent_id, k_unspawned_agent_id);
    s.host.respawnLocal(makeAgent(0.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0}, false);
    ASSERT_TRUE(s.goLive());
    for (std::uint64_t const id : {s.fighter(1), s.fighter(2)}) {
        PlayerState const* p = bodyOf(s.host.state(), id);
        ASSERT_NE(p, nullptr);
        EXPECT_GT(toNanos(p->live.vitals.spawn_hold_remaining_ns), 0) << "fighter " << id;
        EXPECT_FALSE(p->spawn.hold_until_release);
    }
    std::uint64_t const first = s.fighter(1);
    std::uint64_t const second = s.teamMateOf(first);
    for (int t = 0; t < 100; ++t) s.tick();  // the go-live hold runs out
    s.kill(first);
    for (int t = 0; t < 60 && !hasAgent(s.host.state(), second); ++t) s.tick();
    PlayerState const* p = bodyOf(s.host.state(), second);
    ASSERT_NE(p, nullptr) << "the replacement fighter gets a body";
    EXPECT_GT(toNanos(p->live.vitals.spawn_hold_remaining_ns), 0);
    EXPECT_FALSE(p->spawn.hold_until_release);
}

// A joiner's first spawn while the shootout is live gives it an id, its team and a ladder place,
// but no body: it waits for its turn.
TEST(GameHostShootoutTest, AJoinersFirstSpawnInLiveGetsAnIdButNoBody) {
    WireShootout s(0);
    ASSERT_NE(s.b.agent_id, k_unspawned_agent_id);
    s.host.respawnLocal(makeAgent(0.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0}, false);
    ASSERT_TRUE(s.goLive());
    TestClient late{&s.link.addClient()};
    late.agent_id =
        handshakeOn(s.host, s.link, *late.link, nullptr, suit::SuitType::k_light, 1, &late.stream);
    ASSERT_NE(late.agent_id, k_unspawned_agent_id) << "a k_welcome carried its new id";
    ASSERT_EQ(s.host.match().phase, MatchPhase::k_live);
    EXPECT_FALSE(hasAgent(s.host.state(), late.agent_id));
    ASSERT_TRUE(s.host.match().teams.contains(late.agent_id));
    EXPECT_EQ(s.host.match().teams.at(late.agent_id), 1);
    std::vector<std::uint64_t> const& q = s.host.match().queue;
    EXPECT_NE(std::find(q.begin(), q.end(), late.agent_id), q.end());
}

TEST(GameHostShootoutTest, AJoinersFirstSpawnInWarmupGetsABody) {
    WireShootout s(0);
    ASSERT_EQ(s.host.match().phase, MatchPhase::k_warmup);
    TestClient late{&s.link.addClient()};
    late.agent_id =
        handshakeOn(s.host, s.link, *late.link, nullptr, suit::SuitType::k_light, 1, &late.stream);
    ASSERT_NE(late.agent_id, k_unspawned_agent_id);
    EXPECT_TRUE(hasAgent(s.host.state(), late.agent_id));
}

// The ego never asks for a spawn (its body is pre-composed and respawnLocal is never called),
// so whenever it is called up it is skipped: eliminated with no killer and its body removed.
TEST(GameHostShootoutTest, AFighterWithoutASpawnRequestIsSkippedAndLosesItsBody) {
    WireShootout s(0);
    ASSERT_NE(s.b.agent_id, k_unspawned_agent_id);
    ASSERT_TRUE(hasAgent(s.host.state(), k_ego_agent_id)) << "setup: the warmup body";
    s.host.forceReady(k_ego_agent_id);
    bool a_killed = false;
    bool ego_called = false;
    for (int t = 0; t < 2000 && !ego_called; ++t) {
        s.tick();
        for (MatchEventData const& e : s.host.matchEvents()) {
            if (e.kind == MatchEventKind::k_up_next && e.subject_agent == k_ego_agent_id &&
                s.host.match().phase == MatchPhase::k_live) {
                ego_called = true;
            }
        }
        if (!ego_called && !a_killed && s.host.match().phase == MatchPhase::k_live &&
            s.fighter(1) == s.a.agent_id) {
            s.kill(s.a.agent_id);
            a_killed = true;
        }
    }
    ASSERT_TRUE(ego_called);

    s.tick();
    std::vector<MatchEventData> const& events = s.host.matchEvents();
    auto const elim = std::find_if(events.begin(), events.end(), [](MatchEventData const& e) {
        return e.kind == MatchEventKind::k_elimination && e.subject_agent == k_ego_agent_id;
    });
    ASSERT_NE(elim, events.end());
    EXPECT_EQ(elim->other_agent, 0u);
    auto const after = std::find_if(elim, events.end(), [](MatchEventData const& e) {
        return e.kind == MatchEventKind::k_up_next || e.kind == MatchEventKind::k_round_end;
    });
    ASSERT_NE(after, events.end());
    if (after->kind == MatchEventKind::k_up_next) {
        EXPECT_EQ(after->subject_agent, s.a.agent_id);
    } else {
        EXPECT_TRUE(a_killed) << "the round ends only when A already fell";
    }
    EXPECT_FALSE(hasAgent(s.host.state(), k_ego_agent_id));
}

TEST(GameHostShootoutTest, AFrontEntrantsSpectateRequestIsAPlainSpectate) {
    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    LoopbackLink link;
    GameHost host = makeHost(map, initial, link);
    host.setModeRules(hostShootoutRules(0));
    ASSERT_TRUE(host.requestLocalTeam(1));
    TestClient a{&link.client()};
    a.agent_id = handshakeOn(host, link, *a.link, nullptr, suit::SuitType::k_light, 2, &a.stream);
    ASSERT_NE(a.agent_id, k_unspawned_agent_id);
    tickHost(host, link, {&a});
    ASSERT_EQ(host.match().phase, MatchPhase::k_warmup);
    ASSERT_GE(host.match().queue.size(), 2u);
    ASSERT_TRUE(host.match().queue[0] == a.agent_id || host.match().queue[1] == a.agent_id)
        << "setup: A is among the front two ladder entrants";

    sendTeamRequest(a, TeamRequestKind::k_spectate, 0);
    for (int t = 0; t < 20; ++t) tickHost(host, link, {&a});
    EXPECT_EQ(host.match().teams.at(a.agent_id), k_spectator_team);
    EXPECT_FALSE(clientHeard(a, std::string(k_forfeit_refused_line)));
}

// --- Shootout lines on k_match_state ------------------------------------------

// Smoke (rules -> server -> wire -> decode): a fighter's death changes the shown lines, and the
// k_match_state carrying the replacement at the front reaches the joiners at once, ahead of the
// cadence re-broadcast.
TEST(GameHostShootoutTest, AReplacementReachesTheJoinersOnKMatchStateAtOnce) {
    WireShootout s(0);
    ASSERT_NE(s.a.agent_id, k_unspawned_agent_id);
    ASSERT_NE(s.b.agent_id, k_unspawned_agent_id);
    s.host.respawnLocal(makeAgent(0.0, 5000.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0}, false);
    ASSERT_TRUE(s.goLive());
    for (int t = 0; t < 100; ++t) s.tick();  // the go-live hold runs out
    std::uint64_t const first = s.fighter(1);
    std::uint64_t const second = s.teamMateOf(first);
    ASSERT_TRUE(s.a.match_state.has_value());
    ASSERT_FALSE(s.a.match_state->shootout_lines[1].empty());
    ASSERT_EQ(s.a.match_state->shootout_lines[1].front(), first);

    s.kill(first);
    for (int t = 0; t < 100 && s.fighter(1) != second; ++t) s.tick();
    ASSERT_EQ(s.fighter(1), second) << "setup: the mate is called up";
    std::int64_t const changed_at = s.a.now_ticks;
    s.tick();  // the next tick: the send of the changing tick is delivered by now
    ASSERT_FALSE(s.a.match_state_at.empty());
    std::int64_t const last = s.a.match_state_at.back();
    EXPECT_GE(last, changed_at - 1) << "no k_match_state since the line changed";
    std::int64_t previous = -1;
    for (std::int64_t const at : s.a.match_state_at) {
        if (at < changed_at - 1) previous = at;
    }
    ASSERT_GE(previous, 0) << "setup: an earlier k_match_state arrived";
    EXPECT_LT(last - previous, static_cast<std::int64_t>(k_roster_rebroadcast_ticks))
        << "the update waited for the cadence";
    ASSERT_FALSE(s.a.match_state->shootout_lines[1].empty());
    EXPECT_EQ(s.a.match_state->shootout_lines[1].front(), second);
    ASSERT_TRUE(s.b.match_state.has_value());
    EXPECT_EQ(s.b.match_state->shootout_lines, s.a.match_state->shootout_lines)
        << "every joiner gets the same broadcast";
}

// Outside shootout the lines are always empty, so k_match_state keeps to its cadence.
TEST(GameHostTest, InTdmNoKMatchStateArrivesBetweenCadenceSends) {
    WireShootout s(0);
    ModeRules rules = rulesFor(ModeKind::k_tdm);
    rules.warmup_s = 0;
    s.host.setModeRules(rules);
    // A silent joiner is released and then hears no broadcast, so it pings.
    auto const tick_alive = [&] {
        s.a.link->send(encodePing(0));
        s.tick();
    };
    for (int t = 0; t < 300; ++t) tick_alive();
    MatchPhase const phase = s.host.match().phase;
    std::size_t const from = s.a.match_state_at.size();
    constexpr int k_window = 4 * static_cast<int>(k_roster_rebroadcast_ticks);
    for (int t = 0; t < k_window; ++t) {
        tick_alive();
        ASSERT_EQ(s.host.match().phase, phase) << "setup: no phase flip in the window";
    }
    std::vector<std::int64_t> const at(
        s.a.match_state_at.begin() + static_cast<std::ptrdiff_t>(from), s.a.match_state_at.end());
    ASSERT_GE(at.size(), 2u) << "setup: the cadence sends arrive";
    for (std::size_t i = 1; i < at.size(); ++i) {
        EXPECT_GE(at[i] - at[i - 1], static_cast<std::int64_t>(k_roster_rebroadcast_ticks) - 1)
            << "an extra k_match_state between cadence sends";
    }
    for (auto const& line : s.a.match_state->shootout_lines) EXPECT_TRUE(line.empty());
}

// Smoke: in ffa the k_stats rows' SCORE is the tally the score limit reads. The host's ego kills
// a bot; scores() reports the killer's SCORE equal to its match().agent_kills entry, every row
// matches its own entry (0 without one), and the other fields still carry the stats.
TEST(GameHostTest, FfaScoresReportTheBankedTallyAsScore) {
    std::uint64_t const victim = k_ego_agent_id + 1;
    WorldState initial;
    initial.agents = {makeAgent(0.0, 0.0, k_ego_agent_id, suit::SuitType::k_medium),
                      makeAgent(3000.0, 0.0, victim, suit::SuitType::k_medium)};
    for (PlayerState& a : initial.agents) {
        a.live.vitals.armor = 1;  // one hit decides it
        a.live.vitals.shield = 0;
    }
    LoopbackLink link;
    GameHost host(
        makeFlatMap(), initial, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.setModeRules(rulesFor(ModeKind::k_ffa));

    bool killed = false;
    for (int t = 0; t < 20000 && !killed; ++t) {
        if (host.match().phase == MatchPhase::k_warmup) host.forceReady(k_ego_agent_id);
        PlayerInputState in;
        in.controls.tick = host.state().tick;
        if (host.match().phase == MatchPhase::k_live) {
            in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
            in.controls.fire_held = true;
            in.controls.aim_target = Vec3Point<ExactLength>{3000 * mm, 0 * mm, 1500 * mm};
        }
        host.setLocalInput(in);
        host.tick();
        killed = host.match().phase == MatchPhase::k_live && !hasAgent(host.state(), victim);
    }
    ASSERT_TRUE(killed);

    auto const banked = [&](std::uint64_t id) -> std::int64_t {
        auto const it = host.match().agent_kills.find(id);
        return it == host.match().agent_kills.end() ? 0 : it->second;
    };
    ASSERT_GT(banked(k_ego_agent_id), 0) << "a live ffa kill banks points";
    bool found_killer = false;
    bool found_victim = false;
    for (ScoreEntryData const& e : host.scores()) {
        EXPECT_EQ(e.score, banked(e.agent_id)) << "agent " << e.agent_id;
        if (e.agent_id == k_ego_agent_id) {
            found_killer = true;
            EXPECT_GE(e.kills, 1);
            EXPECT_GT(e.damage_dealt, 0);
            EXPECT_TRUE(e.present);
            EXPECT_FALSE(e.name.empty());
        } else if (e.agent_id == victim) {
            found_victim = true;
            EXPECT_GE(e.deaths, 1);
            EXPECT_EQ(e.kills, 0);
            EXPECT_EQ(e.score, 0);
        }
    }
    EXPECT_TRUE(found_killer);
    EXPECT_TRUE(found_victim);
}

// --- Roles: team request role, requestLocalRole, scores() rows ------------------------

// A CTF host on a flat map with a flag stand per team, its ego in the world, one loopback joiner
// driven through `stream` (one stream for the whole test, so no request reads as a duplicate).
struct CtfHost {
    CtfHost()
        : host(
              mapWithStands(), egoWorld(), &link.server(),
              [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5) {
        ModeRules rules = rulesFor(ModeKind::k_ctf);
        rules.kind = ModeKind::k_ctf;
        rules.team_count = 2;
        host.setModeRules(rules);
    }

    static GameMap mapWithStands() {
        GameMap map = makeFlatMap();
        map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 1, -15000.0, 0.0, 0.0});
        map.objectives.push_back(MapObjective{ObjectiveKind::k_flag_stand, 2, 15000.0, 0.0, 0.0});
        return map;
    }

    static WorldState egoWorld() {
        WorldState initial;
        initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
        return initial;
    }

    // Sends `inner` on the joiner's reliable stream, then runs `ticks` host ticks.
    void sendReliable(std::vector<std::byte> const& inner, int ticks = 5) {
        stream.send(inner);
        for (int t = 0; t < ticks; ++t) pump();
    }

    void pump() {
        for (std::vector<std::byte>& dg : stream.drainOutgoing(++now_ticks))
            link.client().send(std::move(dg));
        link.advance();
        host.poll();
        host.tick();
        link.advance();
    }

    // The role of `id`'s scores() row, nullopt without a row.
    std::optional<PlayerRole> rowRole(std::uint64_t id) const {
        for (ScoreEntryData const& e : host.scores()) {
            if (e.agent_id == id) return e.role;
        }
        return std::nullopt;
    }

    LoopbackLink link;
    GameHost host;
    ReliableStream stream;
    std::int64_t now_ticks = 0;
};

TEST(GameHostRoleTest, AJoinerWithAnIdGetsTheRoleOfItsJoinTeamRequest) {
    CtfHost f;
    std::uint64_t const id = handshakeWithTeamPick(f.host, f.link, f.link.client(), f.stream, 1);
    ASSERT_NE(id, k_unspawned_agent_id);
    EXPECT_EQ(f.rowRole(id), PlayerRole::k_flex) << "no role picked yet";

    f.sendReliable(encodeTeamRequest({TeamRequestKind::k_join_team, 1, PlayerRole::k_defense}));
    EXPECT_EQ(f.rowRole(id), PlayerRole::k_defense);
}

TEST(GameHostRoleTest, ARefusedTeamSwitchKeepsTheRoleOnTheCurrentTeam) {
    CtfHost f;
    std::uint64_t const id = handshakeWithTeamPick(f.host, f.link, f.link.client(), f.stream, 1);
    ASSERT_NE(id, k_unspawned_agent_id);
    f.sendReliable(encodeTeamRequest({TeamRequestKind::k_join_team, 1, PlayerRole::k_defense}));
    ASSERT_EQ(f.rowRole(id), PlayerRole::k_defense);

    auto const missing_team = static_cast<std::uint8_t>(f.host.match().rules.team_count + 1);
    f.sendReliable(
        encodeTeamRequest({TeamRequestKind::k_join_team, missing_team, PlayerRole::k_capper}));
    EXPECT_EQ(f.rowRole(id), PlayerRole::k_defense) << "the switch was refused";
}

TEST(GameHostRoleTest, ARequestForTheTeamAlreadyHeldAppliesItsRole) {
    CtfHost f;
    std::uint64_t const id = handshakeWithTeamPick(f.host, f.link, f.link.client(), f.stream, 1);
    ASSERT_NE(id, k_unspawned_agent_id);
    f.sendReliable(encodeTeamRequest({TeamRequestKind::k_join_team, 1, PlayerRole::k_defense}));
    f.sendReliable(encodeTeamRequest({TeamRequestKind::k_join_team, 1, PlayerRole::k_capper}));
    EXPECT_EQ(f.rowRole(id), PlayerRole::k_capper);
}

TEST(GameHostRoleTest, AnIdLessJoinersRoleIsAppliedAtItsFirstSpawn) {
    CtfHost f;
    f.link.client().send(encodeHello());
    for (int t = 0; t < 10; ++t) f.pump();
    f.sendReliable(encodeTeamRequest({TeamRequestKind::k_join_team, 2, PlayerRole::k_capper}));

    f.link.client().send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
    for (int t = 0; t < 20; ++t) f.pump();
    std::optional<std::uint64_t> joiner;
    for (PlayerState const& a : f.host.state().agents) {
        if (a.spawn.agent_id != k_ego_agent_id) joiner = a.spawn.agent_id;
    }
    ASSERT_TRUE(joiner.has_value()) << "test setup: the joiner must spawn";
    EXPECT_EQ(f.rowRole(*joiner), PlayerRole::k_capper);
}

TEST(GameHostRoleTest, AnIdLessJoinersAutoTeamRoleIsAppliedAtItsFirstSpawn) {
    CtfHost f;
    f.link.client().send(encodeHello());
    for (int t = 0; t < 10; ++t) f.pump();
    f.sendReliable(encodeTeamRequest({TeamRequestKind::k_auto_team, 0, PlayerRole::k_on_flag}));

    f.link.client().send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
    for (int t = 0; t < 20; ++t) f.pump();
    std::optional<std::uint64_t> joiner;
    for (PlayerState const& a : f.host.state().agents) {
        if (a.spawn.agent_id != k_ego_agent_id) joiner = a.spawn.agent_id;
    }
    ASSERT_TRUE(joiner.has_value()) << "test setup: the joiner must spawn";
    EXPECT_EQ(f.rowRole(*joiner), PlayerRole::k_on_flag);
}

TEST(GameHostRoleTest, ASpectateRequestWithARoleLeavesFlex) {
    CtfHost f;
    std::uint64_t const id = handshakeWithTeamPick(f.host, f.link, f.link.client(), f.stream, 1);
    ASSERT_NE(id, k_unspawned_agent_id);
    f.sendReliable(encodeTeamRequest({TeamRequestKind::k_join_team, 1, PlayerRole::k_defense}));
    ASSERT_EQ(f.rowRole(id), PlayerRole::k_defense);

    f.sendReliable(encodeTeamRequest({TeamRequestKind::k_spectate, 0, PlayerRole::k_capper}));
    EXPECT_EQ(f.rowRole(id), PlayerRole::k_flex);
}

TEST(GameHostRoleTest, AnAutoTeamRequestAppliesItsRole) {
    CtfHost f;
    std::uint64_t const id = handshakeWithTeamPick(f.host, f.link, f.link.client(), f.stream, 1);
    ASSERT_NE(id, k_unspawned_agent_id);
    f.sendReliable(encodeTeamRequest({TeamRequestKind::k_auto_team, 0, PlayerRole::k_offense}));
    EXPECT_EQ(f.rowRole(id), PlayerRole::k_offense);
}

TEST(GameHostRoleTest, RequestLocalRoleIsRefusedWithoutATeamAndShowsInTheEgoRowWithOne) {
    CtfHost f;
    f.host.tick();
    ASSERT_EQ(f.host.localTeam(), 0) << "test setup: the ego starts without a team";
    EXPECT_FALSE(f.host.requestLocalRole(PlayerRole::k_capper));

    ASSERT_TRUE(f.host.requestLocalTeam(1));
    EXPECT_TRUE(f.host.requestLocalRole(PlayerRole::k_capper));
    f.host.tick();
    EXPECT_EQ(f.rowRole(k_ego_agent_id), PlayerRole::k_capper);
}

// Smoke: the app's path end to end -- a joiner's team request with a role over the wire, the
// spawn, the k_stats broadcast decoded on the joiner's side, and the host ego's own pick.
TEST(GameHostRoleTest, SmokeRolesReachTheDecodedStatsBroadcast) {
    CtfHost f;
    ASSERT_TRUE(f.host.requestLocalTeam(2));
    ASSERT_TRUE(f.host.requestLocalRole(PlayerRole::k_capper));

    f.link.client().send(encodeHello());
    f.stream.send(encodeTeamRequest({TeamRequestKind::k_join_team, 1, PlayerRole::k_defense}));
    std::uint64_t joiner = k_unspawned_agent_id;
    std::optional<PlayerRole> joiner_role;
    std::optional<PlayerRole> ego_role;
    for (int t = 0; t < 400 && !(joiner_role && ego_role); ++t) {
        for (std::vector<std::byte>& dg : f.stream.drainOutgoing(++f.now_ticks))
            f.link.client().send(std::move(dg));
        f.link.advance();
        f.host.poll();
        f.host.tick();
        std::vector<std::vector<std::byte>> datagrams;
        for (auto& [from, dg] : f.link.client().receive())
            f.stream.unwrap(std::move(dg), &datagrams);
        for (std::vector<std::byte> const& dg : datagrams) {
            if (messageType(dg) == MessageType::k_welcome) {
                std::uint64_t const id = decodeWelcomeAgentId(dg);
                if (id == k_unspawned_agent_id) {
                    f.link.client().send(encodeSpawnRequest(
                        SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
                } else {
                    joiner = id;
                }
            } else if (messageType(dg) == MessageType::k_stats_batch &&
                       joiner != k_unspawned_agent_id) {
                for (ScoreEntryData const& e : decodeStatsBatch(dg).rows) {
                    if (e.agent_id == joiner) joiner_role = e.role;
                    if (e.agent_id == k_ego_agent_id) ego_role = e.role;
                }
            }
        }
    }
    ASSERT_NE(joiner, k_unspawned_agent_id) << "the joiner never spawned";
    EXPECT_EQ(joiner_role, PlayerRole::k_defense);
    EXPECT_EQ(ego_role, PlayerRole::k_capper);
}

// Smoke: return fire right after a knock is never refused. A joiner fires with its claimed origin
// 5 m above its predicted muzzle; GameHost hands queueActions the blind window
// blindWindowTicks(T, ack) (game_host.hpp), so the round leaves from the claim when the joiner
// was blind long enough for actionOriginTolerance to cover 5 m, and from the server muzzle
// otherwise. No case refuses the shot.
class KnockReturnFireTest : public ::testing::Test {
   protected:
    static constexpr ExactLength k_offset = 5000 * mm;

    KnockReturnFireTest()
        : m_map(makeFlatMap()),
          m_host(
              m_map, initialWorld(), &m_link.server(),
              [](Loadout const& loadout, double x, double y) {
                  PlayerState p = makeAgent(x, y, 0);
                  p.spawn.suit_type = loadout.suit;
                  p.spawn.loadout.weapons = loadout.weapons;
                  p.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
                  return p;
              },
              256, 5) {}

    static WorldState initialWorld() {
        WorldState w;
        w.agents = {makeAgent(-20000.0, 5000.0, k_ego_agent_id)};
        return w;
    }

    void join() {
        m_me = handshake(m_host, m_link, &m_reliable);
        ASSERT_NE(m_me, k_unspawned_agent_id);
        m_client.emplace(m_map, m_me, m_host.state(), 64);
    }

    // One host tick: the client predicts the next tick (firing when `fire`) and, when `send`,
    // sends its controls and actions (the fire 5 m off; when not sent, they are held for a late
    // copy), then the host ticks and the client acks its snapshots when `ack`. Returns the fire
    // as predicted, if any.
    std::optional<AgentAction> pump(bool fire, bool send, bool ack) {
        PlayerInputState in;
        in.intents.fire_pressed = fire;
        in.controls.fire_held = fire;
        in.controls.aim_target = Vec3Point<ExactLength>{-20000 * mm, 0 * mm, 30000 * mm};
        PredictedTick const predicted = m_client->predict(in);
        std::optional<AgentAction> shot;
        std::vector<AgentAction> sent;
        for (AgentAction a : predicted.actions) {
            if (a.kind == ActionKind::k_fire) {
                shot = a;
                a.basis.origin.z = a.basis.origin.z + k_offset;
            }
            sent.push_back(a);
        }
        if (send) {
            UplinkAcks acks;
            if (shot && m_fire_ack != FireAck::k_none) {
                acks.snapshot_tick_ns = m_acked_ns = m_newest_snapshot_ns;
            }
            if (m_fire_ack == FireAck::k_one_datagram_earlier) {
                m_link.client().send(
                    encodeInputs({}, {}, m_host.mapGeneration(), std::exchange(acks, {})));
            }
            m_link.client().send(
                encodeInputs({predicted.controls}, sent, m_host.mapGeneration(), acks));
        } else if (!sent.empty()) {
            m_held = sent;
        }
        step(ack);
        return shot;
    }

    void step(bool ack) {
        m_link.advance();
        m_host.poll();
        m_host.tick();
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : m_link.client().receive()) m_reliable.unwrap(std::move(dg), &inner);
        for (std::vector<std::byte>& out : m_reliable.drainOutgoing(++m_reliable_ticks)) {
            m_link.client().send(std::move(out));
        }
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) == MessageType::k_action_verdicts) {
                for (ActionVerdict const& v : decodeActionVerdicts(dg)) m_verdicts.push_back(v);
                continue;
            }
            if (std::optional<ReceivedSnapshot> const got = m_receiver.receive(dg)) {
                m_newest_snapshot_ns = toNanos(got->world.tick);
            }
        }
        std::vector<std::int64_t> const acks = m_receiver.takeAcks();
        if (ack) {
            for (std::int64_t const t : acks) {
                m_link.client().send(
                    encodeInputs({}, {}, m_host.mapGeneration(), {.snapshot_tick_ns = t}));
                m_acked_ns = t;
            }
        }
    }

    // Pumps with the joiner's controls sent (and acks when `ack`) until it fires.
    std::optional<AgentAction> fireWhenReady(bool ack) {
        for (int t = 0; t < 400; ++t) {
            if (std::optional<AgentAction> shot = pump(true, true, ack)) return shot;
        }
        return std::nullopt;
    }

    ProjectileState const* round(std::uint64_t id) const {
        for (ProjectileState const& p : m_host.state().projectiles) {
            if (p.spawn.id == id) return &p;
        }
        return nullptr;
    }

    bool anyRejected() const {
        return std::ranges::any_of(
            m_verdicts, [](ActionVerdict const& v) { return v.kind == VerdictKind::k_rejected; });
    }

    static Vec3Point<ExactLength> shifted(AgentAction const& shot) {
        Vec3Point<ExactLength> p = shot.basis.origin;
        p.z = p.z + k_offset;
        return p;
    }

    static bool samePoint(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
        return a.x == b.x && a.y == b.y && a.z == b.z;
    }

    // Whether the joiner names its newest snapshot when it fires, in the datagram that carries the
    // fire or in the one before it.
    enum class FireAck { k_none, k_one_datagram_earlier, k_same_datagram };
    FireAck m_fire_ack = FireAck::k_none;

    GameMap m_map;
    LoopbackLink m_link;
    GameHost m_host;
    ReliableStream m_reliable;
    std::int64_t m_reliable_ticks = 0;
    std::uint64_t m_me = k_unspawned_agent_id;
    std::optional<GameClient> m_client;
    TestSnapshotReceiver m_receiver;
    std::optional<std::int64_t> m_newest_snapshot_ns;
    std::optional<std::int64_t> m_acked_ns;
    std::vector<ActionVerdict> m_verdicts;
    std::vector<AgentAction> m_held;
};

TEST_F(KnockReturnFireTest, AJoinerThatNeverAckedFiresFromItsClaim) {
    ASSERT_LE(k_offset, actionOriginTolerance(k_action_blind_window_cap_ticks));
    join();
    std::optional<AgentAction> const shot = fireWhenReady(false);
    ASSERT_TRUE(shot.has_value());
    for (int t = 0; t < 3; ++t) step(false);
    ProjectileState const* r = round(shot->first_projectile_id);
    ASSERT_NE(r, nullptr);
    EXPECT_TRUE(samePoint(r->spawn.origin, shifted(*shot)));
    EXPECT_FALSE(anyRejected());
}

// The snapshot tick of a datagram counts for the actions of the same datagram: a joiner that never
// acked before is not blind to a shot that comes with its first ack.
class FirstAckWithTheFireTest : public KnockReturnFireTest,
                                public ::testing::WithParamInterface<bool> {};

TEST_P(FirstAckWithTheFireTest, FiresFromTheServerMuzzle) {
    m_fire_ack = GetParam() ? FireAck::k_same_datagram : FireAck::k_one_datagram_earlier;
    join();
    for (int t = 0; t < 30; ++t) (void)pump(false, true, false);
    ASSERT_TRUE(m_newest_snapshot_ns.has_value()) << "test setup: no snapshot arrived";
    std::optional<AgentAction> const shot = fireWhenReady(false);
    ASSERT_TRUE(shot.has_value());
    std::int64_t const w = blindWindowTicks(shot->tick, tickFromNanos(*m_acked_ns));
    ASSERT_LT(actionOriginTolerance(w), k_offset) << "test setup: W " << w;
    for (int t = 0; t < 3; ++t) step(false);
    ProjectileState const* r = round(shot->first_projectile_id);
    ASSERT_NE(r, nullptr);
    EXPECT_FALSE(samePoint(r->spawn.origin, shifted(*shot)));
    EXPECT_LE(r->spawn.origin.z, shot->basis.origin.z + k_action_origin_tolerance_mm);
    EXPECT_FALSE(anyRejected());
}

INSTANTIATE_TEST_SUITE_P(SameDatagram, FirstAckWithTheFireTest, ::testing::Bool());

TEST_F(KnockReturnFireTest, AJoinerAckingEverySnapshotFiresFromTheServerMuzzle) {
    join();
    for (int t = 0; t < 30; ++t) (void)pump(false, true, true);
    ASSERT_TRUE(m_acked_ns.has_value()) << "no snapshot was acked";
    std::optional<AgentAction> const shot = fireWhenReady(true);
    ASSERT_TRUE(shot.has_value());
    // The ack the host held when the fire arrived is at least the client's newest ack before it
    // sent the fire, so its blind window is at most this.
    std::int64_t const w = blindWindowTicks(shot->tick, tickFromNanos(*m_acked_ns));
    ASSERT_LT(actionOriginTolerance(w), k_offset) << "test setup: W " << w;
    for (int t = 0; t < 3; ++t) step(true);
    ProjectileState const* r = round(shot->first_projectile_id);
    ASSERT_NE(r, nullptr);
    EXPECT_FALSE(samePoint(r->spawn.origin, shifted(*shot)));
    EXPECT_LE(r->spawn.origin.z, shot->basis.origin.z + k_action_origin_tolerance_mm);
    EXPECT_FALSE(anyRejected());
}

TEST_F(KnockReturnFireTest, ALateCopyAfterALossBurstKeepsTheBlindWindowOfItsTick) {
    join();
    // Ack every snapshot until one is acked on the tick it was produced: that tick is A.
    std::int64_t a_ns = -1;
    for (int t = 0; t < 300 && a_ns < 0; ++t) {
        std::optional<std::int64_t> const before = m_acked_ns;
        (void)pump(false, true, true);
        if (t >= 30 && m_acked_ns != before && *m_acked_ns == toNanos(m_host.state().tick)) {
            a_ns = *m_acked_ns;
        }
    }
    ASSERT_GE(a_ns, 0) << "no snapshot acked on its own tick";
    // Silence: the joiner keeps predicting, fires at A + 12, and sends nothing until A + 15.
    std::optional<AgentAction> shot;
    for (int k = 1; k <= 15; ++k) {
        std::optional<AgentAction> const s = pump(k == 12, false, false);
        if (k == 12) shot = s;
    }
    ASSERT_TRUE(shot.has_value()) << "the joiner did not fire at A + 12";
    ASSERT_EQ(blindWindowTicks(shot->tick, tickFromNanos(a_ns)), 12);
    ASSERT_LE(k_offset, actionOriginTolerance(12));
    ASSERT_GT(k_offset, actionOriginTolerance(0));
    ASSERT_TRUE(m_newest_snapshot_ns.has_value());
    ASSERT_GT(*m_newest_snapshot_ns, a_ns) << "test setup: a newer snapshot arrived";
    // The newest ack first, then the late fire, in the same poll.
    m_link.client().send(
        encodeInputs({}, {}, m_host.mapGeneration(), {.snapshot_tick_ns = *m_newest_snapshot_ns}));
    m_link.client().send(encodeInputs({}, m_held));
    for (int t = 0; t < 3; ++t) step(true);
    ProjectileState const* r = round(shot->first_projectile_id);
    ASSERT_NE(r, nullptr) << "the late fire never spawned";
    EXPECT_TRUE(samePoint(r->spawn.origin, shifted(*shot)));
    EXPECT_FALSE(anyRejected());
}

}  // namespace
}  // namespace unbound
