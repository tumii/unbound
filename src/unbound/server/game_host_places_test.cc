/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/net/row_batches.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/game_version.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/player_limit.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/suit_cap.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// GameHost's player places and spectator places over the loopback link: who is admitted, who holds
// a player place, what a joiner without one is told, the counts serverInfo gives, and what becomes
// of a spectator's spawn marker.
namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;

// Host ticks after which no spawn or team request is held back any longer.
constexpr int k_settle_ticks = static_cast<int>(k_team_request_refill_ns / k_test_tick_ns) + 1;

struct Message {
    Bytes bytes;
    bool reliable = false;
    MessageType type() const { return messageType(bytes); }
};

// One test-side joiner: its endpoint, its reliable sub-stream and what it got.
struct Peer {
    explicit Peer(Channel& channel) : link(&channel) {}
    Channel* link;
    ReliableStream stream;
    std::int64_t now_ticks = 0;
    std::uint64_t agent_id = k_unspawned_agent_id;
    std::vector<Message> got;

    void receive() {
        for (auto& [from, dg] : link->receive()) {
            bool const reliable = messageType(dg) == MessageType::k_reliable;
            std::vector<Bytes> inner;
            stream.unwrap(std::move(dg), &inner);
            for (Bytes& m : inner) {
                if (messageType(m) == MessageType::k_welcome) agent_id = decodeWelcomeAgentId(m);
                got.push_back({std::move(m), reliable});
            }
        }
    }
    std::vector<Message> ofType(MessageType type, std::size_t from = 0) const {
        std::vector<Message> out;
        for (std::size_t i = from; i < got.size(); ++i) {
            if (got[i].type() == type) out.push_back(got[i]);
        }
        return out;
    }
    std::size_t count(MessageType type, std::size_t from = 0) const {
        return ofType(type, from).size();
    }
    std::vector<JoinRefusalReason> refusals() const {
        std::vector<JoinRefusalReason> out;
        for (Message const& m : ofType(MessageType::k_join_refused)) {
            out.push_back(decodeJoinRefused(m.bytes));
        }
        return out;
    }
};

struct Setup {
    int players = 0;
    int spectators = 0;
    ModeKind kind = ModeKind::k_ctf;
    bool listen_host = false;
};

WorldState worldOf(bool with_ego) {
    WorldState w;
    if (with_ego) w.agents = {makeAgent(0.0, 0.0, k_ego_agent_id)};
    return w;
}

// A host in a long warmup. The ego of a listen host is on team 1 where the mode has teams.
struct Rig {
    LoopbackLink link;
    GameHost host;
    Setup setup;
    std::deque<Peer> peers;
    std::int64_t next_spawn_x_mm = 0;

    explicit Rig(Setup const& s)
        : host(
              makeFlatMap(), worldOf(s.listen_host), &link.server(),
              [](Loadout const& loadout, double x, double y) {
                  return makeAgent(x, y, 0, loadout.suit);
              },
              256, 5),
          setup(s) {
        host.configureServerInfo("s", "flat", s.players, s.listen_host, s.spectators);
        setMode(s.kind);
        if (s.listen_host && host.matchState().team_count > 0) {
            EXPECT_TRUE(host.requestLocalTeam(1)) << "setup";
        }
        expectCountsAddUp();
    }

    void setMode(ModeKind kind) {
        ModeRules rules = rulesFor(kind);
        rules.warmup_s = 600;
        host.setModeRules(rules);
    }

    std::size_t connections() const { return host.joinerCount() + (setup.listen_host ? 1 : 0); }

    // What serverInfo promises in every state; checked after every step.
    void expectCountsAddUp() const {
        ServerInfoData const info = host.serverInfo();
        EXPECT_EQ(static_cast<std::size_t>(info.player_count + info.spectator_count),
                  connections());
        EXPECT_LE(info.spectator_count, info.max_spectators);
        if (setup.players > 0) EXPECT_LE(info.player_count, info.max_players);
    }
    void expectCounts(int players, int spectators) const {
        ServerInfoData const info = host.serverInfo();
        EXPECT_EQ(int{info.player_count}, players);
        EXPECT_EQ(int{info.spectator_count}, spectators);
    }

    void step() {
        for (Peer& peer : peers) {
            for (Bytes& out : peer.stream.drainOutgoing(++peer.now_ticks)) {
                peer.link->send(std::move(out));
            }
            peer.link->send(encodePing(peer.now_ticks));  // none is released as silent
        }
        link.advance();
        host.poll();
        host.tick();
        link.advance();
        for (Peer& peer : peers) peer.receive();
        expectCountsAddUp();
    }
    void run(int count) {
        for (int t = 0; t < count; ++t) step();
    }

    // A client that says one Hello, admitted or not.
    Peer& knock(Bytes const& hello = encodeHello()) {
        Peer& peer = peers.emplace_back(peers.empty() ? link.client() : link.addClient());
        peer.link->send(hello);
        run(2);
        return peer;
    }
    // A joiner that has said Hello and nothing else.
    Peer& join() {
        std::size_t const before = host.joinerCount();
        Peer& peer = knock();
        EXPECT_GT(peer.count(MessageType::k_welcome), 0u) << "setup: not admitted";
        EXPECT_EQ(host.joinerCount(), before + 1) << "setup: not admitted";
        return peer;
    }
    void leave(Peer& peer) {
        std::size_t const before = host.joinerCount();
        peer.link->send(encodeLeave(peer.stream.epoch()));
        run(2);
        EXPECT_EQ(host.joinerCount(), before - 1) << "setup: it did not leave";
    }
    void request(Peer& peer, TeamRequestKind kind, std::uint8_t team = 0,
                 PlayerRole role = PlayerRole::k_flex) {
        peer.stream.send(encodeTeamRequest(TeamRequestData{kind, team, role}));
        run(k_settle_ticks);
    }
    void askToSpawn(Peer& peer, bool reserve_only = false) {
        next_spawn_x_mm += 5000;
        askAt(peer, next_spawn_x_mm, reserve_only);
    }
    void askAt(Peer& peer, std::int64_t x_mm, bool reserve_only = false,
               suit::SuitType suit = suit::SuitType::k_medium) {
        SpawnRequestData spawn{defaultLoadout(suit), x_mm, 0};
        spawn.reserve_only = reserve_only;
        peer.link->send(encodeSpawnRequest(spawn));
        run(k_settle_ticks);
    }
    // A joiner with an id, on `team` where the mode has teams.
    Peer& player(std::uint8_t team = 1) {
        Peer& peer = join();
        if (host.matchState().team_count > 0) request(peer, TeamRequestKind::k_join_team, team);
        askToSpawn(peer);
        EXPECT_NE(peer.agent_id, k_unspawned_agent_id) << "setup: no agent id";
        return peer;
    }
    // A joiner with an id that gave its player place back.
    Peer& formerPlayer() {
        Peer& peer = player();
        request(peer, TeamRequestKind::k_spectate);
        EXPECT_EQ(teamOf(peer), k_spectator_team) << "setup";
        return peer;
    }

