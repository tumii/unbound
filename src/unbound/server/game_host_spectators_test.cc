/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/net/spectator_message.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/player_name.hpp"
#include "unbound/common/game_version.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/player_limit.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/spectator_list.hpp"
#include "unbound/state/world.hpp"

// GameHost::spectators and when a live joiner and the record feed get it, over the loopback link.
// What a delayed joiner gets is in game_host_delay_stream_test.cc.
namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;
using Names = std::vector<std::string>;

constexpr int k_cadence = static_cast<int>(k_roster_rebroadcast_ticks);

// One test-side joiner: its endpoint, its reliable sub-stream and what it got.
struct Peer {
    explicit Peer(Channel& channel) : link(&channel) {}
    Channel* link;
    ReliableStream stream;
    std::int64_t now_ticks = 0;
    std::uint64_t agent_id = k_unspawned_agent_id;
    std::vector<Bytes> got;

    // The spectator lists it got from `from` on.
    std::vector<SpectatorList> lists(std::size_t from = 0) const {
        std::vector<SpectatorList> out;
        for (std::size_t i = from; i < got.size(); ++i) {
            if (messageType(got[i]) == MessageType::k_spectators) {
                out.push_back(decodeSpectators(got[i]));
            }
        }
        return out;
    }
};

WorldState egoWorld() {
    WorldState w;
    w.agents = {makeAgent(0.0, 0.0, k_ego_agent_id)};
    return w;
}

// A host in a long warmup; its ego "hosty" plays on team 1 of a listen host unless told otherwise.
struct Rig {
    LoopbackLink link;
    GameHost host;
    std::deque<Peer> peers;
    std::uint64_t ticks = 0;

    explicit Rig(ModeKind kind = ModeKind::k_ctf, bool listen_host = true)
        : host(
              makeFlatMap(), egoWorld(), &link.server(),
              [](Loadout const& loadout, double x, double y) {
                  return makeAgent(x, y, 0, loadout.suit);
              },
              256, 5) {
        host.configureServerInfo("s", "flat", k_max_players_limit, listen_host);
        ModeRules rules = rulesFor(kind);
        rules.warmup_s = 600;
        host.setModeRules(rules);
        if (listen_host) {
            host.setLocalIdentity(AgentIdentity{.name = "hosty", .body_color = {9, 8, 7, 255}});
            if (kind == ModeKind::k_ctf) EXPECT_TRUE(host.requestLocalTeam(1)) << "setup";
        }
    }

    void sendAll() {
        for (Peer& peer : peers) {
            for (Bytes& out : peer.stream.drainOutgoing(++peer.now_ticks)) {
                peer.link->send(std::move(out));
            }
            peer.link->send(encodePing(peer.now_ticks));
        }
        link.advance();
    }
    void receiveAll() {
        link.advance();
        for (Peer& peer : peers) {
            for (auto& [from, dg] : peer.link->receive())
                peer.stream.unwrap(std::move(dg), &peer.got);
            for (Bytes const& m : peer.got) {
                if (messageType(m) == MessageType::k_welcome) {
                    peer.agent_id = decodeWelcomeAgentId(m);
                }
            }
        }
    }
    // One host tick. Every joiner pings, so none is released as silent.
    void step() {
        sendAll();
        host.poll();
        host.tick();
        ++ticks;
        receiveAll();
    }
    void run(int count) {
        for (int t = 0; t < count; ++t) step();
    }
    // Runs to the tick after one that repeats the list, so the next one is far away.
    void runPastCadence() {
        do {
            step();
        } while (ticks % k_roster_rebroadcast_ticks != 1);
    }

