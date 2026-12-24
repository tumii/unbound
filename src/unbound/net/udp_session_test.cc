/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/client/game_client.hpp"
#include "src/unbound/net/fragment.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/net/row_batches.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/overview/overview.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/testing/snapshot_receiver.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

// The full two-endpoint path on real sockets, in one process: a GameHost and a
// joining GameClient handshake over loopback UDP, then exchange inputs/snapshots.
// This is the same code two machines run; here both ends are pumped by one test
// loop. Guarded with GTEST_SKIP where loopback UDP isn't available.
namespace unbound {
namespace {

TEST(UdpSessionTest, JoinerHandshakesAndConverges) {
    std::optional<UdpChannel> host_link;
    std::optional<UdpChannel> client_link;
    try {
        host_link.emplace(0);
        client_link.emplace(0);
        client_link->connectTo("127.0.0.1", host_link->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id),  // host ego
                      makeAgent(6000.0, 5000.0, 1)};           // one bot
    GameHost host(
        map, initial, &*host_link,
        [](Loadout const& loadout, double x, double y) {
            PlayerState p = makeAgent(x, y, 0);  // id assigned server-side
            p.spawn.suit_type = loadout.suit;
            p.spawn.loadout.weapons = loadout.weapons;
            return p;
        },
        512, 5);

    // Handshake: Hello -> Welcome(unspawned) -> SpawnRequest -> Welcome(spawned).
    // The host is pumped each iteration so it can reply.
    client_link->send(encodeHello());
    std::optional<GameClient> client;
    std::uint64_t my_id = k_unspawned_agent_id;
    bool spawn_requested = false;
    for (int t = 0; t < 600 && !client; ++t) {
        host.poll();
        host.tick();
        for (auto const& [from, dg] : client_link->receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id == k_unspawned_agent_id) {
                if (!spawn_requested) {  // connected -> ask to spawn
                    client_link->send(encodeSpawnRequest(
                        SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 3000, 0}));
                    spawn_requested = true;
                }
            } else {  // spawned
                my_id = id;
                client.emplace(map, id, decodeWelcomeWorld(dg), 512);
            }
        }
        if (!spawn_requested) client_link->send(encodeHello());  // retry until first Welcome
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(client.has_value()) << "client never spawned";

    EXPECT_GT(my_id, 1U);  // server-assigned, past the host ego (0) + bot (1)
    ASSERT_EQ(host.clientIds().size(), 1U);
    EXPECT_EQ(host.clientIds().front(), my_id);
    // The Welcome world contains the joiner; the host's agent arrives with the snapshots.
    EXPECT_TRUE(hasAgent(client->state(), my_id));