    // The server's team of a joiner with an id.
    std::optional<std::uint8_t> teamOf(Peer const& peer) const {
        for (auto const& p : host.commandPlayers()) {
            if (p.agent_id == peer.agent_id) return p.team;
        }
        return std::nullopt;
    }
};

std::size_t countLine(Peer const& peer, std::string_view text, std::size_t from) {
    std::size_t n = 0;
    for (Message const& m : peer.ofType(MessageType::k_chat_line, from)) {
        ChatLine const line = decodeChatLine(m.bytes);
        if (line.text != text) continue;
        EXPECT_EQ(line.from_agent, k_server_chat_agent_id);
        EXPECT_TRUE(m.reliable);
        ++n;
    }
    return n;
}

// Since `from`, `peer` was told exactly once that no player place is free.
void expectToldToWatch(Peer const& peer, std::size_t from) {
    EXPECT_EQ(countLine(peer, k_players_full_line, from), 1u);
    std::vector<Message> const assigned = peer.ofType(MessageType::k_team_assigned, from);
    ASSERT_EQ(assigned.size(), 1u);
    TeamAssignedData const data = decodeTeamAssigned(assigned[0].bytes);
    EXPECT_EQ(data.team_id, k_spectator_team);
    EXPECT_TRUE(data.forced);
    EXPECT_TRUE(assigned[0].reliable);
}

void expectToldNothing(Peer const& peer, std::size_t from) {
    EXPECT_EQ(peer.count(MessageType::k_chat_line, from), 0u);
    EXPECT_EQ(peer.count(MessageType::k_team_assigned, from), 0u);
}

// Whose marker stands where, in the host's order.
std::vector<std::tuple<std::uint64_t, std::int64_t, std::int64_t>> markerSpots(
    GameHost const& host) {
    std::vector<std::tuple<std::uint64_t, std::int64_t, std::int64_t>> out;
    for (SpawnMarkerEntryData const& row : host.spawnMarkers()) {
        out.emplace_back(row.agent_id, row.marker.x_mm, row.marker.y_mm);
    }
    return out;
}

// Two spawn columns well away from every one askToSpawn uses, and from each other.
constexpr std::int64_t k_spot_x_mm = 200'000;
constexpr std::int64_t k_other_spot_x_mm = -200'000;
// A reservation distance shorter than the gaps between askToSpawn's columns.
constexpr double k_kept_apart_m = 3.0;

std::ptrdiff_t markersAt(GameHost const& host, std::int64_t x_mm) {
    auto const spots = markerSpots(host);
    return std::count_if(spots.begin(), spots.end(), [&](auto const& spot) {
        return std::get<1>(spot) == x_mm && std::get<2>(spot) == 0;
    });
}

std::ptrdiff_t markersOf(GameHost const& host, std::uint64_t agent_id) {
    auto const spots = markerSpots(host);
    return std::count_if(spots.begin(), spots.end(),
                         [&](auto const& spot) { return std::get<0>(spot) == agent_id; });
}

void expectBodyAt(GameHost const& host, std::uint64_t agent_id, std::int64_t x_mm) {
    auto const& agents = host.state().agents;
    auto const body = std::find_if(agents.begin(), agents.end(), [&](PlayerState const& a) {
        return a.spawn.agent_id == agent_id;
    });
    ASSERT_NE(body, agents.end()) << "agent " << agent_id << " has no body";
    EXPECT_QUANTITY_EQ(body->live.body.position.x, exactLengthFromMm(x_mm));
}

// `peer`'s spawn at `x_mm` was placed exactly there: its body and its only marker.
void expectPlacedAt(GameHost const& host, Peer const& peer, std::int64_t x_mm) {
    expectBodyAt(host, peer.agent_id, x_mm);
    EXPECT_EQ(markersOf(host, peer.agent_id), 1);
    EXPECT_EQ(markersAt(host, x_mm), 1);
}

void egoAsksAt(GameHost& host, std::int64_t x_mm, bool reserve_only = false) {
    host.respawnLocal(
        makeAgent(static_cast<double>(x_mm), 0.0, k_ego_agent_id, suit::SuitType::k_medium),
        Vec3d{1.0, 0.0, 0.0}, reserve_only);
}

// The marker rows `peer` got since `from`, as the bytes of one whole list.
Bytes markerRowsSince(Peer const& peer, std::size_t from) {
    std::vector<SpawnMarkerEntryData> rows;
    for (Message const& m : peer.ofType(MessageType::k_spawn_markers_batch, from)) {
        std::vector<SpawnMarkerEntryData> const batch = decodeSpawnMarkerBatch(m.bytes).rows;
        rows.insert(rows.end(), batch.begin(), batch.end());
    }
    return encodeSpawnMarkers(rows);
}

void expectRefusedAsFull(Peer const& peer) {
    EXPECT_EQ(peer.refusals(), std::vector{JoinRefusalReason::k_server_full});
    EXPECT_EQ(peer.count(MessageType::k_welcome), 0u);
}

// --- admission -----------------------------------------------------------------------------------

TEST(GameHostPlacesTest, TheLastPlaceIsGivenAndTheNextHelloIsRefusedUntilSomebodyLeaves) {
    for (bool const listen_host : {false, true}) {
        SCOPED_TRACE(listen_host ? "listen host" : "dedicated host");
        Rig rig({.players = 2, .spectators = 1, .listen_host = listen_host});
        while (rig.connections() < 3) {
            ASSERT_FALSE(serverFull(rig.host.serverInfo()));
            (void)rig.join();
            ASSERT_FALSE(HasFailure());
        }
        EXPECT_TRUE(serverFull(rig.host.serverInfo()));

        std::size_t const joiners = rig.host.joinerCount();
        expectRefusedAsFull(rig.knock());
        EXPECT_EQ(rig.host.joinerCount(), joiners);

        rig.leave(rig.peers.front());
        EXPECT_FALSE(serverFull(rig.host.serverInfo()));
        (void)rig.join();
        EXPECT_TRUE(serverFull(rig.host.serverInfo()));
    }
}