    // A joiner that has said Hello and nothing else.
    Peer& hello() {
        Peer& peer = peers.emplace_back(peers.empty() ? link.client() : link.addClient());
        peer.link->send(encodeHello());
        run(3);
        return peer;
    }
    // Hello and a name.
    Peer& helloAs(std::string const& name) {
        Peer& peer = hello();
        identify(peer, name);
        return peer;
    }
    void identify(Peer& peer, std::string const& name) {
        peer.link->send(
            encodePlayerInfo(AgentIdentity{.name = name, .body_color = {1, 2, 3, 255}}));
        run(3);
    }
    void request(Peer& peer, TeamRequestKind kind, std::uint8_t team = 0) {
        peer.stream.send(encodeTeamRequest(TeamRequestData{kind, team}));
        run(3);
    }
    void spawn(Peer& peer) {
        std::int64_t const x_mm = 3000 * static_cast<std::int64_t>(peers.size());
        peer.link->send(encodeSpawnRequest(
            SpawnRequestData{defaultLoadout(suit::SuitType::k_medium), x_mm, 0}));
        run(3);
        EXPECT_NE(peer.agent_id, k_unspawned_agent_id) << "setup: no agent id";
    }
    // A joiner with a body on `team`.
    Peer& player(std::string const& name, std::uint8_t team) {
        Peer& peer = helloAs(name);
        request(peer, TeamRequestKind::k_join_team, team);
        spawn(peer);
        EXPECT_TRUE(hasAgent(host.state(), peer.agent_id)) << "setup: " << name << " has no body";
        return peer;
    }

    // What the scoreboard calls `agent_id`.
    std::string nameOf(std::uint64_t agent_id) const {
        for (auto const& p : host.commandPlayers()) {
            if (p.agent_id == agent_id) return p.name;
        }
        ADD_FAILURE() << "setup: no player " << agent_id;
        return "";
    }
};

SpectatorList listOf(Names names) {
    auto const total = static_cast<std::uint8_t>(names.size());
    return {.total = total, .names = std::move(names)};
}

void expectWatching(Rig const& rig, Names const& names) {
    SpectatorList const list = rig.host.spectators();
    EXPECT_EQ(list.names, names);
    EXPECT_EQ(int{list.total}, static_cast<int>(names.size()));
}

// --- who is on the list --------------------------------------------------------------------------

TEST(GameHostSpectatorsTest, NobodyWatchesAHostThatPlaysAlone) {
    Rig rig;
    expectWatching(rig, {});
    rig.run(5);
    expectWatching(rig, {});
}

TEST(GameHostSpectatorsTest, AJoinerIsListedFromItsHelloUntilItsFirstSpawnWhateverItAskedFor) {
    Rig rig;
    Peer& p = rig.hello();
    expectWatching(rig, {std::string{k_connecting_name}});
    rig.identify(p, "ada");
    expectWatching(rig, {"ada"});
    rig.request(p, TeamRequestKind::k_spectate);
    expectWatching(rig, {"ada"});
    rig.request(p, TeamRequestKind::k_join_team, 2);
    ASSERT_EQ(p.agent_id, k_unspawned_agent_id) << "setup: a pick alone gives no id";
    expectWatching(rig, {"ada"});
    rig.spawn(p);
    expectWatching(rig, {});
}

TEST(GameHostSpectatorsTest, APlayerThatGoesToSpectateIsBackOnTheListUntilItPlaysAgain) {
    Rig rig;
    Peer& p = rig.player("ada", 2);
    expectWatching(rig, {});
    rig.request(p, TeamRequestKind::k_spectate);
    expectWatching(rig, {"ada"});
    rig.request(p, TeamRequestKind::k_join_team, 1);
    expectWatching(rig, {});
    ASSERT_TRUE(rig.host.forceSpectate(p.agent_id));
    expectWatching(rig, {"ada"});
}