    // Session: joiner predicts + sends input, host serves, both advance.
    int snapshots_applied = 0;
    std::int64_t last_applied_ns = -1;
    TestSnapshotReceiver snapshots;
    for (int t = 1; t <= 200; ++t) {
        for (auto const& [from, dg] : client_link->receive()) {
            std::optional<ReceivedSnapshot> const received = snapshots.receive(dg);
            if (!received) continue;
            WorldState const& snap = received->world;
            std::int64_t const snap_ns = toNanos(snap.tick);
            if (snap_ns > last_applied_ns) {
                client->applySnapshot(snap);
                last_applied_ns = snap_ns;
                ++snapshots_applied;
            }
        }
        PlayerInputState in;
        in.controls.move_left = (t / 10) % 2 == 0;
        in.controls.jet_held = (t % 2) == 0;
        // predict() stamps the input with its tick-tag; the stamped input is
        // what goes on the wire.
        PredictedTick const predicted = client->predict(in);
        client_link->send(encodeInputs({predicted.controls}, predicted.actions));

        host.setLocalInput(PlayerInputState{});  // host stands still
        host.poll();
        host.tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    EXPECT_GT(snapshots_applied, 0) << "no snapshots arrived over the link";
    // The joiner's own agent persists on both ends, and it still sees the host.
    EXPECT_TRUE(hasAgent(host.state(), my_id));
    EXPECT_TRUE(hasAgent(client->state(), my_id));
    EXPECT_TRUE(hasAgent(client->state(), k_ego_agent_id));
}

// The reliable sub-stream over a real socket: the joiner announces its
// identity and asks to spawn through k_reliable bundles instead of bare
// datagrams. The host unwraps them, dispatches the inner messages through its
// normal path (so the joiner spawns and appears in the broadcast roster) and
// acks cumulatively, which retires the joiner's outbox.
TEST(UdpSessionTest, ReliableSubStreamCarriesJoinMessages) {
    std::optional<UdpChannel> host_link;
    std::optional<UdpChannel> client_link;
    try {
        host_link.emplace(0);
        client_link.emplace(0);
        client_link->connectTo("127.0.0.1", host_link->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    GameHost host(
        map, initial, &*host_link,
        [](Loadout const& loadout, double x, double y) {
            PlayerState p = makeAgent(x, y, 0);
            p.spawn.suit_type = loadout.suit;
            p.spawn.loadout.weapons = loadout.weapons;
            return p;
        },
        512, 5);

    AgentIdentity info;
    info.name = "reliable-joiner";
    info.body_color.r = 200;

    // A Hello restarts the host's reliable sequence, so it stays a bare
    // datagram; everything after the first Welcome rides the sub-stream.
    ReliableStream client_stream;
    bool connected = false;
    bool queued = false;
    bool spawned = false;
    bool named_in_roster = false;
    std::int64_t now_ticks = 0;
    for (int t = 0; t < 800; ++t) {
        if (!connected) client_link->send(encodeHello());
        host.poll();
        host.tick();
        std::vector<std::vector<std::byte>> datagrams;
        for (auto& [from, raw] : client_link->receive()) {
            client_stream.unwrap(std::move(raw), &datagrams);
        }
        for (std::vector<std::byte> const& dg : datagrams) {
            switch (messageType(dg)) {
                case MessageType::k_welcome:
                    connected = true;
                    if (decodeWelcomeAgentId(dg) != k_unspawned_agent_id) spawned = true;
                    break;
                case MessageType::k_roster_batch:
                    for (AgentIdentity const& entry : decodeRosterBatch(dg).rows) {
                        if (entry.name == info.name) named_in_roster = true;
                    }
                    break;
                default:
                    break;
            }
        }
        if (connected && !queued) {
            client_stream.send(encodePlayerInfo(info));
            client_stream.send(encodeSpawnRequest(
                SpawnRequestData{defaultLoadout(suit::SuitType::k_medium), 2000, 0}));
            queued = true;
        }
        for (std::vector<std::byte>& out : client_stream.drainOutgoing(now_ticks++)) {
            client_link->send(std::move(out));
        }
        if (spawned && named_in_roster && client_stream.unackedCount() == 0) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    EXPECT_TRUE(spawned) << "the reliably-sent spawn request never reached the host";
    EXPECT_TRUE(named_in_roster) << "the reliably-sent identity never reached the roster";
    EXPECT_EQ(client_stream.unackedCount(), 0U) << "the host never acked the reliable payloads";
    ASSERT_EQ(host.clientIds().size(), 1U);
    EXPECT_TRUE(hasAgent(host.state(), host.clientIds().front()));
}

// A client that reconnects on a FRESH ephemeral port must be heard by the
// host: a connect()ed socket would silently drop datagrams from any address
// but the first; the recvfrom/re-latch design accepts the new peer.
TEST(UdpSessionTest, HostReAcceptsAReconnectingClientOnANewPort) {
    std::optional<UdpChannel> host_link;
    std::optional<UdpChannel> first_link;
    try {
        host_link.emplace(0);
        first_link.emplace(0);
        first_link->connectTo("127.0.0.1", host_link->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    GameHost host(
        map, initial, &*host_link,
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 512, 5);

    // First client latches onto the host.
    auto pump_until_welcome = [&](UdpChannel& link) {
        for (int t = 0; t < 400; ++t) {
            link.send(encodeHello());
            host.poll();
            host.tick();
            for (auto const& [from, dg] : link.receive()) {
                if (messageType(dg) == MessageType::k_welcome) return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    };
    ASSERT_TRUE(pump_until_welcome(*first_link)) << "first client never got a Welcome";

    // The first client "disappears"; a new one binds a fresh port and connects.
    std::optional<UdpChannel> second_link;
    try {
        second_link.emplace(0);
        second_link->connectTo("127.0.0.1", host_link->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }
    EXPECT_NE(first_link->localPort(), second_link->localPort());
    EXPECT_TRUE(pump_until_welcome(*second_link))
        << "host did not re-accept the reconnecting client";
}

// Smoke: a server with one player place and one spectator place over real sockets. The first client
// plays, the second asks for a team and is told to watch, the third is refused as full, and a
// browser's query says full too.
TEST(UdpSessionTest, SmokeAFullServerKeepsItsWatcherAndRefusesTheNextClient) {
    struct Joiner {
        std::optional<UdpChannel> link;
        ReliableStream stream;
        std::vector<std::vector<std::byte>> got;

        std::size_t count(MessageType type) const {
            return static_cast<std::size_t>(std::count_if(
                got.begin(), got.end(), [&](auto const& m) { return messageType(m) == type; }));
        }
    };
    std::optional<UdpChannel> host_link;
    std::array<Joiner, 3> joiners;
    std::optional<UdpChannel> browser;
    try {
        host_link.emplace(0);
        host_link->setLatchFilter(static_cast<std::uint8_t>(MessageType::k_hello));
        for (Joiner& joiner : joiners) {
            joiner.link.emplace(0);
            joiner.link->connectTo("127.0.0.1", host_link->localPort());
        }
        browser.emplace(0);
        browser->connectTo("127.0.0.1", host_link->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }
    GameHost host(
        makeFlatMap(), WorldState{}, &*host_link,
        [](Loadout const& loadout, double x, double y) { return makeAgent(x, y, 0, loadout.suit); },
        256, 5);
    host.setModeRules(rulesFor(ModeKind::k_ctf));
    host.configureServerInfo("small", "flatmap", 1, /*local_player_is_playing=*/false, 1);
    host_link->setQueryResponder(static_cast<std::uint8_t>(MessageType::k_server_info_request),
                                 [&host] { return encodeServerInfo(host.serverInfo()); });

    // Pumps everything until `done`, with `each_time` before every round.
    std::int64_t now_ticks = 0;
    std::optional<ServerInfoData> info;
    auto const pump_until = [&](auto const& done, auto const& each_time) {
        for (int t = 0; t < 1000 && !done(); ++t) {
            each_time();
            ++now_ticks;
            for (Joiner& joiner : joiners) {
                for (std::vector<std::byte>& out : joiner.stream.drainOutgoing(now_ticks)) {
                    joiner.link->send(std::move(out));
                }
                joiner.link->send(encodePing(now_ticks));  // none is released as silent
            }
            host.poll();
            host.tick();
            for (Joiner& joiner : joiners) {
                for (auto& [from, dg] : joiner.link->receive()) {
                    joiner.stream.unwrap(std::move(dg), &joiner.got);
                }
            }
            for (auto const& [from, dg] : browser->receive()) {
                if (messageType(dg) == MessageType::k_server_info) info = decodeServerInfo(dg);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return done();
    };
    auto const nothing = [] {};
    auto const joins = [&](Joiner& joiner) {
        return pump_until([&] { return joiner.count(MessageType::k_welcome) > 0; },
                          [&] { joiner.link->send(encodeHello()); });
    };

    Joiner& player = joiners[0];
    Joiner& watcher = joiners[1];
    Joiner& refused = joiners[2];
    ASSERT_TRUE(joins(player));
    player.stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 1}));
    player.stream.send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_medium), 2000, 0}));
    ASSERT_TRUE(pump_until([&] { return host.clientIds().size() == 1; }, nothing));
    std::uint64_t const player_id = host.clientIds().front();
    EXPECT_TRUE(hasAgent(host.state(), player_id));

    ASSERT_TRUE(joins(watcher));
    watcher.stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 2}));
    auto const told_to_watch = [&] {
        bool line = false;
        bool assigned = false;
        for (std::vector<std::byte> const& m : watcher.got) {
            if (messageType(m) == MessageType::k_team_assigned) {
                TeamAssignedData const data = decodeTeamAssigned(m);
                assigned |= data.team_id == k_spectator_team && data.forced;
            }
            if (messageType(m) == MessageType::k_chat_line) {
                line |= decodeChatLine(m).text == k_players_full_line;
            }
        }
        return line && assigned;
    };
    ASSERT_TRUE(pump_until(told_to_watch, nothing));

    ASSERT_TRUE(pump_until([&] { return refused.count(MessageType::k_join_refused) > 0; },
                           [&] { refused.link->send(encodeHello()); }));
    for (std::vector<std::byte> const& m : refused.got) {
        ASSERT_EQ(messageType(m), MessageType::k_join_refused) << "it must hear nothing else";
        EXPECT_EQ(decodeJoinRefused(m), JoinRefusalReason::k_server_full);
    }

    ASSERT_TRUE(pump_until([&] { return info.has_value(); },
                           [&] { browser->sendQuery(encodeServerInfoRequest()); }));
    EXPECT_TRUE(serverFull(*info));
    EXPECT_EQ(info->player_count, 1);
    EXPECT_EQ(info->spectator_count, 1);

    std::size_t const parts = watcher.count(MessageType::k_snapshot_part);
    EXPECT_TRUE(
        pump_until([&] { return watcher.count(MessageType::k_snapshot_part) > parts; }, nothing))
        << "the watcher is still served";
    EXPECT_EQ(host.joinerCount(), 2U);
    EXPECT_TRUE(hasAgent(host.state(), player_id));
}

// The server-browser query: a stranger fires k_server_info_request at a
// serving host and gets name/map/player-count back OUT-OF-BAND -- without
// latching, and without disturbing the served session.
TEST(UdpSessionTest, StrangerCanQueryServerInfoWithoutDisturbingTheSession) {
    std::optional<UdpChannel> host_link;
    std::optional<UdpChannel> client_link;
    std::optional<UdpChannel> browser_link;
    try {
        host_link.emplace(0);
        host_link->setLatchFilter(static_cast<std::uint8_t>(MessageType::k_hello));
        client_link.emplace(0);
        client_link->connectTo("127.0.0.1", host_link->localPort());
        browser_link.emplace(0);
        browser_link->connectTo("127.0.0.1", host_link->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    GameHost host(
        map, initial, &*host_link,
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.configureServerInfo("queryable", "flatmap", 8, /*local_player_is_playing=*/true);
    host_link->setQueryResponder(static_cast<std::uint8_t>(MessageType::k_server_info_request),
                                 [&host] { return encodeServerInfo(host.serverInfo()); });

    // Latch the real client first (Hello), so the query provably can't steal
    // the session.
    bool welcomed = false;
    for (int t = 0; t < 400 && !welcomed; ++t) {
        client_link->send(encodeHello());
        host.poll();
        host.tick();
        for (auto const& [from, dg] : client_link->receive()) {
            if (messageType(dg) == MessageType::k_welcome) welcomed = true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(welcomed);

    // The "server browser" asks who's there.
    std::optional<ServerInfoData> info;
    for (int t = 0; t < 400 && !info; ++t) {
        browser_link->sendQuery(encodeServerInfoRequest());
        host.poll();  // pumps the transport (the responder answers inside receive())
        host.tick();
        for (auto const& [from, dg] : browser_link->receive()) {
            if (messageType(dg) == MessageType::k_server_info) info = decodeServerInfo(dg);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(info.has_value()) << "no server info answer arrived";
    EXPECT_EQ(info->server_name, "queryable");
    EXPECT_EQ(info->map_name, "flatmap");
    EXPECT_EQ(info->max_players, 8);
    // The listen-server host plus the joiner: a connected client holds its slot
    // from the Hello on, spawned or still in the picker -- the same count
    // admission refuses on.
    EXPECT_EQ(info->player_count, 2);

    // The served client still hears the host (the query didn't re-latch).
    bool still_served = false;
    for (int t = 0; t < 400 && !still_served; ++t) {
        client_link->send(encodeHello());
        host.poll();
        host.tick();
        for (auto const& [from, dg] : client_link->receive()) {
            if (messageType(dg) == MessageType::k_welcome) still_served = true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_TRUE(still_served) << "the query disturbed the served session";
}

// setQueryResponder holds one responder PER request byte: k_server_info_request and
// k_overview_request must both answer a stranger side by side, and a third request byte with no
// registered responder gets no reply at all. A served joiner (latched before the queries, like
// StrangerCanQueryServerInfoWithoutDisturbingTheSession's client_link) must keep being served
// (snapshots keep arriving) the whole time the stranger is querying -- the out-of-band responders
// must never disturb the served session.
TEST(UdpSessionTest, StrangerCanQueryOverviewAlongsideServerInfo) {
    std::optional<UdpChannel> host_link;
    std::optional<UdpChannel> client_link;
    std::optional<UdpChannel> browser_link;
    try {
        host_link.emplace(0);
        host_link->setLatchFilter(static_cast<std::uint8_t>(MessageType::k_hello));
        client_link.emplace(0);
        client_link->connectTo("127.0.0.1", host_link->localPort());
        browser_link.emplace(0);
        browser_link->connectTo("127.0.0.1", host_link->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id), makeAgent(6000.0, 5000.0, 1)};
    GameHost host(
        map, initial, &*host_link,
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    host.configureServerInfo("overview-host", "flatmap", 8, /*local_player_is_playing=*/true);
    host_link->setQueryResponder(static_cast<std::uint8_t>(MessageType::k_server_info_request),
                                 [&host] { return encodeServerInfo(host.serverInfo()); });
    host_link->setQueryResponder(
        static_cast<std::uint8_t>(MessageType::k_overview_request), [&host, &map] {
            return encodeOverview(buildOverviewFrame(host.state(), map, std::nullopt));
        });
    // k_overview_terrain_request is deliberately left unregistered here.

    // Latch the real client first (Hello), so the queries below provably can't steal the session.
    bool welcomed = false;
    for (int t = 0; t < 400 && !welcomed; ++t) {
        client_link->send(encodeHello());
        host.poll();
        host.tick();
        for (auto const& [from, dg] : client_link->receive()) {
            if (messageType(dg) == MessageType::k_welcome) welcomed = true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(welcomed);

    std::optional<ServerInfoData> info;
    std::optional<OverviewFrame> overview;
    bool still_converging = false;
    // At least a few snapshot periods, so the served joiner's cadence snapshots have a chance
    // to arrive alongside the queries.
    for (int t = 0; t < 400 && (!info || !overview || t < 20); ++t) {
        browser_link->sendQuery(encodeServerInfoRequest());
        browser_link->sendQuery(encodeOverviewRequest());
        host.poll();  // pumps the transport (the responders answer inside receive())
        host.tick();
        for (auto const& [from, dg] : browser_link->receive()) {
            if (messageType(dg) == MessageType::k_server_info) info = decodeServerInfo(dg);
            if (messageType(dg) == MessageType::k_overview) overview = decodeOverview(dg);
        }
        for (auto const& [from, dg] : client_link->receive()) {
            if (messageType(dg) == MessageType::k_snapshot_part) still_converging = true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(info.has_value()) << "no server info answer arrived";
    ASSERT_TRUE(overview.has_value()) << "no overview answer arrived";
    EXPECT_TRUE(still_converging)
        << "the served joiner stopped getting snapshots while the stranger queried";
    EXPECT_EQ(info->server_name, "overview-host");

    bool saw_host_ego = false;
    bool saw_bot = false;
    for (OverviewAgent const& a : overview->agents) {
        if (a.agent_id == k_ego_agent_id) saw_host_ego = true;
        if (a.agent_id == 1u) saw_bot = true;
    }
    EXPECT_TRUE(saw_host_ego) << "the host's own spawned agent is missing from the overview";
    EXPECT_TRUE(saw_bot) << "the host's other spawned agent is missing from the overview";
    EXPECT_EQ(overview->map_width_mm, 2'000'000);  // makeFlatMap is 2000 m x 2000 m

    // A request byte with no registered responder (k_overview_terrain_request) gets no reply.
    bool terrain_reply = false;
    for (int t = 0; t < 50; ++t) {
        browser_link->sendQuery(encodeOverviewTerrainRequest());
        host.poll();
        host.tick();
        for (auto const& [from, dg] : browser_link->receive()) {
            if (messageType(dg) == MessageType::k_overview_terrain) terrain_reply = true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_FALSE(terrain_reply) << "an unregistered request byte must never be answered";
}

// With the Hello latch filter, a stranger's non-Hello datagram must neither
// steal the served peer (session hijack) nor reach the protocol layer at all:
// the served client keeps receiving snapshots addressed to ITS port.
TEST(UdpSessionTest, StrangerDatagramsCannotStealTheSession) {
    std::optional<UdpChannel> host_link;
    std::optional<UdpChannel> client_link;
    std::optional<UdpChannel> attacker_link;
    try {
        host_link.emplace(0);
        host_link->setLatchFilter(static_cast<std::uint8_t>(MessageType::k_hello));
        client_link.emplace(0);
        client_link->connectTo("127.0.0.1", host_link->localPort());
        attacker_link.emplace(0);
        attacker_link->connectTo("127.0.0.1", host_link->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    GameHost host(
        map, initial, &*host_link,
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256,
        1);  // snapshot every tick, so the legit client hears constantly

    // Legit client latches via Hello.
    bool welcomed = false;
    for (int t = 0; t < 400 && !welcomed; ++t) {
        client_link->send(encodeHello());
        host.poll();
        host.tick();
        for (auto const& [from, dg] : client_link->receive()) {
            if (messageType(dg) == MessageType::k_welcome) welcomed = true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(welcomed) << "legit client never got a Welcome";

    // The attacker spams non-Hello traffic (a spawn request + raw garbage) --
    // datagrams that, without the latch filter, would re-latch the peer and
    // steal the snapshot stream.
    int snapshots_after_attack = 0;
    for (int t = 0; t < 200; ++t) {
        attacker_link->send(
            encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_heavy), 0, 0}));
        attacker_link->send({std::byte{0x7F}, std::byte{0x00}});
        host.poll();
        host.tick();
        for (auto const& [from, dg] : client_link->receive()) {
            if (messageType(dg) == MessageType::k_snapshot_part) ++snapshots_after_attack;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_GT(snapshots_after_attack, 0)
        << "the served client stopped hearing the host -- the attacker stole the session";
    // And the attacker never got a slot of its own, nor an agent from its
    // spawn request -- only the legit client holds one.
    EXPECT_EQ(host.joinerCount(), 1U);
    EXPECT_TRUE(host.clientIds().empty());
}

// The forged-Hello slot-exhaustion fix (forged-Hello session
// hijack): a stranger's Hello-shaped datagram that carries no admission
// token, or the wrong one, must never open a peer slot -- not even
// transiently -- while a legitimate client, which learns the real token from
// the server's own out-of-band challenge reply and attaches it automatically,
// still joins through the ordinary retry-Hello loop untouched.
TEST(UdpSessionTest, ForgedHelloWithoutTheAdmissionTokenNeverOpensASlot) {
    std::optional<UdpChannel> host_link;
    std::optional<UdpChannel> attacker_link;
    std::optional<UdpChannel> client_link;
    try {
        host_link.emplace(0);
        host_link->setLatchFilter(static_cast<std::uint8_t>(MessageType::k_hello));
        attacker_link.emplace(0);
        attacker_link->connectTo("127.0.0.1", host_link->localPort());
        client_link.emplace(0);
        client_link->connectTo("127.0.0.1", host_link->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    GameHost host(
        map, initial, &*host_link,
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);

    // A bare Hello (no trailing token at all -- exactly what the old, unfixed
    // wire format looked like) and a Hello with a WRONG token: the attacker
    // never listens for the server's challenge reply (a program that doesn't
    // implement this exchange can't), so it can never learn the real one.
    std::vector<std::byte> const bare_hello = encodeHello();
    std::vector<std::byte> wrong_token_hello = encodeHello();
    for (int i = 0; i < 8; ++i) wrong_token_hello.push_back(std::byte{0xAB});
    for (int t = 0; t < 300; ++t) {
        attacker_link->send(bare_hello);
        attacker_link->send(wrong_token_hello);
        host.poll();
        host.tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_EQ(host_link->peerCount(), 0U) << "a forged Hello opened a transport-level slot";
    EXPECT_EQ(host.joinerCount(), 0U) << "a forged Hello was admitted as a joiner";

    // A legitimate client, using the ordinary retry-Hello loop (no code aware
    // of tokens at all), still joins: its own UdpChannel learns the token from
    // the server's challenge reply and attaches it to the retry automatically.
    bool welcomed = false;
    for (int t = 0; t < 400 && !welcomed; ++t) {
        client_link->send(encodeHello());
        host.poll();
        host.tick();
        for (auto const& [from, dg] : client_link->receive()) {
            if (messageType(dg) == MessageType::k_welcome) welcomed = true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_TRUE(welcomed) << "the legitimate client never joined";
    EXPECT_EQ(host_link->peerCount(), 1U);
    EXPECT_EQ(host.joinerCount(), 1U);
}

// Multi-joiner over real sockets: three independent client sockets join one
// host, each gets its OWN agent id, and each keeps receiving its own snapshot
// stream. This is the socket-level regression for the shared-slot bug (two
// clients on one machine reading as one agent, each seeing half the updates).
TEST(UdpSessionTest, ThreeClientsOnRealSocketsGetDistinctIdsAndOwnStreams) {
    std::optional<UdpChannel> host_link;
    std::vector<UdpChannel> client_links;
    try {
        host_link.emplace(0);
        host_link->setLatchFilter(static_cast<std::uint8_t>(MessageType::k_hello));
        for (int i = 0; i < 3; ++i) {
            client_links.emplace_back(0);
            client_links.back().connectTo("127.0.0.1", host_link->localPort());
        }
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    GameHost host(
        map, initial, &*host_link,
        [](Loadout const& loadout, double x, double y) {
            PlayerState p = makeAgent(x, y, 0);
            p.spawn.suit_type = loadout.suit;
            p.spawn.loadout.weapons = loadout.weapons;
            return p;
        },
        512, 5);

    std::vector<std::uint64_t> ids(client_links.size(), k_unspawned_agent_id);
    std::vector<bool> spawn_requested(client_links.size(), false);
    std::vector<int> snapshots(client_links.size(), 0);
    auto const all_spawned = [&] {
        return std::all_of(ids.begin(), ids.end(),
                           [](std::uint64_t id) { return id != k_unspawned_agent_id; });
    };
    for (int t = 0; t < 1200 && !all_spawned(); ++t) {
        for (std::size_t i = 0; i < client_links.size(); ++i) {
            if (!spawn_requested[i]) client_links[i].send(encodeHello());
        }
        host.poll();
        host.tick();
        for (std::size_t i = 0; i < client_links.size(); ++i) {
            for (auto const& [from, dg] : client_links[i].receive()) {
                if (messageType(dg) != MessageType::k_welcome) continue;
                std::uint64_t const id = decodeWelcomeAgentId(dg);
                if (id == k_unspawned_agent_id) {
                    if (spawn_requested[i]) continue;
                    client_links[i].send(encodeSpawnRequest(
                        SpawnRequestData{defaultLoadout(suit::SuitType::k_light),
                                         1000 * static_cast<std::int64_t>(i), 0}));
                    spawn_requested[i] = true;
                } else {
                    ids[i] = id;
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(all_spawned()) << "not every client spawned";
    EXPECT_EQ(host.joinerCount(), 3U);
    std::vector<std::uint64_t> sorted = ids;
    std::sort(sorted.begin(), sorted.end());
    EXPECT_EQ(std::unique(sorted.begin(), sorted.end()), sorted.end()) << "clients shared an id";
    for (std::uint64_t const id : ids) EXPECT_TRUE(hasAgent(host.state(), id));

    // Each client's own stream keeps flowing, in parallel.
    for (int t = 0; t < 200; ++t) {
        host.poll();
        host.tick();
        for (std::size_t i = 0; i < client_links.size(); ++i) {
            for (auto const& [from, dg] : client_links[i].receive()) {
                MessageType const type = messageType(dg);
                if (type == MessageType::k_snapshot_part) {
                    ++snapshots[i];
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    for (std::size_t i = 0; i < snapshots.size(); ++i) {
        EXPECT_GT(snapshots[i], 0) << "client " << i << " was starved of snapshots";
    }
}

// End to end over real sockets with the admission token on: a host with 15 bots serves a
// one-datagram Welcome holding only the joiner, the joiner keeps applying snapshots, nothing is
// dropped as oversize, and three chat lines in one tick give one routed line and two private wait
// lines.
TEST(UdpSessionTest, CrowdedSessionWelcomesInOneDatagramAndRateLimitsChat) {
    std::optional<UdpChannel> host_link;
    std::optional<UdpChannel> client_link;
    try {
        host_link.emplace(0);
        host_link->setLatchFilter(static_cast<std::uint8_t>(MessageType::k_hello));
        client_link.emplace(0);
        client_link->connectTo("127.0.0.1", host_link->localPort());
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback UDP here: " << e.what();
    }

    GameMap const map = makeFlatMap();
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    GameHost host(
        map, initial, &*host_link,
        [](Loadout const& loadout, double x, double y) {
            PlayerState p = makeAgent(x, y, 0);
            p.spawn.suit_type = loadout.suit;
            p.spawn.loadout.weapons = loadout.weapons;
            return p;
        },
        512, 5);
    for (int i = 0; i < 15; ++i) {
        (void)host.addBot(makeAgent(2000.0 + 1500.0 * i, 5000.0, 0));
    }

    // The app's join order: Hello (retried until answered), Welcome, spawn request, Welcome.
    ReliableStream stream;
    std::int64_t now_ticks = 0;
    std::optional<GameClient> client;
    std::uint64_t my_id = k_unspawned_agent_id;
    std::size_t welcome_bytes = 0;
    bool connected = false;
    bool spawn_requested = false;
    std::vector<ChatLine> heard;
    std::int64_t last_applied_ns = -1;
    TestSnapshotReceiver snapshots;
    int snapshots_applied = 0;
    auto const pump_client = [&] {
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, raw] : client_link->receive()) stream.unwrap(std::move(raw), &inner);
        for (std::vector<std::byte> const& dg : inner) {
            switch (messageType(dg)) {
                case MessageType::k_welcome: {
                    connected = true;
                    std::uint64_t const id = decodeWelcomeAgentId(dg);
                    if (id == k_unspawned_agent_id) {
                        if (!spawn_requested) {
                            client_link->send(encodeSpawnRequest(SpawnRequestData{
                                defaultLoadout(suit::SuitType::k_light), 3000, 0}));
                            spawn_requested = true;
                        }
                    } else if (!client) {
                        my_id = id;
                        welcome_bytes = dg.size();
                        client.emplace(map, id, decodeWelcomeWorld(dg), 512);
                    }
                    break;
                }
                case MessageType::k_snapshot_part: {
                    if (!client) break;
                    std::optional<ReceivedSnapshot> const received = snapshots.receive(dg);
                    if (!received) break;
                    WorldState const& snap = received->world;
                    std::int64_t const snap_ns = toNanos(snap.tick);
                    if (snap_ns > last_applied_ns) {
                        client->applySnapshot(snap);
                        last_applied_ns = snap_ns;
                        ++snapshots_applied;
                    }
                    break;
                }
                case MessageType::k_chat_line:
                    heard.push_back(decodeChatLine(dg));
                    break;
                default:
                    break;
            }
        }
        for (std::vector<std::byte>& out : stream.drainOutgoing(++now_ticks)) {
            client_link->send(std::move(out));
        }
    };
    for (int t = 0; t < 1200 && !client; ++t) {
        if (!connected) client_link->send(encodeHello());
        host.poll();
        host.tick();
        pump_client();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(client.has_value()) << "the joiner never spawned";
    EXPECT_LE(welcome_bytes, k_max_whole_payload_bytes);
    EXPECT_EQ(client->state().agents.size(), 1U);

    for (int t = 0; t < 200; ++t) {
        PlayerInputState in;
        in.controls.jet_held = (t % 2) == 0;
        PredictedTick const predicted = client->predict(in);
        client_link->send(encodeInputs({predicted.controls}, predicted.actions));
        host.poll();
        host.tick();
        pump_client();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_GT(snapshots_applied, 1) << "the joiner stopped applying snapshots";
    EXPECT_TRUE(hasAgent(client->state(), my_id));
    EXPECT_EQ(host_link->oversizeDrops(), 0U);

    (void)host.takeLocalChat();
    heard.clear();
    for (char const* text : {"one", "two", "three"}) {
        stream.send(encodeChat(ChatMessage{ChatScope::k_all, text}));
    }
    for (std::vector<std::byte>& out : stream.drainOutgoing(++now_ticks)) {
        client_link->send(std::move(out));
    }
    for (int t = 0; t < 200; ++t) {
        host.poll();
        host.tick();
        pump_client();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    std::vector<ChatLine> const host_heard = host.takeLocalChat();
    ASSERT_EQ(host_heard.size(), 1U);
    EXPECT_EQ(host_heard[0].text, "one");
    int waits = 0;
    int routed = 0;
    for (ChatLine const& line : heard) {
        if (line.from_agent == k_server_chat_agent_id &&
            line.text.rfind("chat blocked, wait ", 0) == 0) {
            ++waits;
        } else if (line.text == "one" || line.text == "two" || line.text == "three") {
            ++routed;
            EXPECT_EQ(line.text, "one");
        }
    }
    EXPECT_EQ(routed, 1);
    EXPECT_EQ(waits, 2);
    EXPECT_EQ(host_link->oversizeDrops(), 0U);
}

}  // namespace
}  // namespace unbound