TEST(GameHostPlacesTest, WhateverTheJoinersDoTheyFillTheServerAlike) {
    enum class Does { k_nothing, k_watches, k_picked, k_plays };
    using enum Does;
    std::vector<std::vector<Does>> const crowds = {{k_nothing, k_nothing, k_nothing},
                                                   {k_watches, k_watches, k_watches},
                                                   {k_plays, k_picked, k_nothing},
                                                   {k_watches, k_nothing, k_plays}};
    for (std::size_t i = 0; i < crowds.size(); ++i) {
        SCOPED_TRACE(i);
        Rig rig({.players = 2, .spectators = 1});
        for (Does const does : crowds[i]) {
            if (does == k_plays) {
                (void)rig.player();
                continue;
            }
            Peer& peer = rig.join();
            if (does == k_watches) rig.request(peer, TeamRequestKind::k_spectate);
            if (does == k_picked) rig.request(peer, TeamRequestKind::k_join_team, 2);
        }
        rig.expectCounts(2, 1);  // the watchers beyond the spectator place count as players
        expectRefusedAsFull(rig.knock());
    }
}

TEST(GameHostPlacesTest, WithoutAPlayerLimitNobodyIsRefusedAndEverybodyMayPlay) {
    for (int const spectators : {0, 1}) {
        SCOPED_TRACE(spectators);
        Rig rig({.players = 0, .spectators = spectators});
        for (int i = 0; i < 4; ++i) (void)rig.player();
        for (int i = 0; i < 3; ++i) (void)rig.join();
        rig.expectCounts(7 - spectators, spectators);
        EXPECT_FALSE(serverFull(rig.host.serverInfo()));
    }
}

TEST(GameHostPlacesTest, WithoutSpectatorPlacesTheConnectionsAreHeldToThePlayers) {
    Rig rig({.players = 2});
    // A caller that names no spectator places gets none.
    rig.host.configureServerInfo("s", "flat", 2, /*local_player_is_playing=*/false);
    EXPECT_EQ(rig.host.serverInfo().max_spectators, 0);
    Peer& a = rig.join();
    rig.request(a, TeamRequestKind::k_spectate);
    rig.expectCounts(1, 0);
    Peer& b = rig.join();
    rig.expectCounts(2, 0);
    expectRefusedAsFull(rig.knock());
    // Whoever is connected always finds a player place.
    for (Peer* peer : {&a, &b}) {
        std::size_t const mark = peer->got.size();
        rig.request(*peer, TeamRequestKind::k_join_team, 1);
        rig.askToSpawn(*peer);
        EXPECT_EQ(countLine(*peer, k_players_full_line, mark), 0u);
        EXPECT_TRUE(hasAgent(rig.host.state(), peer->agent_id));
    }
    rig.expectCounts(2, 0);
}

TEST(GameHostPlacesTest, TheConfiguredPlacesAreLoweredToWhatFits) {
    Rig rig({});
    for (int const players : {-1, 0, 1, k_max_players_limit, k_max_players_limit + 1}) {
        for (int const spectators : {-1, 0, k_default_max_spectators, k_max_connections}) {
            SCOPED_TRACE(std::to_string(players) + " and " + std::to_string(spectators));
            rig.host.configureServerInfo("s", "flat", players, false, spectators);
            ServerInfoData const info = rig.host.serverInfo();
            EXPECT_EQ(int{info.max_players}, std::clamp(players, 0, k_max_players_limit));
            EXPECT_EQ(int{info.max_spectators}, spectatorPlaces(players, spectators));
        }
    }
}

TEST(GameHostPlacesTest, TheCountsStopAtWhatAByteHolds) {
    Rig rig({});
    for (int i = 0; i < 260; ++i) {
        (i == 0 ? rig.link.client() : rig.link.addClient()).send(encodeHello());
    }
    rig.link.advance();
    rig.host.poll();
    ASSERT_EQ(rig.host.joinerCount(), 260u) << "setup";
    rig.expectCounts(255, 0);
}

TEST(GameHostPlacesTest, AFullServerStillTellsAnotherVersionThatItIsAnother) {
    Rig rig({.players = 1, .spectators = 1});
    (void)rig.player();
    (void)rig.join();
    ASSERT_TRUE(serverFull(rig.host.serverInfo())) << "setup";
    Peer const& other = rig.knock(encodeHello(k_game_versions.end()[-2].version));
    EXPECT_EQ(other.refusals(), std::vector{JoinRefusalReason::k_version_mismatch});
    EXPECT_EQ(rig.host.joinerCount(), 2u);
}

// --- asking for a place while none is free -------------------------------------------------------

struct TeamAsk {
    ModeKind kind;
    TeamRequestKind request;
    std::uint8_t team;
};
constexpr TeamAsk k_team_asks[] = {
    {ModeKind::k_ctf, TeamRequestKind::k_join_team, 1},
    {ModeKind::k_ctf, TeamRequestKind::k_auto_team, 0},
    {ModeKind::k_ffa, TeamRequestKind::k_join_team, 0},
    {ModeKind::k_ffa, TeamRequestKind::k_auto_team, 0},
};

TEST(GameHostPlacesTest, ATeamRequestWithoutAFreePlaceMakesASpectatorUntilOneIsFree) {
    for (TeamAsk const& ask : k_team_asks) {
        for (bool const holder_leaves : {false, true}) {
            SCOPED_TRACE(std::string{modeName(ask.kind)} +
                         (ask.request == TeamRequestKind::k_auto_team ? " auto" : " pick") +
                         (holder_leaves ? ", a holder leaves" : ", a holder spectates"));
            Rig rig({.players = 2, .spectators = 1, .kind = ask.kind});
            Peer& holder = rig.player();
            (void)rig.player();
            Peer& late = rig.join();
            for (int again = 0; again < 2; ++again) {
                std::size_t const mark = late.got.size();
                rig.request(late, ask.request, ask.team);
                expectToldToWatch(late, mark);
                EXPECT_EQ(late.agent_id, k_unspawned_agent_id);
                EXPECT_GT(late.count(MessageType::k_snapshot_part, mark), 0u) << "still served";
                EXPECT_EQ(rig.host.joinerCount(), 3u);
                rig.expectCounts(2, 1);
            }

            if (holder_leaves) {
                rig.leave(holder);
            } else {
                rig.request(holder, TeamRequestKind::k_spectate);
            }
            std::size_t const mark = late.got.size();
            rig.request(late, ask.request, ask.team);
            EXPECT_EQ(countLine(late, k_players_full_line, mark), 0u);
            for (Message const& m : late.ofType(MessageType::k_team_assigned, mark)) {
                EXPECT_FALSE(decodeTeamAssigned(m.bytes).forced);
            }
            rig.askToSpawn(late);
            EXPECT_TRUE(hasAgent(rig.host.state(), late.agent_id));
            rig.expectCounts(2, holder_leaves ? 0 : 1);
        }
    }
}