// A shootout gives the dead no new body, so the player stays on its team without one.
TEST(GameHostSpectatorsTest, ADeadPlayerIsNotWatching) {
    Rig rig(ModeKind::k_shootout);
    ASSERT_TRUE(rig.host.requestLocalTeam(1));
    Peer& p = rig.player("ada", 2);
    expectWatching(rig, {});
    p.stream.send(encodeSuicideRequest());
    bool died = false;
    for (int t = 0; t < 20 && !died; ++t) {
        rig.step();
        for (auto const& death : rig.host.events().deaths) died |= death.victim == p.agent_id;
    }
    ASSERT_TRUE(died) << "setup: it never died";
    for (int t = 0; t < 10; ++t) {
        ASSERT_FALSE(hasAgent(rig.host.state(), p.agent_id)) << "setup: it has a body again";
        expectWatching(rig, {});
        rig.step();
    }
}

TEST(GameHostSpectatorsTest, AJoinerThatLeavesIsGoneWithAndWithoutAnAgentId) {
    Rig rig;
    Peer& with_id = rig.player("ada", 2);
    Peer& without_id = rig.helloAs("bob");
    rig.request(with_id, TeamRequestKind::k_spectate);
    expectWatching(rig, {"ada", "bob"});
    with_id.link->send(encodeLeave(with_id.stream.epoch()));
    rig.step();
    expectWatching(rig, {"bob"});
    without_id.link->send(encodeLeave(without_id.stream.epoch()));
    rig.step();
    expectWatching(rig, {});
}

TEST(GameHostSpectatorsTest, ABotIsNeverListed) {
    Rig rig;
    for (std::uint8_t const team : {std::uint8_t{0}, std::uint8_t{1}, k_spectator_team}) {
        PlayerState bot = makeAgent(-5000.0 - 1000.0 * team, 0.0);
        bot.spawn.team_id = team;
        std::uint64_t const id = rig.host.addBot(bot);
        rig.host.setBotIdentity(id, AgentIdentity{.name = "botty"});
        rig.step();
        expectWatching(rig, {});
    }
}

TEST(GameHostSpectatorsTest, TheEgoOfAListenHostIsListedWhileItSpectates) {
    Rig rig;
    expectWatching(rig, {});
    rig.host.requestLocalSpectate();
    expectWatching(rig, {"hosty"});
    ASSERT_TRUE(rig.host.requestLocalTeam(2));
    expectWatching(rig, {});
}

TEST(GameHostSpectatorsTest, TheEgoOfADedicatedHostIsNeverListed) {
    Rig rig(ModeKind::k_ctf, /*listen_host=*/false);
    rig.host.spectateLocal();
    ASSERT_EQ(rig.host.localTeam(), k_spectator_team) << "setup";
    expectWatching(rig, {});
    (void)rig.helloAs("ada");
    expectWatching(rig, {"ada"});
}

TEST(GameHostSpectatorsTest, AWaitingLadderEntrantIsListedAndTheDuelistsAreNot) {
    Rig rig(ModeKind::k_duel);
    Peer& first = rig.player("ada", 2);
    Peer& second = rig.helloAs("bob");
    rig.request(second, TeamRequestKind::k_join_team, 2);
    rig.spawn(second);
    rig.run(10);
    ASSERT_NE(rig.host.localTeam(), k_spectator_team) << "setup: the ego is a duelist";
    ASSERT_TRUE(hasAgent(rig.host.state(), first.agent_id)) << "setup: the other duelist";
    expectWatching(rig, {"bob"});
}

// --- order, names and the cap --------------------------------------------------------------------

TEST(GameHostSpectatorsTest, TheEgoComesFirstThenTheJoinersInJoinOrder) {
    Rig rig;
    Peer& a = rig.helloAs("a");
    Peer& b = rig.player("b", 2);
    (void)rig.player("plays", 2);
    Peer& c = rig.helloAs("c");
    rig.request(c, TeamRequestKind::k_join_team, 1);
    Peer& d = rig.player("d", 1);
    // They come to the list in another order than they joined.
    rig.request(d, TeamRequestKind::k_spectate);
    rig.request(b, TeamRequestKind::k_spectate);
    rig.host.requestLocalSpectate();
    expectWatching(rig, {"hosty", "a", "b", "c", "d"});
    // A gets its agent id last and keeps its place.
    rig.request(a, TeamRequestKind::k_join_team, 2);
    rig.spawn(a);
    expectWatching(rig, {"hosty", "b", "c", "d"});
    rig.request(a, TeamRequestKind::k_spectate);
    expectWatching(rig, {"hosty", "a", "b", "c", "d"});
}