TEST(GameHostPlacesTest, AFormerPlayerFindsItsPlaceTakenAndWatchesUnderItsIdUntilOneIsFree) {
    for (TeamRequestKind const kind :
         {TeamRequestKind::k_join_team, TeamRequestKind::k_auto_team}) {
        Rig rig({.players = 1, .spectators = 1});
        Peer& former = rig.formerPlayer();
        std::uint64_t const id = former.agent_id;
        Peer& holder = rig.player();
        std::size_t const mark = former.got.size();
        rig.request(former, kind, 1);
        expectToldToWatch(former, mark);
        EXPECT_EQ(rig.host.clientIds(), (std::vector{id, holder.agent_id}));
        EXPECT_EQ(rig.teamOf(former), k_spectator_team);
        EXPECT_FALSE(hasAgent(rig.host.state(), id));
        EXPECT_GT(former.count(MessageType::k_snapshot_part, mark), 0u) << "still served";
        rig.expectCounts(1, 1);

        rig.leave(holder);
        rig.request(former, kind, 1);
        rig.askToSpawn(former);
        EXPECT_EQ(former.agent_id, id);
        EXPECT_TRUE(hasAgent(rig.host.state(), id));
    }
}

TEST(GameHostPlacesTest, AFirstSpawnInATeamlessModeWithoutAFreePlaceMakesASpectator) {
    for (bool const holder_leaves : {false, true}) {
        SCOPED_TRACE(holder_leaves ? "a holder leaves" : "a holder spectates");
        Rig rig({.players = 2, .spectators = 1, .kind = ModeKind::k_ffa});
        Peer& holder = rig.player();
        (void)rig.player();
        Peer& late = rig.join();
        for (int again = 0; again < 2; ++again) {
            std::size_t const mark = late.got.size();
            rig.askToSpawn(late);
            expectToldToWatch(late, mark);
            std::vector<Message> const welcomes = late.ofType(MessageType::k_welcome, mark);
            ASSERT_EQ(welcomes.size(), 1u);
            EXPECT_EQ(decodeWelcomeAgentId(welcomes[0].bytes), k_unspawned_agent_id);
            EXPECT_GT(late.count(MessageType::k_snapshot_part, mark), 0u) << "still served";
            EXPECT_EQ(rig.host.clientIds().size(), 2u);
            rig.expectCounts(2, 1);
        }

        if (holder_leaves) {
            rig.leave(holder);
        } else {
            rig.request(holder, TeamRequestKind::k_spectate);
        }
        std::size_t const mark = late.got.size();
        rig.askToSpawn(late);
        EXPECT_EQ(countLine(late, k_players_full_line, mark), 0u);
        EXPECT_EQ(late.count(MessageType::k_team_assigned, mark), 0u);
        EXPECT_TRUE(hasAgent(rig.host.state(), late.agent_id));
    }
}

TEST(GameHostPlacesTest, AReservationWithoutAFreePlaceIsIgnored) {
    Rig rig({.players = 1, .spectators = 1, .kind = ModeKind::k_ffa});
    (void)rig.player();
    Peer& late = rig.join();
    std::size_t const markers = rig.host.spawnMarkers().size();
    std::size_t const mark = late.got.size();
    rig.askToSpawn(late, /*reserve_only=*/true);
    expectToldNothing(late, mark);
    EXPECT_EQ(late.count(MessageType::k_welcome, mark), 0u);
    EXPECT_EQ(rig.host.spawnMarkers().size(), markers);
    EXPECT_EQ(rig.host.joinerCount(), 2u);
    rig.expectCounts(1, 1);
}

TEST(GameHostPlacesTest, ARequestRefusedAPlaceRemovesOnlyTheAskersOwnSpawnMarker) {
    enum class Ask { k_spawn, k_join_team, k_auto_team };
    for (bool const reserved_before : {false, true}) {
        for (Ask const ask : {Ask::k_spawn, Ask::k_join_team, Ask::k_auto_team}) {
            SCOPED_TRACE(std::string{reserved_before ? "a marker from before" : "no marker"} +
                         ", ask " + std::to_string(static_cast<int>(ask)));
            Rig rig({.players = 1, .spectators = 1, .kind = ModeKind::k_ffa});
            Peer& late = rig.join();
            if (reserved_before) rig.askToSpawn(late, /*reserve_only=*/true);
            ASSERT_EQ(rig.host.spawnMarkers().size(), reserved_before ? 1u : 0u) << "setup";
            Peer const& holder = rig.player();
            auto others = markerSpots(rig.host);
            ASSERT_EQ(others.size(), reserved_before ? 2u : 1u) << "setup";
            std::erase_if(others,
                          [&](auto const& spot) { return std::get<0>(spot) != holder.agent_id; });
            ASSERT_EQ(others.size(), 1u) << "setup";

            std::size_t const mark = late.got.size();
            if (ask == Ask::k_spawn) rig.askToSpawn(late);
            if (ask == Ask::k_join_team) rig.request(late, TeamRequestKind::k_join_team, 0);
            if (ask == Ask::k_auto_team) rig.request(late, TeamRequestKind::k_auto_team);
            EXPECT_EQ(countLine(late, k_players_full_line, mark), 1u);
            EXPECT_EQ(markerSpots(rig.host), others);
            rig.askToSpawn(late, /*reserve_only=*/true);
            EXPECT_EQ(countLine(late, k_players_full_line, mark), 1u) << "a reservation is ignored";
            EXPECT_EQ(markerSpots(rig.host), others);
        }
    }
}