TEST(GameHostSpectatorsTest, WithoutANameAnAgentHasItsScoreboardNameAndAnyoneElseAStandIn) {
    Rig rig;
    Peer& never_told = rig.hello();
    rig.request(never_told, TeamRequestKind::k_join_team, 2);
    rig.spawn(never_told);
    rig.request(never_told, TeamRequestKind::k_spectate);
    Peer& told_empty = rig.helloAs("");
    rig.request(told_empty, TeamRequestKind::k_join_team, 2);
    rig.spawn(told_empty);
    rig.request(told_empty, TeamRequestKind::k_spectate);
    (void)rig.hello();
    (void)rig.helloAs("");
    std::string const first = rig.nameOf(never_told.agent_id);
    std::string const second = rig.nameOf(told_empty.agent_id);
    ASSERT_FALSE(first.empty()) << "setup";
    ASSERT_FALSE(second.empty()) << "setup";
    expectWatching(
        rig, {first, second, std::string{k_connecting_name}, std::string{k_invalid_player_name}});
}

TEST(GameHostSpectatorsTest, ANameIsCutToTheLongestOneTheWireCarries) {
    Rig rig;
    std::string const longest(k_max_player_name_bytes, 'x');
    rig.host.requestLocalSpectate();
    for (std::string const& name : {longest, longest + "y", longest + longest}) {
        rig.host.setLocalIdentity(AgentIdentity{.name = name});
        expectWatching(rig, {longest});
    }
}

// --- names are cleaned where the host takes them in ----------------------------------------------

// "ada" with a line break, a NUL, a control byte and the first half of a character in it.
std::string const k_dirty_ada = std::string("a\n\0d\x01\xC3", 6) + "a";
// Names with nothing to show: control bytes, spaces, a zero-width space, half a character.
Names const k_unusable = {"\n\x01", "   ", "\xE2\x80\x8B", "\xC3"};

std::string rosterNameOf(GameHost const& host, std::uint64_t agent_id) {
    for (AgentIdentity const& entry : host.roster()) {
        if (entry.agent_id == agent_id) return entry.name;
    }
    return "(not in the roster)";
}

std::string scoreNameOf(GameHost const& host, std::uint64_t agent_id) {
    for (ScoreEntryData const& row : host.scores()) {
        if (row.agent_id == agent_id) return row.name;
    }
    return "(no score row)";
}

void expectNamedEverywhere(Rig const& rig, std::uint64_t agent_id, std::string const& name) {
    EXPECT_EQ(rosterNameOf(rig.host, agent_id), name);
    EXPECT_EQ(scoreNameOf(rig.host, agent_id), name);
    EXPECT_EQ(rig.nameOf(agent_id), name);
}

TEST(GameHostNamesTest, AJoinersDirtyNameIsCleanEverywhere) {
    Rig rig;
    Peer& p = rig.helloAs(k_dirty_ada);
    expectWatching(rig, {"ada"});
    rig.request(p, TeamRequestKind::k_join_team, 2);
    rig.spawn(p);
    expectNamedEverywhere(rig, p.agent_id, "ada");
    rig.request(p, TeamRequestKind::k_spectate);
    expectWatching(rig, {"ada"});
}

TEST(GameHostNamesTest, TheEgosDirtyNameIsCleanEverywhere) {
    Rig rig;
    rig.host.setLocalIdentity(AgentIdentity{.name = k_dirty_ada});
    rig.step();
    expectNamedEverywhere(rig, k_ego_agent_id, "ada");
    rig.host.requestLocalSpectate();
    expectWatching(rig, {"ada"});
}