TEST(GameHostPlacesTest, AReservationAfterARefusedPlaceSetsNoMarkerAlsoOnceAPlaceIsFree) {
    Rig rig({.players = 1, .spectators = 2, .kind = ModeKind::k_ffa});
    Peer& holder = rig.player();
    Peer& refused = rig.join();
    Peer& fresh = rig.join();
    rig.askToSpawn(refused);
    ASSERT_EQ(countLine(refused, k_players_full_line, 0), 1u) << "setup";
    rig.leave(holder);
    rig.askToSpawn(refused, /*reserve_only=*/true);
    EXPECT_TRUE(rig.host.spawnMarkers().empty());
    rig.askToSpawn(fresh, /*reserve_only=*/true);
    EXPECT_EQ(rig.host.spawnMarkers().size(), 1u) << "one that was never refused still reserves";
}

TEST(GameHostPlacesTest, ASpawnRequestWithoutATeamPickAddsNoMarkerAfterSpectatingRemovedIt) {
    Rig rig({.players = 1, .spectators = 1});
    Peer& peer = rig.join();
    rig.request(peer, TeamRequestKind::k_join_team, 1);
    rig.askToSpawn(peer, /*reserve_only=*/true);
    ASSERT_EQ(rig.host.spawnMarkers().size(), 1u) << "setup";
    rig.request(peer, TeamRequestKind::k_spectate);  // its pick is gone
    EXPECT_TRUE(rig.host.spawnMarkers().empty());
    std::size_t const mark = peer.got.size();
    rig.askToSpawn(peer);
    EXPECT_EQ(countLine(peer, k_pick_team_first_line, mark), 1u);
    EXPECT_TRUE(rig.host.spawnMarkers().empty());
}

// In a mode with teams the missing pick is the answer, whether or not a place is free.
TEST(GameHostPlacesTest, ASpawnRequestBeforeATeamPickIsToldToPickATeamAlsoWhenFull) {
    Rig rig({.players = 1, .spectators = 1});
    (void)rig.player();
    Peer& late = rig.join();
    std::size_t const mark = late.got.size();
    rig.askToSpawn(late);
    EXPECT_EQ(countLine(late, k_pick_team_first_line, mark), 1u);
    EXPECT_EQ(countLine(late, k_players_full_line, mark), 0u);
    EXPECT_EQ(late.count(MessageType::k_team_assigned, mark), 0u);
}

TEST(GameHostPlacesTest, APickOfATeamTheModeHasNotGotIsIgnoredWhileEveryPlaceIsHeld) {
    Rig rig({.players = 1, .spectators = 2});
    Peer& holder = rig.player();
    Peer& late = rig.join();
    auto const missing = static_cast<std::uint8_t>(rig.host.matchState().team_count + 1);
    std::size_t const mark = late.got.size();
    for (std::uint8_t const team : {std::uint8_t{0}, missing, k_spectator_team}) {
        rig.request(late, TeamRequestKind::k_join_team, team);
    }
    expectToldNothing(late, mark);
    EXPECT_EQ(rig.host.joinerCount(), 2u);
    rig.expectCounts(1, 1);
    // It took no place either: once the holder has left, another joiner gets the only one.
    rig.leave(holder);
    Peer const& next = rig.player();
    EXPECT_TRUE(hasAgent(rig.host.state(), next.agent_id));
}

// --- a spectator's spawn marker ------------------------------------------------------------------

TEST(GameHostPlacesTest, APlayerThatStopsPlayingFreesItsSpotAtOnce) {
    for (bool const forced : {false, true}) {
        SCOPED_TRACE(forced ? "forceSpectate" : "its own request");
        Rig rig({.kind = ModeKind::k_ffa});
        rig.host.setSpawnReservationDistance(k_kept_apart_m);
        Peer& a = rig.join();
        rig.askAt(a, k_spot_x_mm);
        expectPlacedAt(rig.host, a, k_spot_x_mm);
        Peer& b = rig.join();
        rig.askAt(b, k_spot_x_mm, /*reserve_only=*/true);
        ASSERT_EQ(rig.host.spawnMarkers().size(), 2u) << "setup";
        ASSERT_EQ(markersAt(rig.host, k_spot_x_mm), 1) << "setup: A's marker keeps B away";

        if (forced) {
            ASSERT_TRUE(rig.host.forceSpectate(a.agent_id));
        } else {
            rig.request(a, TeamRequestKind::k_spectate);
        }
        EXPECT_EQ(markersOf(rig.host, a.agent_id), 0);
        EXPECT_EQ(rig.host.spawnMarkers().size(), 1u) << "B's own stays";
        rig.askAt(b, k_spot_x_mm);
        expectPlacedAt(rig.host, b, k_spot_x_mm);
    }
}

TEST(GameHostPlacesTest, TheEgoThatStopsPlayingFreesItsSpotAtOnce) {
    for (bool const forced : {false, true}) {
        SCOPED_TRACE(forced ? "forceSpectate" : "requestLocalSpectate");
        Rig rig({.kind = ModeKind::k_ffa, .listen_host = true});
        rig.host.setSpawnReservationDistance(k_kept_apart_m);
        egoAsksAt(rig.host, k_spot_x_mm);
        ASSERT_EQ(markersOf(rig.host, k_ego_agent_id), 1) << "setup";
        Peer& b = rig.join();
        rig.askAt(b, k_spot_x_mm, /*reserve_only=*/true);
        ASSERT_EQ(markersAt(rig.host, k_spot_x_mm), 1) << "setup: the ego's marker keeps B away";

        EXPECT_TRUE(forced ? rig.host.forceSpectate(k_ego_agent_id)
                           : rig.host.requestLocalSpectate());
        EXPECT_EQ(markersOf(rig.host, k_ego_agent_id), 0);
        rig.askAt(b, k_spot_x_mm);
        expectPlacedAt(rig.host, b, k_spot_x_mm);
    }
}

TEST(GameHostPlacesTest, AJoinerWithoutAnIdThatSpectatesFreesItsSpotForBothTeams) {
    Rig rig({});
    ModeRules rules = rulesFor(ModeKind::k_ctf);
    rules.warmup_s = 600;
    rules.suit_cap_thirds.fill(k_suit_cap_unlimited);
    rules.suit_cap_thirds[static_cast<std::size_t>(suit::SuitType::k_heavy)] = 0;
    rig.host.setModeRules(rules);
    rig.host.setSpawnReservationDistance(k_kept_apart_m);
    Peer& a = rig.join();
    rig.request(a, TeamRequestKind::k_join_team, 1);
    rig.askAt(a, k_spot_x_mm, /*reserve_only=*/false, suit::SuitType::k_heavy);
    ASSERT_EQ(a.agent_id, k_unspawned_agent_id) << "setup: its suit is full";
    ASSERT_EQ(markersAt(rig.host, k_spot_x_mm), 1) << "setup: a refused suit keeps the marker";
    Peer& ally = rig.join();
    rig.request(ally, TeamRequestKind::k_join_team, 1);
    rig.askAt(ally, k_spot_x_mm, /*reserve_only=*/true);
    ASSERT_EQ(rig.host.spawnMarkers().size(), 2u) << "setup";
    ASSERT_EQ(markersAt(rig.host, k_spot_x_mm), 1) << "setup: A's marker keeps its ally away";

    rig.request(a, TeamRequestKind::k_spectate);
    EXPECT_EQ(rig.host.spawnMarkers().size(), 1u);
    EXPECT_EQ(markersAt(rig.host, k_spot_x_mm), 0);
    rig.askAt(ally, k_spot_x_mm);
    expectPlacedAt(rig.host, ally, k_spot_x_mm);
    Peer& enemy = rig.join();
    rig.request(enemy, TeamRequestKind::k_join_team, 2);
    ASSERT_TRUE(rig.host.forceSpectate(ally.agent_id)) << "two bodies would push each other";
    rig.askAt(enemy, k_spot_x_mm);
    expectPlacedAt(rig.host, enemy, k_spot_x_mm);
}

TEST(GameHostPlacesTest, AJoinerWithoutAnIdThatSpectatedReservesNothingUntilItSpawns) {
    Rig rig({.kind = ModeKind::k_ffa});
    Peer& peer = rig.join();
    rig.request(peer, TeamRequestKind::k_spectate);
    rig.askAt(peer, k_spot_x_mm, /*reserve_only=*/true);
    EXPECT_TRUE(rig.host.spawnMarkers().empty());
    rig.askAt(peer, k_spot_x_mm);
    expectPlacedAt(rig.host, peer, k_spot_x_mm);
}

TEST(GameHostPlacesTest, AJoinerWithoutAnIdThatSpectatedKeepsTheMarkerOfASpawnRefusedForItsSuit) {
    Rig rig({.kind = ModeKind::k_ffa});
    ModeRules rules = rulesFor(ModeKind::k_ffa);
    rules.warmup_s = 600;
    rules.suit_cap_thirds.fill(k_suit_cap_unlimited);
    rules.suit_cap_thirds[static_cast<std::size_t>(suit::SuitType::k_heavy)] = 0;
    rig.host.setModeRules(rules);
    Peer& peer = rig.join();
    rig.request(peer, TeamRequestKind::k_spectate);
    rig.askAt(peer, k_spot_x_mm, /*reserve_only=*/false, suit::SuitType::k_heavy);
    EXPECT_EQ(peer.count(MessageType::k_respawn_refused), 1u);
    EXPECT_EQ(peer.agent_id, k_unspawned_agent_id);
    EXPECT_EQ(rig.host.spawnMarkers().size(), 1u);
    EXPECT_EQ(markersAt(rig.host, k_spot_x_mm), 1);
}

TEST(GameHostPlacesTest, ASpectatorsSpawnRequestsGiveNoMarkerAndNoBody) {
    for (ModeKind const kind : {ModeKind::k_ffa, ModeKind::k_ctf}) {
        SCOPED_TRACE(modeName(kind));
        Rig rig({.kind = kind, .listen_host = true});
        Peer& peer = rig.formerPlayer();
        ASSERT_TRUE(rig.host.requestLocalSpectate()) << "setup";
        std::uint32_t const ego_refusals = rig.host.localRespawnRefusals();
        for (bool const reserve_only : {true, false}) {
            SCOPED_TRACE(reserve_only ? "a reservation" : "a spawn");
            rig.askAt(peer, k_spot_x_mm, reserve_only);
            egoAsksAt(rig.host, k_other_spot_x_mm, reserve_only);
            rig.step();
            EXPECT_TRUE(rig.host.spawnMarkers().empty());
            EXPECT_FALSE(hasAgent(rig.host.state(), peer.agent_id));
            EXPECT_FALSE(hasAgent(rig.host.state(), k_ego_agent_id));
        }
        EXPECT_EQ(rig.host.localRespawnRefusals(), ego_refusals);
    }
}

// A ladder promotion replays the last request, which is how a remembered one shows.
TEST(GameHostPlacesTest, ASpectatorsUnmarkedSpawnRequestIsStillRememberedAsItsLast) {
    for (bool const reserve_only : {false, true}) {
        SCOPED_TRACE(reserve_only ? "a reservation" : "a spawn");
        Rig rig({.listen_host = true});
        Peer& peer = rig.formerPlayer();
        ASSERT_TRUE(rig.host.requestLocalSpectate()) << "setup";
        rig.askAt(peer, k_spot_x_mm, reserve_only);
        egoAsksAt(rig.host, k_other_spot_x_mm, reserve_only);
        ASSERT_TRUE(rig.host.spawnMarkers().empty()) << "setup";
        rig.setMode(ModeKind::k_duel);
        rig.run(k_settle_ticks);
        expectBodyAt(rig.host, peer.agent_id, k_spot_x_mm);
        expectBodyAt(rig.host, k_ego_agent_id, k_other_spot_x_mm);
    }
}

// With no request on record a promotion takes the server's default pick, not the old spot.
TEST(GameHostPlacesTest, ResetTeamsForNewModeForgetsTheSpawnRequestsSetModeRulesKeeps) {
    for (bool const reset : {false, true}) {
        SCOPED_TRACE(reset ? "rules, then reset" : "rules alone");
        Rig rig({.listen_host = true});
        Peer& peer = rig.formerPlayer();
        ASSERT_TRUE(rig.host.requestLocalSpectate()) << "setup";
        rig.askAt(peer, k_spot_x_mm);
        egoAsksAt(rig.host, k_other_spot_x_mm);
        rig.setMode(ModeKind::k_duel);
        if (reset) rig.host.resetTeamsForNewMode();
        rig.run(k_settle_ticks);
        for (std::uint64_t const id : {peer.agent_id, k_ego_agent_id}) {
            SCOPED_TRACE(id);
            EXPECT_TRUE(hasAgent(rig.host.state(), id));
            EXPECT_EQ(markersOf(rig.host, id), 1);
        }
        EXPECT_EQ(markersAt(rig.host, k_spot_x_mm), reset ? 0 : 1);
        EXPECT_EQ(markersAt(rig.host, k_other_spot_x_mm), reset ? 0 : 1);
    }
}