TEST(GameHostNamesTest, ATooLongNameEndsBeforeTheCharacterThatDoesNotFit) {
    std::string const euro = "\xE2\x82\xAC";
    std::string fits;
    while (fits.size() + euro.size() <= k_max_player_name_bytes) fits += euro;
    ASSERT_LT(fits.size(), k_max_player_name_bytes) << "setup: the next one is across the limit";
    Rig rig;
    rig.host.setLocalIdentity(AgentIdentity{.name = fits + euro});
    rig.host.requestLocalSpectate();
    (void)rig.helloAs(fits + euro);
    expectWatching(rig, {fits, fits});
}

TEST(GameHostNamesTest, AnUnusableNameIsTheInvalidNameWithAndWithoutAnAgentId) {
    std::string const invalid{k_invalid_player_name};
    for (std::string const& unusable : k_unusable) {
        SCOPED_TRACE(::testing::PrintToString(unusable));
        Rig rig;
        (void)rig.helloAs(unusable);
        expectWatching(rig, {invalid});
        // One the host already knows by a good name.
        Peer& known = rig.player("ada", 2);
        expectNamedEverywhere(rig, known.agent_id, "ada");
        rig.identify(known, unusable);
        expectNamedEverywhere(rig, known.agent_id, invalid);
        rig.request(known, TeamRequestKind::k_spectate);
        expectWatching(rig, {invalid, invalid});
    }
}

TEST(GameHostNamesTest, AJoinerThatThenAnnouncesAnEmptyNameKeepsItsGoodOne) {
    Rig rig;
    Peer& p = rig.player("ada", 2);
    rig.identify(p, "");
    EXPECT_EQ(scoreNameOf(rig.host, p.agent_id), "ada");
    rig.request(p, TeamRequestKind::k_spectate);
    expectWatching(rig, {"ada"});
}

TEST(GameHostNamesTest, AnEgoWhoseNameIsEmptiedLeavesTheRosterAndKeepsItsGoodNameElsewhere) {
    Rig rig;
    rig.step();
    expectNamedEverywhere(rig, k_ego_agent_id, "hosty");
    rig.host.setLocalIdentity(AgentIdentity{.name = ""});
    rig.step();
    for (AgentIdentity const& entry : rig.host.roster()) EXPECT_NE(entry.agent_id, k_ego_agent_id);
    EXPECT_EQ(scoreNameOf(rig.host, k_ego_agent_id), "hosty");
    rig.host.requestLocalSpectate();
    expectWatching(rig, {"hosty"});
}

TEST(GameHostNamesTest, AnEgoThatNeverHadANameIsTheInvalidName) {
    LoopbackLink link;
    GameHost host(
        makeFlatMap(), WorldState{}, &link.server(),
        [](Loadout const& loadout, double x, double y) { return makeAgent(x, y, 0, loadout.suit); },
        256, 5);
    host.configureServerInfo("s", "flat", k_max_players_limit, /*local_player_is_playing=*/true);
    host.spectateLocal();
    EXPECT_EQ(host.spectators().names, (Names{std::string{k_invalid_player_name}}));
}

TEST(GameHostNamesTest, TheListAfterAnIdentityArrivesHasTheNameInPlaceOfConnecting) {
    Rig rig;
    Peer& seer = rig.helloAs("seer");
    Peer& late = rig.hello();
    EXPECT_TRUE(seer.lists().back() == listOf({"seer", std::string{k_connecting_name}}));
    rig.runPastCadence();
    std::size_t const mark = seer.got.size();
    late.link->send(encodePlayerInfo(AgentIdentity{.name = k_dirty_ada}));
    rig.run(3);
    std::vector<SpectatorList> const lists = seer.lists(mark);
    ASSERT_EQ(lists.size(), 1u);
    EXPECT_TRUE(lists[0] == listOf({"seer", "ada"}));
}