TEST(GameHostPlacesTest, AWaitingDuelistKeepsItsMarkerAndIsPromotedAtItsLastSpot) {
    Rig rig({.kind = ModeKind::k_duel});
    Peer& duelist = rig.player(1);
    (void)rig.player(2);
    Peer& waiting = rig.player(1);
    ASSERT_EQ(rig.teamOf(waiting), k_spectator_team) << "setup: it waits behind the duelists";
    rig.askAt(waiting, k_other_spot_x_mm);
    auto const before = markerSpots(rig.host);
    ASSERT_EQ(markersAt(rig.host, k_other_spot_x_mm), 1) << "setup";
    rig.request(waiting, TeamRequestKind::k_spectate);
    EXPECT_EQ(markerSpots(rig.host), before);
    ASSERT_TRUE(rig.host.forceSpectate(waiting.agent_id));
    EXPECT_EQ(markerSpots(rig.host), before);
    rig.askAt(waiting, k_spot_x_mm, /*reserve_only=*/true);
    EXPECT_EQ(markersAt(rig.host, k_spot_x_mm), 1) << "it may still move its reservation";
    EXPECT_FALSE(hasAgent(rig.host.state(), waiting.agent_id));

    rig.leave(duelist);
    rig.run(k_settle_ticks);
    expectPlacedAt(rig.host, waiting, k_spot_x_mm);
}

TEST(GameHostPlacesTest, AForfeitChangesNoSpawnMarkerWhetherAcceptedOrRefused) {
    for (bool const accepted : {false, true}) {
        SCOPED_TRACE(accepted ? "accepted" : "refused");
        Rig rig({.kind = ModeKind::k_duel});
        Peer& duelist = rig.player(1);
        (void)rig.player(2);
        if (accepted) (void)rig.player(1);
        auto const before = markerSpots(rig.host);
        ASSERT_EQ(before.size(), accepted ? 3u : 2u) << "setup";
        std::size_t const mark = duelist.got.size();
        rig.request(duelist, TeamRequestKind::k_spectate);
        EXPECT_EQ(countLine(duelist, k_forfeit_refused_line, mark), accepted ? 0u : 1u);
        EXPECT_EQ(hasAgent(rig.host.state(), duelist.agent_id), !accepted);
        EXPECT_EQ(markerSpots(rig.host), before);
    }
}

TEST(GameHostPlacesTest, TheTickAfterAMarkerIsRemovedSendsEveryPeerItsShorterList) {
    Rig rig({.kind = ModeKind::k_ffa});
    Peer& a = rig.player();
    (void)rig.player();
    (void)rig.player();
    std::vector<std::size_t> marks;
    for (Peer const& peer : rig.peers) marks.push_back(peer.got.size());
    ASSERT_TRUE(rig.host.forceSpectate(a.agent_id));
    ASSERT_EQ(rig.host.spawnMarkers().size(), 2u);
    rig.step();
    for (std::size_t i = 0; i < rig.peers.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_GT(rig.peers[i].count(MessageType::k_spawn_markers_batch, marks[i]), 0u);
        EXPECT_EQ(markerRowsSince(rig.peers[i], marks[i]),
                  encodeSpawnMarkers(rig.host.spawnMarkersFor(rig.link.peerOf(i))));
    }
}

// End to end by datagrams alone: what B is told of A's spot, before and after A stops playing.
TEST(GameHostPlacesTest, ASpectatorsSpotIsSeenFreeAndTakenByAnotherPlayer) {
    Rig rig({.kind = ModeKind::k_ffa});
    rig.host.setSpawnReservationDistance(k_kept_apart_m);
    Peer& a = rig.join();
    Peer& b = rig.join();
    // Who holds the spot in the last batch B got since `from`.
    auto const holders = [&](std::size_t from) {
        std::vector<std::uint64_t> ids;
        std::vector<Message> const batches = b.ofType(MessageType::k_spawn_markers_batch, from);
        if (batches.empty()) return ids;
        for (SpawnMarkerEntryData const& row : decodeSpawnMarkerBatch(batches.back().bytes).rows) {
            if (row.marker.x_mm == k_spot_x_mm) ids.push_back(row.agent_id);
        }
        return ids;
    };
    rig.askAt(a, k_spot_x_mm);
    EXPECT_EQ(holders(0), std::vector{a.agent_id});
    std::size_t mark = b.got.size();
    rig.request(a, TeamRequestKind::k_spectate);
    EXPECT_GT(b.count(MessageType::k_spawn_markers_batch, mark), 0u);
    EXPECT_TRUE(holders(mark).empty());
    mark = b.got.size();
    rig.askAt(b, k_spot_x_mm);
    EXPECT_EQ(holders(mark), std::vector{b.agent_id});
    expectBodyAt(rig.host, b.agent_id, k_spot_x_mm);
    EXPECT_FALSE(hasAgent(rig.host.state(), a.agent_id));
}

// --- who holds a place ---------------------------------------------------------------------------

TEST(GameHostPlacesTest, APickWithoutABodyHoldsThePlace) {
    Rig rig({.players = 1, .spectators = 1});
    Peer& picked = rig.join();
    rig.expectCounts(0, 1);
    rig.request(picked, TeamRequestKind::k_join_team, 1);
    ASSERT_EQ(picked.agent_id, k_unspawned_agent_id) << "setup: a pick alone gives no id";
    rig.expectCounts(1, 0);
    Peer& late = rig.join();
    std::size_t const mark = late.got.size();
    rig.request(late, TeamRequestKind::k_join_team, 2);
    expectToldToWatch(late, mark);
    rig.askToSpawn(picked);
    EXPECT_TRUE(hasAgent(rig.host.state(), picked.agent_id));
}

TEST(GameHostPlacesTest, TheEgoOfAListenHostHoldsItsPlaceAlsoWhileItWatches) {
    Rig rig({.players = 1, .spectators = 1, .listen_host = true});
    Peer& late = rig.join();
    for (bool const watches : {false, true}) {
        SCOPED_TRACE(watches ? "it watches" : "it plays");
        if (watches) rig.host.spectateLocal();
        std::size_t const mark = late.got.size();
        rig.request(late, TeamRequestKind::k_join_team, 2);
        expectToldToWatch(late, mark);
        rig.expectCounts(1, 1);
    }
    EXPECT_TRUE(rig.host.requestLocalTeam(2)) << "it may play again";
}

TEST(GameHostPlacesTest, AHolderChangesTeamAndRoleWhileEveryPlaceIsHeld) {
    Rig rig({.players = 2, .spectators = 1});
    Peer& playing = rig.player(1);
    Peer& picked = rig.join();
    rig.request(picked, TeamRequestKind::k_join_team, 1);
    (void)rig.join();
    ASSERT_TRUE(serverFull(rig.host.serverInfo())) << "setup";
    for (Peer* holder : {&playing, &picked}) {
        SCOPED_TRACE(holder == &playing ? "with a body" : "with a pick only");
        std::size_t const mark = holder->got.size();
        rig.request(*holder, TeamRequestKind::k_auto_team);
        rig.request(*holder, TeamRequestKind::k_join_team, 1, PlayerRole::k_capper);
        rig.request(*holder, TeamRequestKind::k_join_team, 2, PlayerRole::k_defense);
        EXPECT_EQ(countLine(*holder, k_players_full_line, mark), 0u);
        rig.askToSpawn(*holder);
        EXPECT_EQ(rig.teamOf(*holder), 2);
        EXPECT_TRUE(hasAgent(rig.host.state(), holder->agent_id));
        std::vector<ScoreEntryData> const rows = rig.host.scores();
        EXPECT_TRUE(std::any_of(rows.begin(), rows.end(), [&](ScoreEntryData const& row) {
            return row.agent_id == holder->agent_id && row.role == PlayerRole::k_defense;
        }));
        rig.expectCounts(2, 1);
    }
}

TEST(GameHostPlacesTest, APlayerMayAlwaysWatchAndItsPlaceGoesToTheNextWhoAsks) {
    Rig rig({.players = 2, .spectators = 1});
    Peer& first = rig.player(1);
    (void)rig.player(2);
    Peer& watcher = rig.join();
    rig.request(watcher, TeamRequestKind::k_spectate);
    rig.expectCounts(2, 1);

    std::size_t mark = first.got.size();
    rig.request(first, TeamRequestKind::k_spectate);
    EXPECT_EQ(rig.teamOf(first), k_spectator_team);
    EXPECT_FALSE(hasAgent(rig.host.state(), first.agent_id));
    EXPECT_EQ(countLine(first, k_players_full_line, mark), 0u);
    EXPECT_EQ(rig.host.joinerCount(), 3u);
    rig.expectCounts(2, 1);  // two watch, one of them beyond the spectator place

    rig.request(watcher, TeamRequestKind::k_join_team, 1);
    rig.askToSpawn(watcher);
    EXPECT_TRUE(hasAgent(rig.host.state(), watcher.agent_id));
    mark = first.got.size();
    rig.request(first, TeamRequestKind::k_join_team, 1);
    expectToldToWatch(first, mark);
}

TEST(GameHostPlacesTest, ForceTeamMovesAHolderAndNoSpectatorWhileEveryPlaceIsHeld) {
    Rig rig({.players = 1, .spectators = 1});
    Peer& watcher = rig.formerPlayer();
    Peer& holder = rig.player(1);
    std::size_t mark = watcher.got.size();
    EXPECT_FALSE(rig.host.forceTeam(watcher.agent_id, 1));
    rig.run(5);
    expectToldNothing(watcher, mark);
    EXPECT_EQ(rig.teamOf(watcher), k_spectator_team);

    mark = holder.got.size();
    EXPECT_TRUE(rig.host.forceTeam(holder.agent_id, 2));
    rig.run(5);
    EXPECT_EQ(rig.teamOf(holder), 2);
    std::vector<Message> const assigned = holder.ofType(MessageType::k_team_assigned, mark);
    ASSERT_EQ(assigned.size(), 1u);
    EXPECT_EQ(decodeTeamAssigned(assigned[0].bytes).team_id, 2);

    ASSERT_TRUE(rig.host.forceSpectate(holder.agent_id));
    EXPECT_TRUE(rig.host.forceTeam(watcher.agent_id, 1)) << "the place is free now";
    EXPECT_EQ(rig.teamOf(watcher), 1);
}

TEST(GameHostPlacesTest, AWaitingDuelistHoldsItsPlaceUntilItLeaves) {
    Rig rig({.players = 3, .spectators = 1, .kind = ModeKind::k_duel});
    (void)rig.player(1);
    (void)rig.player(2);
    Peer& waiting = rig.player(1);
    ASSERT_EQ(rig.teamOf(waiting), k_spectator_team) << "setup: it waits behind the duelists";
    Peer& late = rig.join();
    for (bool const spectates : {false, true}) {
        SCOPED_TRACE(spectates ? "after it asked to spectate" : "while it waits");
        if (spectates) rig.request(waiting, TeamRequestKind::k_spectate);
        std::size_t const mark = late.got.size();
        rig.request(late, TeamRequestKind::k_join_team, 1);
        expectToldToWatch(late, mark);
        rig.expectCounts(3, 1);
    }
    rig.leave(waiting);
    std::size_t const mark = late.got.size();
    rig.request(late, TeamRequestKind::k_join_team, 1);
    rig.askToSpawn(late);
    EXPECT_EQ(countLine(late, k_players_full_line, mark), 0u);
    EXPECT_NE(late.agent_id, k_unspawned_agent_id);
}

// All three are on the ladder, so the duel starts with three places held and two to give.
TEST(GameHostPlacesTest, AModeChangeMovesNobodyBecauseOfACount) {
    Rig rig({.players = 2, .spectators = 1});
    Peer& former = rig.formerPlayer();
    Peer& a = rig.player(1);
    Peer& b = rig.player(2);
    std::vector<Peer*> const everyone = {&former, &a, &b};
    for (ModeKind const kind : {ModeKind::k_duel, ModeKind::k_ffa, ModeKind::k_ctf}) {
        SCOPED_TRACE(modeName(kind));
        std::vector<std::size_t> marks;
        for (Peer const* peer : everyone) marks.push_back(peer->got.size());
        rig.setMode(kind);
        rig.host.resetTeamsForNewMode();
        rig.run(k_settle_ticks);
        EXPECT_EQ(rig.host.joinerCount(), 3u);
        rig.expectCounts(2, 1);
        for (std::size_t i = 0; i < everyone.size(); ++i) {
            EXPECT_EQ(countLine(*everyone[i], k_players_full_line, marks[i]), 0u);
            EXPECT_EQ(everyone[i]->count(MessageType::k_join_refused), 0u);
            EXPECT_EQ(everyone[i]->count(MessageType::k_team_assigned, marks[i]), 0u);
        }
    }
}

}  // namespace
}  // namespace unbound