// The fullest server there is: the names stop at the cap, the total does not.
TEST(GameHostSpectatorsTest, MoreWatchersThanNamesKeepTheTrueTotalAndTheFirstNames) {
    Rig rig;
    rig.host.requestLocalSpectate();
    Names expected = {"hosty"};
    for (int i = 0; i + 1 < k_max_players_limit; ++i) {  // the host counts as a player
        std::string const name = "p" + std::to_string(i);
        Peer& peer = rig.peers.emplace_back(i == 0 ? rig.link.client() : rig.link.addClient());
        peer.link->send(encodeHello());
        peer.link->send(encodePlayerInfo(AgentIdentity{.name = name}));
        expected.push_back(name);
        // Below, at and above the cap.
        std::size_t const watching = expected.size();
        if (watching + 1 < k_max_listed_spectators || watching > k_max_listed_spectators + 1)
            continue;
        rig.step();
        SpectatorList const list = rig.host.spectators();
        EXPECT_EQ(list.total, watching);
        EXPECT_EQ(list.names.size(), std::min(watching, k_max_listed_spectators));
    }
    rig.run(3);
    ASSERT_EQ(rig.host.joinerCount() + 1, expected.size()) << "setup: a joiner was refused";
    SpectatorList const list = rig.host.spectators();
    EXPECT_EQ(list.total, expected.size());
    expected.resize(k_max_listed_spectators);
    EXPECT_EQ(list.names, expected);
    std::vector<SpectatorList> const got = rig.peers.front().lists();
    ASSERT_FALSE(got.empty());
    EXPECT_TRUE(got.back() == list) << "and so it arrives";
}

// --- sending -------------------------------------------------------------------------------------

std::vector<MessageType> convergentTypes(Peer const& peer, std::size_t from) {
    std::vector<MessageType> out;
    for (std::size_t i = from; i < peer.got.size(); ++i) {
        MessageType const type = messageType(peer.got[i]);
        if (type == MessageType::k_roster_batch || type == MessageType::k_spectators ||
            type == MessageType::k_spawn_markers_batch) {
            out.push_back(type);
        }
    }
    return out;
}

// Answered in the poll that takes the Hello, before any tick.
TEST(GameHostSpectatorsSendTest, AHelloIsAnsweredWithTheListBetweenRosterAndMarkers) {
    std::vector<MessageType> const answer = {MessageType::k_roster_batch, MessageType::k_spectators,
                                             MessageType::k_spawn_markers_batch};
    Rig rig;
    (void)rig.helloAs("ada");
    rig.runPastCadence();
    Peer& late = rig.peers.emplace_back(rig.link.addClient());
    std::uint32_t const nonce = late.stream.epoch();
    // First a new joiner's, then one that keeps its stream, then one that restarts it.
    for (std::uint32_t const said : {nonce, nonce, nonce + 1}) {
        SCOPED_TRACE(said);
        if (said != late.stream.epoch()) late.stream.reset(said);
        late.link->send(encodeHello(k_game_version, said));
        std::size_t const mark = late.got.size();
        rig.sendAll();
        rig.host.poll();
        rig.receiveAll();
        EXPECT_EQ(convergentTypes(late, mark), answer);
        std::vector<SpectatorList> const lists = late.lists(mark);
        ASSERT_EQ(lists.size(), 1u);
        EXPECT_TRUE(lists[0] == listOf({"ada", std::string{k_connecting_name}}));
        rig.run(static_cast<int>(k_hello_repeat_min_ticks) + 1);
    }
}

TEST(GameHostSpectatorsSendTest, EveryLiveJoinerGetsAChangedListOnTheNextTickAndOnce) {
    Rig rig;
    Peer& a = rig.player("ada", 2);
    Peer& b = rig.helloAs("bob");
    rig.runPastCadence();
    std::size_t mark_a = a.got.size();
    std::size_t mark_b = b.got.size();
    rig.run(20);
    EXPECT_TRUE(a.lists(mark_a).empty()) << "nothing changed";

    auto const expect_sent = [&](Names const& names) {
        mark_a = a.got.size();
        mark_b = b.got.size();
        rig.step();
        rig.run(10);
        for (auto const& [peer, mark] : {std::pair{&a, mark_a}, std::pair{&b, mark_b}}) {
            std::vector<SpectatorList> const lists = peer->lists(mark);
            ASSERT_EQ(lists.size(), 1u);
            EXPECT_TRUE(lists[0] == listOf(names));
        }
    };
    ASSERT_TRUE(rig.host.forceSpectate(a.agent_id));
    expect_sent({"ada", "bob"});
    rig.host.requestLocalSpectate();
    expect_sent({"hosty", "ada", "bob"});
    b.link->send(encodePlayerInfo(AgentIdentity{.name = "rob"}));
    expect_sent({"hosty", "ada", "rob"});
    ASSERT_TRUE(rig.host.requestLocalTeam(1));
    expect_sent({"ada", "rob"});
}

TEST(GameHostSpectatorsSendTest, AChangeGoesOutWithinTheTickThatFollowsIt) {
    Rig rig;
    Peer& a = rig.player("ada", 2);
    rig.runPastCadence();
    std::size_t const mark = a.got.size();
    ASSERT_TRUE(rig.host.forceSpectate(a.agent_id));
    rig.step();
    EXPECT_EQ(a.lists(mark).size(), 1u);
}

TEST(GameHostSpectatorsSendTest, AnUnchangedListComesOnceInEveryRebroadcastWindow) {
    for (bool const empty : {false, true}) {
        SCOPED_TRACE(empty ? "an empty list" : "a list with a name");
        Rig rig;
        Peer& p = empty ? rig.player("ada", 2) : rig.helloAs("ada");
        rig.run(37);  // an arbitrary window start
        SpectatorList const now = rig.host.spectators();
        ASSERT_EQ(now.names.empty(), empty) << "setup";
        for (int window = 0; window < 3; ++window) {
            std::size_t const mark = p.got.size();
            rig.run(k_cadence);
            std::vector<SpectatorList> const lists = p.lists(mark);
            ASSERT_EQ(lists.size(), 1u) << window;
            EXPECT_TRUE(lists[0] == now);
        }
    }
}

TEST(GameHostSpectatorsSendTest, TheRecordFeedGetsAChangedListWithoutAnyJoiner) {
    Rig rig;
    rig.runPastCadence();
    rig.host.setRecordFeed(true);
    auto const fed = [&] {
        std::vector<SpectatorList> out;
        for (Bytes const& dg : rig.host.takeRecordFeed()) {
            if (messageType(dg) == MessageType::k_spectators) out.push_back(decodeSpectators(dg));
        }
        return out;
    };
    EXPECT_TRUE(fed() == std::vector<SpectatorList>{SpectatorList{}}) << "the convergent group";
    rig.run(5);
    EXPECT_TRUE(fed().empty()) << "nothing changed";
    rig.host.requestLocalSpectate();
    rig.step();
    EXPECT_TRUE(fed() == std::vector<SpectatorList>{listOf({"hosty"})});
}

// The list is the host's own: what a peer says of it changes nothing.
TEST(GameHostSpectatorsSendTest, AListFromAPeerIsIgnored) {
    Rig rig;
    Peer& p = rig.helloAs("ada");
    p.link->send(encodeSpectators(listOf({"forged", "names"})));
    rig.run(3);
    expectWatching(rig, {"ada"});
    EXPECT_EQ(rig.host.joinerCount(), 1u);
    EXPECT_TRUE(p.lists().back() == listOf({"ada"}));
}

}  // namespace
}  // namespace unbound
