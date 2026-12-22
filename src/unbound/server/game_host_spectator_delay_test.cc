/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/chat_rate.hpp"
#include "src/unbound/world/map_catalog.hpp"
#include "unbound/common/game_version.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/poll_state.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/world.hpp"

// GameHost's delayed spectators over the loopback link: spectatorDelay, matchDelayed,
// spectatorDelayed, joinerDelayed, the refusal of a delayed spectator's commands and poll actions,
// and the /admin login of a joiner without an agent id.
namespace unbound {
namespace {

// One test-side joiner: its endpoint, its reliable sub-stream and the chat it has received.
struct Peer {
    Channel* link = nullptr;
    ReliableStream stream;
    std::int64_t now_ticks = 0;
    std::uint64_t agent_id = k_unspawned_agent_id;
    bool wants_body = true;  // answers an unspawned Welcome with a spawn request
    suit::SuitType suit = suit::SuitType::k_light;
    std::vector<ChatLine> chat;
    std::vector<MessageType> received;  // every decodable datagram's type, in arrival order
};

struct Rig {
    LoopbackLink link;
    GameHost host;

    explicit Rig(WorldState initial)
        : host(
              makeFlatMap(), std::move(initial), &link.server(),
              [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5) {}

    void receive(Peer& peer) {
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : peer.link->receive()) {
            try {
                peer.stream.unwrap(std::move(dg), &inner);
            } catch (std::exception const&) {
            }
        }
        for (std::vector<std::byte> const& dg : inner) {
            peer.received.push_back(messageType(dg));
            switch (messageType(dg)) {
                case MessageType::k_chat_line:
                    peer.chat.push_back(decodeChatLine(dg));
                    break;
                case MessageType::k_welcome: {
                    std::uint64_t const id = decodeWelcomeAgentId(dg);
                    if (id != k_unspawned_agent_id) {
                        peer.agent_id = id;
                    } else if (peer.wants_body) {
                        peer.link->send(
                            encodeSpawnRequest(SpawnRequestData{defaultLoadout(peer.suit), 0, 0}));
                    }
                    break;
                }
                default:
                    break;
            }
        }
    }

    void pump(std::vector<Peer*> const& peers, int ticks = 1) {
        for (int t = 0; t < ticks; ++t) {
            for (Peer* peer : peers) {
                for (std::vector<std::byte>& out : peer->stream.drainOutgoing(++peer->now_ticks)) {
                    peer->link->send(std::move(out));
                }
            }
            link.advance();
            host.poll();
            host.tick();
            link.advance();
            for (Peer* peer : peers) receive(*peer);
        }
    }

    void join(Peer& peer, std::vector<Peer*> const& everyone, std::string const& name,
              std::uint8_t team) {
        peer.link->send(encodeHello());
        if (team != 0) {  // 0: no team request (a ladder mode places the joiner itself)
            peer.stream.send(
                encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, team}));
        }
        for (int t = 0; t < 200 && peer.agent_id == k_unspawned_agent_id; ++t) pump(everyone);
        peer.wants_body = false;
        peer.link->send(
            encodePlayerInfo(AgentIdentity{.name = name, .body_color = {1, 2, 3, 255}}));
        pump(everyone, 6);
    }

    void say(Peer& peer, std::vector<Peer*> const& everyone, std::string const& text,
             ChatScope scope = ChatScope::k_all) {
        peer.stream.send(encodeChat(ChatMessage{scope, text}));
        pump(everyone, 6);
    }

    std::uint8_t teamOf(std::uint64_t id) const {
        for (CommandPlayer const& p : host.commandPlayers()) {
            if (p.agent_id == id) return p.team;
        }
        return 0;
    }
};

std::size_t serverLinesEqual(Peer const& peer, std::string_view text) {
    return static_cast<std::size_t>(
        std::count_if(peer.chat.begin(), peer.chat.end(), [&](ChatLine const& l) {
            return l.from_agent == k_server_chat_agent_id && l.text == text;
        }));
}

std::size_t serverLines(Peer const& peer) {
    return static_cast<std::size_t>(
        std::count_if(peer.chat.begin(), peer.chat.end(),
                      [](auto const& l) { return l.from_agent == k_server_chat_agent_id; }));
}

bool heardPrefix(Peer const& peer, std::string const& prefix) {
    return std::any_of(peer.chat.begin(), peer.chat.end(), [&](ChatLine const& l) {
        return l.from_agent == k_server_chat_agent_id && l.text.starts_with(prefix);
    });
}

WorldState egoWorld() {
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    return initial;
}

constexpr std::uint64_t k_bot_id = 777;
constexpr std::uint64_t k_unknown_id = 4242;
constexpr int k_delay_s = 60;
std::string const k_password = "pw";
std::string const k_refusal = std::string(k_delayed_spectator_command_line);

// A listen host ("hosty", playing) in live tdm with delay 60 and the admin password set: P plays
// on team 1, J joins on team 2 and is then moved to spectators. Three eligible humans, so a vote
// needs two yes.
struct DelayRig {
    Rig rig;
    Peer p{&rig.link.client()};
    Peer j{&rig.link.addClient()};
    std::vector<Peer*> peers{&p, &j};

    explicit DelayRig(int delay_s = k_delay_s, WorldState initial = egoWorld())
        : rig(std::move(initial)) {
        rig.host.configureServerInfo("s", "flat", 8, /*local_player_is_playing=*/true);
        rig.host.setLocalIdentity(AgentIdentity{.name = "hosty", .body_color = {10, 20, 30, 255}});
        ModeRules rules = rulesFor(ModeKind::k_tdm);
        rules.warmup_s = 0;
        rig.host.setModeRules(rules);
        rig.host.setMapCatalog(MapCatalog{.listed = {"cave", "drop"}, .all = {"cave", "drop"}});
        rig.host.setAdminPassword(k_password);
        rig.host.setSpectatorDelay(delay_s);
        rig.join(p, peers, "player", 1);
        rig.join(j, peers, "watcher", 2);
        for (int t = 0; t < 40 && rig.host.match().phase != MatchPhase::k_live; ++t) {
            rig.pump(peers);
        }
        if (!rig.host.forceSpectate(j.agent_id)) ADD_FAILURE() << "setup: forceSpectate refused";
        rig.pump(peers, 4);
        (void)rig.host.takeLocalChat();
        clearReceived();
    }

    void idle(int ticks) {
        while (ticks > 0) {
            for (Peer* peer : peers) peer->link->send(encodePing(peer->now_ticks));
            int const chunk = std::min(ticks, 100);
            rig.pump(peers, chunk);
            ticks -= chunk;
        }
    }

    // A joiner's next chat line only after its chat cooldown window has fully lapsed.
    void sayLater(Peer& peer, std::string const& text) {
        idle(static_cast<int>(2 * k_chat_base_cooldown_ns / k_physics_tick_ns) + 1);
        rig.say(peer, peers, text);
    }

    void act(Peer& peer, PollAction action, int ticks = 1) {
        peer.stream.send(encodePollAction(action));
        rig.pump(peers, ticks);
    }

    void clearReceived() {
        for (Peer* peer : peers) peer->chat.clear();
    }

    int yes() const { return rig.host.pollStateFor(p.agent_id).vote.value().yes; }
};

// --- spectatorDelay ----------------------------------------------------------------------------

TEST(GameHostSpectatorDelayTest, ZeroBeforeAnyCallThenTheStoredValue) {
    Rig rig(egoWorld());
    EXPECT_EQ(rig.host.spectatorDelay(), 0);
    rig.host.setSpectatorDelay(k_delay_s);
    EXPECT_EQ(rig.host.spectatorDelay(), k_delay_s);
}

// --- matchDelayed ------------------------------------------------------------------------------

TEST(GameHostMatchDelayedTest, WithoutADelayNoModeIsDelayed) {
    Rig rig(egoWorld());
    for (ModeKind const kind : k_all_mode_kinds) {
        rig.host.setModeRules(rulesFor(kind));
        EXPECT_FALSE(rig.host.matchDelayed()) << modeName(kind);
    }
}

// One host through every mode, so a mode change must change the answer at once.
TEST(GameHostMatchDelayedTest, WithADelayEveryModeButTheLadderModesIsDelayed) {
    Rig rig(egoWorld());
    rig.host.setSpectatorDelay(k_delay_s);
    for (ModeKind const kind : k_all_mode_kinds) {
        rig.host.setModeRules(rulesFor(kind));
        bool const ladder = kind == ModeKind::k_duel || kind == ModeKind::k_slice_wars;
        EXPECT_EQ(rig.host.matchDelayed(), !ladder) << modeName(kind);
    }
}

// --- spectatorDelayed --------------------------------------------------------------------------

TEST(GameHostSpectatorDelayedTest, AJoinerMovedToSpectatorsIsDelayed) {
    DelayRig d;
    ASSERT_EQ(d.rig.teamOf(d.j.agent_id), k_spectator_team);
    EXPECT_TRUE(d.rig.host.spectatorDelayed(d.j.agent_id));
    EXPECT_FALSE(d.rig.host.spectatorDelayed(d.p.agent_id)) << "a team player";
}

TEST(GameHostSpectatorDelayedTest, AnAdminLoginEndsTheDelay) {
    DelayRig d;
    d.rig.say(d.j, d.peers, "/admin " + k_password);
    ASSERT_TRUE(d.rig.host.isAdmin(d.j.agent_id));
    ASSERT_EQ(d.rig.teamOf(d.j.agent_id), k_spectator_team);
    EXPECT_FALSE(d.rig.host.spectatorDelayed(d.j.agent_id));
}

TEST(GameHostSpectatorDelayedTest, PickingATeamEndsTheDelay) {
    DelayRig d;
    d.j.stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 1}));
    d.rig.pump(d.peers, 6);
    ASSERT_EQ(d.rig.teamOf(d.j.agent_id), 1);
    EXPECT_FALSE(d.rig.host.spectatorDelayed(d.j.agent_id));
}

TEST(GameHostSpectatorDelayedTest, TheSpectatingEgoIsNeverDelayed) {
    DelayRig d;
    d.rig.host.spectateLocal();
    ASSERT_EQ(d.rig.host.localTeam(), k_spectator_team);
    EXPECT_FALSE(d.rig.host.spectatorDelayed(k_ego_agent_id));
}

TEST(GameHostSpectatorDelayedTest, ABotIsNeverDelayed) {
    WorldState initial = egoWorld();
    initial.agents.push_back(makeAgent(1500.0, 5000.0, k_bot_id, suit::SuitType::k_heavy));
    DelayRig d(k_delay_s, initial);
    EXPECT_FALSE(d.rig.host.spectatorDelayed(k_bot_id));
}

TEST(GameHostSpectatorDelayedTest, AnUnknownIdIsNotDelayed) {
    DelayRig d;
    EXPECT_FALSE(d.rig.host.spectatorDelayed(k_unknown_id));
}

TEST(GameHostSpectatorDelayedTest, DelayZeroDelaysNobody) {
    DelayRig d(0);
    ASSERT_EQ(d.rig.teamOf(d.j.agent_id), k_spectator_team);
    EXPECT_FALSE(d.rig.host.spectatorDelayed(d.j.agent_id));
}

TEST(GameHostSpectatorDelayedTest, AWaitingDuelEntrantIsNotDelayed) {
    Rig rig(egoWorld());
    Peer a{&rig.link.client()};
    Peer c{&rig.link.addClient()};
    std::vector<Peer*> peers{&a, &c};
    a.suit = c.suit = suit::SuitType::k_medium;
    ModeRules rules = rulesFor(ModeKind::k_duel);
    rules.warmup_s = 600;
    rig.host.setModeRules(rules);
    rig.host.setSpectatorDelay(k_delay_s);
    rig.join(a, peers, "alpha", 2);
    rig.join(c, peers, "charlie", 2);
    ASSERT_NE(a.agent_id, k_unspawned_agent_id);
    rig.pump(peers, 4);
    ASSERT_NE(c.agent_id, k_unspawned_agent_id);
    ASSERT_EQ(rig.teamOf(c.agent_id), k_spectator_team) << "setup: the third human waits";
    EXPECT_FALSE(rig.host.spectatorDelayed(c.agent_id));
}

// --- joinerDelayed -----------------------------------------------------------------------------

// A host with the admin password set, and W: a joiner that has said Hello and has no agent id.
// addBystander() adds P, spawned on team 1.
struct IdlessRig {
    Rig rig{egoWorld()};
    Peer w{.link = &rig.link.client(), .wants_body = false};
    Peer p{.link = &rig.link.addClient()};
    std::vector<Peer*> peers{&w};

    explicit IdlessRig(ModeKind kind = ModeKind::k_tdm, int delay_s = k_delay_s) {
        rig.host.configureServerInfo("s", "flat", 8, /*local_player_is_playing=*/true);
        rig.host.setModeRules(rulesFor(kind));
        rig.host.setAdminPassword(k_password);
        rig.host.setSpectatorDelay(delay_s);
        w.link->send(encodeHello());
        rig.pump(peers, 6);
        EXPECT_EQ(rig.host.joinerCount(), 1u) << "setup: W was not admitted";
        EXPECT_TRUE(rig.host.clientIds().empty()) << "setup: W has an agent id";
    }

    PeerId peer() const { return rig.link.peerOf(0); }
    bool delayed() const { return rig.host.joinerDelayed(peer()); }

    void addBystander() {
        peers.push_back(&p);
        rig.join(p, peers, "player", 1);
        ASSERT_NE(p.agent_id, k_unspawned_agent_id) << "setup: P never spawned";
        (void)rig.host.takeLocalChat();
        p.chat.clear();
        w.chat.clear();
    }

    void request(TeamRequestKind kind, std::uint8_t team = 0,
                 PlayerRole role = PlayerRole::k_flex) {
        w.stream.send(encodeTeamRequest(TeamRequestData{kind, team, role}));
        rig.pump(peers, 6);
    }

    void pick(std::uint8_t team, PlayerRole role = PlayerRole::k_flex) {
        request(TeamRequestKind::k_join_team, team, role);
    }

    // One spawn request of `from`, with time for its answer.
    void requestSpawn(Peer& from) {
        from.link->send(encodeSpawnRequest(SpawnRequestData{defaultLoadout(from.suit), 0, 0}));
        rig.pump(peers, 6);
    }

    // Lets P say Hello, ask for an automatic team without an agent id, and spawn; returns its team.
    std::uint8_t autoTeamOfSecondJoiner() {
        p.wants_body = false;
        peers.push_back(&p);
        p.link->send(encodeHello());
        rig.pump(peers, 6);
        p.stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_auto_team, 0}));
        rig.pump(peers, 6);
        requestSpawn(p);
        EXPECT_NE(p.agent_id, k_unspawned_agent_id) << "setup: P never spawned";
        return rig.teamOf(p.agent_id);
    }

    void say(std::string const& text) { rig.say(w, peers, text); }

    // W picks team 1 and spawns, which gives it its agent id.
    void spawn() {
        request(TeamRequestKind::k_join_team, 1);
        w.link->send(encodeSpawnRequest(SpawnRequestData{defaultLoadout(w.suit), 0, 0}));
        for (int t = 0; t < 200 && w.agent_id == k_unspawned_agent_id; ++t) rig.pump(peers);
        ASSERT_NE(w.agent_id, k_unspawned_agent_id) << "setup: W never spawned";
    }

    // A later Hello of W; another nonce than the first one's (0) restarts its stream.
    void helloAgain(std::uint32_t nonce) {
        rig.pump(peers, static_cast<int>(k_hello_repeat_min_ticks) + 1);
        if (nonce != 0) w.stream.reset(nonce);
        w.link->send(encodeHello(k_game_version, nonce));
        rig.pump(peers, 6);
    }

    // Neither P nor the host's own overlay got any line since addBystander().
    void expectNobodyElseHeard() {
        EXPECT_TRUE(p.chat.empty()) << p.chat.front().text;
        std::vector<ChatLine> const local = rig.host.takeLocalChat();
        EXPECT_TRUE(local.empty()) << local.front().text;
    }
};

// What a mode command does to the host: new rules, a rebuilt world, then the team reset.
void changeModeTo(IdlessRig& d, ModeKind kind) {
    d.rig.host.setModeRules(rulesFor(kind));
    d.rig.host.changeMap("flat", makeFlatMap(), WorldState{});
    d.rig.host.resetTeamsForNewMode();
}

TEST(GameHostJoinerDelayedTest, AnIdlessJoinerIsDelayedBeforeAnyPickAndWhileSpectating) {
    for (ModeKind const kind : {ModeKind::k_tdm, ModeKind::k_ctf}) {
        SCOPED_TRACE(modeName(kind));
        IdlessRig d(kind);
        EXPECT_TRUE(d.delayed()) << "after its Hello";
        d.request(TeamRequestKind::k_spectate);
        EXPECT_TRUE(d.delayed()) << "after it chose to spectate";
    }
}

TEST(GameHostJoinerDelayedTest, AnIdlessJoinersTeamPickEndsTheDelayAndSpectatingBringsItBack) {
    for (TeamRequestKind const pick :
         {TeamRequestKind::k_join_team, TeamRequestKind::k_auto_team}) {
        SCOPED_TRACE(static_cast<int>(pick));
        IdlessRig d;
        d.request(pick, pick == TeamRequestKind::k_join_team ? 1 : 0);
        ASSERT_TRUE(d.rig.host.clientIds().empty()) << "a pick alone gives no id";
        EXPECT_FALSE(d.delayed());
        d.request(TeamRequestKind::k_spectate);
        EXPECT_TRUE(d.delayed());
    }
}

TEST(GameHostJoinerDelayedTest, NoIdlessJoinerIsDelayedInALadderMode) {
    for (ModeKind const kind : {ModeKind::k_duel, ModeKind::k_slice_wars}) {
        SCOPED_TRACE(modeName(kind));
        IdlessRig d(kind);
        EXPECT_FALSE(d.delayed()) << "after its Hello";
        d.request(TeamRequestKind::k_spectate);
        EXPECT_FALSE(d.delayed()) << "after it chose to spectate";
    }
}

TEST(GameHostJoinerDelayedTest, DelayZeroDelaysNoIdlessJoiner) {
    IdlessRig d(ModeKind::k_tdm, 0);
    EXPECT_FALSE(d.delayed());
    d.request(TeamRequestKind::k_spectate);
    EXPECT_FALSE(d.delayed());
}

TEST(GameHostJoinerDelayedTest, APeerWithoutAJoinerIsNotDelayed) {
    IdlessRig d;
    ASSERT_TRUE(d.delayed());
    EXPECT_FALSE(d.rig.host.joinerDelayed(d.rig.link.peerOf(1))) << "a peer that never said Hello";
    EXPECT_FALSE(d.rig.host.joinerDelayed(PeerId::k_none));
}

TEST(GameHostJoinerDelayedTest, WithAnIdItAnswersAsSpectatorDelayed) {
    DelayRig d;
    PeerId const player = d.rig.link.peerOf(0);
    PeerId const watcher = d.rig.link.peerOf(1);
    EXPECT_FALSE(d.rig.host.joinerDelayed(player));
    EXPECT_TRUE(d.rig.host.joinerDelayed(watcher));
    ASSERT_TRUE(d.rig.host.forceTeam(d.j.agent_id, 1));
    EXPECT_FALSE(d.rig.host.joinerDelayed(watcher));
    EXPECT_FALSE(d.rig.host.spectatorDelayed(d.j.agent_id));
}

TEST(GameHostJoinerDelayedTest, AModeChangeThatDropsThePendingTeamDelaysAgain) {
    IdlessRig d(ModeKind::k_ctf);
    d.request(TeamRequestKind::k_join_team, 2);
    ASSERT_FALSE(d.delayed());
    changeModeTo(d, ModeKind::k_tdm);
    EXPECT_FALSE(d.delayed()) << "tdm keeps the pending team";
    changeModeTo(d, ModeKind::k_ffa);
    EXPECT_TRUE(d.delayed()) << "ffa drops it";
}

// --- picks of a team the mode has not got, without an agent id ----------------------------------

std::size_t countOf(Peer const& peer, MessageType type) {
    return static_cast<std::size_t>(std::count(peer.received.begin(), peer.received.end(), type));
}

TEST(GameHostIdlessPickTest, ATeamTheModeHasNotGotLeavesTheJoinerDelayedAndIsNotAnswered) {
    ASSERT_EQ(rulesFor(ModeKind::k_tdm).team_count, 2) << "test setup";
    for (std::uint8_t const team : {0, 3, 4}) {
        SCOPED_TRACE(static_cast<int>(team));
        IdlessRig d;
        d.w.received.clear();
        d.pick(team);
        EXPECT_TRUE(d.delayed());
        for (MessageType const type : {MessageType::k_chat_line, MessageType::k_team_assigned,
                                       MessageType::k_welcome, MessageType::k_respawn_refused}) {
            EXPECT_EQ(countOf(d.w, type), 0u) << "message type " << static_cast<int>(type);
        }
    }
}

TEST(GameHostIdlessPickTest, ASpawnRequestAfterARefusedPickIsAnsweredAsOneWithoutAPick) {
    for (std::uint8_t const team : {0, 3, 4}) {
        SCOPED_TRACE(static_cast<int>(team));
        IdlessRig d;
        d.pick(team);
        d.w.received.clear();
        d.requestSpawn(d.w);
        EXPECT_EQ(serverLinesEqual(d.w, k_pick_team_first_line), 1u);
        EXPECT_EQ(countOf(d.w, MessageType::k_welcome), 1u);
        EXPECT_EQ(d.w.agent_id, k_unspawned_agent_id);
        EXPECT_TRUE(d.rig.host.clientIds().empty());
        EXPECT_TRUE(d.rig.host.spawnMarkers().empty());
        EXPECT_TRUE(d.delayed());
    }
}

TEST(GameHostIdlessPickTest, AValidPickSurvivesALaterRefusedOne) {
    for (std::uint8_t const team : {0, 3, 4}) {
        SCOPED_TRACE(static_cast<int>(team));
        IdlessRig d;
        d.pick(2);
        d.pick(team);
        EXPECT_FALSE(d.delayed());
        d.requestSpawn(d.w);
        ASSERT_NE(d.w.agent_id, k_unspawned_agent_id);
        EXPECT_EQ(d.rig.teamOf(d.w.agent_id), 2);
    }
}

TEST(GameHostIdlessPickTest, ARefusedPickAfterSpectatingKeepsTheJoinerSpectating) {
    IdlessRig d;
    d.pick(1);
    d.request(TeamRequestKind::k_spectate);
    d.pick(3);
    EXPECT_TRUE(d.delayed());
}

TEST(GameHostIdlessPickTest, ARefusedPickLeavesTheRoleOfTheValidOne) {
    ASSERT_TRUE(modeHasRoles(ModeKind::k_ctf)) << "test setup";
    ASSERT_EQ(rulesFor(ModeKind::k_ctf).team_count, 2) << "test setup";
    IdlessRig d(ModeKind::k_ctf);
    d.pick(1, PlayerRole::k_defense);
    d.pick(3, PlayerRole::k_capper);
    d.requestSpawn(d.w);
    ASSERT_NE(d.w.agent_id, k_unspawned_agent_id);
    std::vector<ScoreEntryData> const rows = d.rig.host.scores();
    auto const row = std::find_if(rows.begin(), rows.end(), [&](ScoreEntryData const& r) {
        return r.agent_id == d.w.agent_id;
    });
    ASSERT_NE(row, rows.end());
    EXPECT_EQ(row->team_id, 1);
    EXPECT_EQ(row->role, PlayerRole::k_defense);
}

TEST(GameHostIdlessPickTest, InATeamlessModeTeamZeroCountsAndTeamOneDoesNot) {
    ASSERT_EQ(rulesFor(ModeKind::k_ffa).team_count, 0) << "test setup";
    for (std::uint8_t const team : {0, 1}) {
        SCOPED_TRACE(static_cast<int>(team));
        IdlessRig d(ModeKind::k_ffa);
        ASSERT_TRUE(d.delayed()) << "before any pick";
        d.pick(team);
        EXPECT_EQ(d.delayed(), team != 0);
        d.requestSpawn(d.w);
        ASSERT_NE(d.w.agent_id, k_unspawned_agent_id) << "a teamless mode needs no pick";
        EXPECT_EQ(d.rig.teamOf(d.w.agent_id), k_merc_team);
    }
}

// Slice wars runs the duel's ladder with two teams: a team it has not got is no pick there either.
TEST(GameHostIdlessPickTest, InSliceWarsATeamItHasNotGotIsNeitherAnsweredNorCountedAsAPick) {
    ASSERT_EQ(rulesFor(ModeKind::k_slice_wars).team_count, 2) << "test setup";
    for (std::uint8_t const team : {0, 3, 4}) {
        SCOPED_TRACE(static_cast<int>(team));
        IdlessRig d(ModeKind::k_slice_wars);
        std::vector<std::uint64_t> const queue = d.rig.host.match().queue;
        d.w.received.clear();
        d.pick(team);
        EXPECT_FALSE(d.delayed());
        for (MessageType const type : {MessageType::k_chat_line, MessageType::k_team_assigned,
                                       MessageType::k_welcome, MessageType::k_respawn_refused}) {
            EXPECT_EQ(countOf(d.w, type), 0u) << "message type " << static_cast<int>(type);
        }
        d.requestSpawn(d.w);
        EXPECT_EQ(serverLinesEqual(d.w, k_pick_team_first_line), 1u);
        EXPECT_EQ(d.w.agent_id, k_unspawned_agent_id);
        EXPECT_TRUE(d.rig.host.clientIds().empty());
        EXPECT_TRUE(d.rig.host.spawnMarkers().empty());
        EXPECT_EQ(d.rig.host.match().queue, queue) << "no ladder entry";
    }
}

TEST(GameHostIdlessPickTest, InSliceWarsAValidPickSurvivesALaterRefusedOne) {
    for (std::uint8_t const team : {0, 3, 4}) {
        SCOPED_TRACE(static_cast<int>(team));
        IdlessRig d(ModeKind::k_slice_wars);
        d.pick(2);
        d.pick(team);
        d.requestSpawn(d.w);
        EXPECT_EQ(serverLinesEqual(d.w, k_pick_team_first_line), 0u);
        ASSERT_NE(d.w.agent_id, k_unspawned_agent_id);
        EXPECT_EQ(d.rig.host.match().queue.back(), d.w.agent_id) << "it enters the ladder";
    }
}

TEST(GameHostIdlessPickTest, ARefusedPickDoesNotChangeAnotherJoinersAutoTeam) {
    IdlessRig silent;
    std::uint8_t const expected = silent.autoTeamOfSecondJoiner();
    for (std::uint8_t const team : {0, 3, 4}) {
        SCOPED_TRACE(static_cast<int>(team));
        IdlessRig d;
        d.pick(team);
        EXPECT_EQ(d.autoTeamOfSecondJoiner(), expected);
    }
}

TEST(GameHostIdlessPickTest, AnAutoTeamStillAvoidsTheValidPickARefusedOneFollowed) {
    for (std::uint8_t const valid : {1, 2}) {
        SCOPED_TRACE(static_cast<int>(valid));
        IdlessRig d;
        d.pick(valid);
        d.pick(3);
        EXPECT_EQ(d.autoTeamOfSecondJoiner(), 3 - valid) << "the emptier of the two teams";
    }
}

// --- /admin without an agent id -----------------------------------------------------------------

TEST(GameHostIdlessAdminTest, TheRightPasswordEndsTheDelayAndOnlyTheJoinerIsTold) {
    IdlessRig d;
    ASSERT_NO_FATAL_FAILURE(d.addBystander());
    ASSERT_TRUE(d.delayed());
    d.say("/admin " + k_password);
    EXPECT_FALSE(d.delayed());
    EXPECT_EQ(serverLinesEqual(d.w, "you are admin"), 1u);
    EXPECT_EQ(d.w.chat.size(), 1u);
    d.expectNobodyElseHeard();
}

TEST(GameHostIdlessAdminTest, AWrongPasswordIsAnsweredPrivatelyAndKeepsTheDelay) {
    IdlessRig d;
    ASSERT_NO_FATAL_FAILURE(d.addBystander());
    d.say("/admin nope");
    EXPECT_TRUE(d.delayed());
    EXPECT_EQ(serverLinesEqual(d.w, "wrong admin password"), 1u);
    EXPECT_EQ(d.w.chat.size(), 1u);
    d.expectNobodyElseHeard();
}

TEST(GameHostIdlessAdminTest, WithoutAPasswordTheLoginIsOff) {
    IdlessRig d;
    d.rig.host.setAdminPassword("");
    d.say("/admin " + k_password);
    EXPECT_TRUE(d.delayed());
    EXPECT_EQ(serverLinesEqual(d.w, "admin login is off"), 1u);
}

TEST(GameHostIdlessAdminTest, AttemptsPastTheLimitAreRefusedAndStayCountedAfterTheSpawn) {
    IdlessRig d;
    for (std::size_t i = 0; i < k_admin_login_attempts; ++i) d.say("/admin x");
    EXPECT_EQ(serverLinesEqual(d.w, "wrong admin password"), k_admin_login_attempts);
    EXPECT_FALSE(heardPrefix(d.w, "too many admin attempts, wait "));
    d.say("/admin " + k_password);
    EXPECT_TRUE(heardPrefix(d.w, "too many admin attempts, wait "));
    EXPECT_TRUE(d.delayed());

    // The attempts belong to the joiner's slot, so its first agent id brings no new ones.
    ASSERT_NO_FATAL_FAILURE(d.spawn());
    d.say("/admin " + k_password);
    EXPECT_FALSE(d.rig.host.isAdmin(d.w.agent_id));
}

TEST(GameHostIdlessAdminTest, ALineWithoutArgumentsGetsTheUsageAndIsNoAttempt) {
    IdlessRig d;
    for (std::size_t i = 0; i <= k_admin_login_attempts; ++i) d.say("/admin");
    EXPECT_EQ(serverLinesEqual(d.w, "usage: /admin <password>"), k_admin_login_attempts + 1);
    d.say("/admin " + k_password);
    EXPECT_FALSE(d.delayed());
}

TEST(GameHostIdlessAdminTest, AnAdminsRepeatedLoginStillCountsAsAnAttempt) {
    IdlessRig d;
    d.say("/admin " + k_password);
    ASSERT_FALSE(d.delayed());
    for (std::size_t i = 1; i < k_admin_login_attempts; ++i) d.say("/admin " + k_password);
    EXPECT_EQ(serverLinesEqual(d.w, "you are already admin"), k_admin_login_attempts - 1);
    EXPECT_FALSE(heardPrefix(d.w, "too many admin attempts, wait "));
    d.say("/admin " + k_password);
    EXPECT_TRUE(heardPrefix(d.w, "too many admin attempts, wait "));
    EXPECT_FALSE(d.delayed()) << "a refused attempt takes nothing away";
}

TEST(GameHostIdlessAdminTest, EveryOtherLineReachesNobody) {
    IdlessRig d;
    ASSERT_NO_FATAL_FAILURE(d.addBystander());
    // Before the login and as admin: without an id it cannot command either way.
    for (bool const admin : {false, true}) {
        SCOPED_TRACE(admin ? "admin" : "not admin");
        if (admin) {
            d.say("/admin " + k_password);
            ASSERT_FALSE(d.delayed());
            d.w.chat.clear();
        }
        for (char const* line :
             {"hello", "admin pw", "/list players", "/help", "/vote restart", "/force restart"}) {
            SCOPED_TRACE(line);
            d.say(line);
            EXPECT_TRUE(d.w.chat.empty()) << d.w.chat.front().text;
            d.expectNobodyElseHeard();
            EXPECT_FALSE(d.rig.host.voteRunning());
            EXPECT_TRUE(d.rig.host.takePendingCommands().empty());
        }
    }
}

TEST(GameHostIdlessAdminTest, AdminIsKeptWithTheIdOfTheFirstSpawn) {
    IdlessRig d;
    d.say("/admin " + k_password);
    ASSERT_NO_FATAL_FAILURE(d.spawn());
    EXPECT_TRUE(d.rig.host.isAdmin(d.w.agent_id));
    EXPECT_FALSE(d.delayed());
    ASSERT_TRUE(d.rig.host.forceSpectate(d.w.agent_id));
    EXPECT_FALSE(d.delayed()) << "an admin watches live with an id too";
    EXPECT_FALSE(d.rig.host.spectatorDelayed(d.w.agent_id));
}

TEST(GameHostIdlessAdminTest, OnlyAHelloWithANewNonceEndsAdminAndDelaysAgain) {
    IdlessRig d;
    d.say("/admin " + k_password);
    ASSERT_FALSE(d.delayed());
    d.helloAgain(0);
    EXPECT_FALSE(d.delayed()) << "the same nonce keeps the admin hold";
    d.helloAgain(1);
    EXPECT_EQ(d.rig.host.joinerCount(), 1u);
    EXPECT_TRUE(d.delayed());
}

// --- refusal of commands ------------------------------------------------------------------------

TEST(GameHostDelayedCommandTest, AVoteCallIsRefusedWithOnePrivateLine) {
    DelayRig d;
    d.rig.say(d.j, d.peers, "/vote restart");
    EXPECT_FALSE(d.rig.host.voteRunning());
    EXPECT_EQ(serverLinesEqual(d.j, k_refusal), 1u);
    EXPECT_EQ(serverLines(d.j), 1u);
    EXPECT_TRUE(d.p.chat.empty()) << "a line reached the player";
}

TEST(GameHostDelayedCommandTest, AChatBallotIsRefusedAndNotCounted) {
    DelayRig d;
    d.rig.say(d.p, d.peers, "/vote restart");
    ASSERT_TRUE(d.rig.host.voteRunning());
    int const before = d.yes();
    d.clearReceived();
    d.sayLater(d.j, "/y");
    ASSERT_TRUE(d.rig.host.voteRunning());
    EXPECT_EQ(d.yes(), before);
    EXPECT_EQ(serverLinesEqual(d.j, k_refusal), 1u);
}

TEST(GameHostDelayedCommandTest, AListIsRefusedWithoutAListing) {
    DelayRig d;
    d.rig.say(d.j, d.peers, "/list players");
    EXPECT_EQ(serverLinesEqual(d.j, k_refusal), 1u);
    EXPECT_EQ(serverLines(d.j), 1u) << "something besides the refusal came back";
}

TEST(GameHostDelayedCommandTest, ARightAdminLoginRunsAndThenCommandsRun) {
    DelayRig d;
    d.rig.say(d.j, d.peers, "/admin " + k_password);
    EXPECT_TRUE(d.rig.host.isAdmin(d.j.agent_id));
    EXPECT_EQ(serverLinesEqual(d.j, k_refusal), 0u);
    d.sayLater(d.j, "/vote restart");
    EXPECT_TRUE(d.rig.host.voteRunning());
    EXPECT_EQ(serverLinesEqual(d.j, k_refusal), 0u);
}

TEST(GameHostDelayedCommandTest, AWrongAdminLoginGetsTheUsualReplyAndCountsAgainstTheLimit) {
    DelayRig d;
    for (std::size_t i = 0; i < k_admin_login_attempts; ++i) d.rig.say(d.j, d.peers, "/admin x");
    EXPECT_EQ(serverLinesEqual(d.j, "wrong admin password"), k_admin_login_attempts);
    EXPECT_EQ(serverLinesEqual(d.j, k_refusal), 0u);
    d.rig.say(d.j, d.peers, "/admin " + k_password);
    EXPECT_FALSE(d.rig.host.isAdmin(d.j.agent_id));
    EXPECT_TRUE(heardPrefix(d.j, "too many admin attempts, wait "));
}

TEST(GameHostDelayedCommandTest, APlainLineIsRoutedAsUsual) {
    DelayRig d;
    d.rig.say(d.j, d.peers, "hello");
    EXPECT_TRUE(std::any_of(d.p.chat.begin(), d.p.chat.end(), [&](ChatLine const& l) {
        return l.from_agent == d.j.agent_id && l.text == "hello";
    }));
    EXPECT_EQ(serverLinesEqual(d.j, k_refusal), 0u);
}

TEST(GameHostDelayedCommandTest, AMutedPlainLineGetsTheMuteLineFirst) {
    DelayRig d;
    ASSERT_TRUE(d.rig.host.setMuted(d.j.agent_id, true));
    d.rig.pump(d.peers, 2);
    d.clearReceived();
    d.rig.say(d.j, d.peers, "hello");
    EXPECT_EQ(serverLinesEqual(d.j, "you are muted"), 1u);
    EXPECT_EQ(serverLinesEqual(d.j, k_refusal), 0u);
}

TEST(GameHostDelayedCommandTest, TheSpectatingEgoCanCallAVote) {
    DelayRig d;
    d.rig.host.spectateLocal();
    ASSERT_EQ(d.rig.host.localTeam(), k_spectator_team);
    d.rig.host.postLocalChat(ChatScope::k_all, "/vote restart");
    EXPECT_TRUE(d.rig.host.voteRunning());
}

// --- refusal of poll actions --------------------------------------------------------------------

TEST(GameHostDelayedPollActionTest, IsDroppedSilentlyAndSpendsNoInterval) {
    int const interval_ticks = static_cast<int>(
        (k_poll_action_min_interval_ns + k_physics_tick_ns - 1) / k_physics_tick_ns);
    if (interval_ticks < 8) GTEST_SKIP() << "the interval is too short to act inside it";
    DelayRig d;
    d.rig.say(d.p, d.peers, "/vote restart");
    ASSERT_TRUE(d.rig.host.voteRunning());
    int const before = d.yes();
    d.clearReceived();

    d.act(d.j, PollAction::k_vote_yes, 2);
    ASSERT_TRUE(d.rig.host.voteRunning());
    EXPECT_EQ(d.yes(), before);
    EXPECT_EQ(serverLines(d.j), 0u);

    // No longer delayed, inside the interval of the dropped action: the next one runs.
    ASSERT_TRUE(d.rig.host.forceTeam(d.j.agent_id, 1));
    ASSERT_FALSE(d.rig.host.spectatorDelayed(d.j.agent_id));
    d.act(d.j, PollAction::k_vote_yes, 2);
    EXPECT_FALSE(d.rig.host.voteRunning()) << "the accepted action was held back";
}

// --- smoke -------------------------------------------------------------------------------------

// Delay 60, two joiners: the player calls a restart vote, the spectator's /y is refused, it logs
// in as admin, and its next /y is counted and passes the vote.
TEST(GameHostDelayedCommandTest, SmokeASpectatorVotesOnlyAfterAnAdminLogin) {
    DelayRig d;
    d.rig.say(d.p, d.peers, "/vote restart");
    ASSERT_TRUE(d.rig.host.voteRunning());
    d.sayLater(d.j, "/y");
    EXPECT_EQ(serverLinesEqual(d.j, k_refusal), 1u);
    ASSERT_TRUE(d.rig.host.voteRunning());

    d.sayLater(d.j, "/admin " + k_password);
    ASSERT_TRUE(d.rig.host.isAdmin(d.j.agent_id));
    ASSERT_TRUE(d.rig.host.voteRunning());
    d.sayLater(d.j, "/y");
    EXPECT_FALSE(d.rig.host.voteRunning()) << "the admin's yes was not counted";
    EXPECT_EQ(serverLinesEqual(d.j, k_refusal), 1u);
}

// Delay 60: a joiner says Hello, chooses to spectate, watches delayed, logs in without ever having
// had a body, and watches live.
TEST(GameHostIdlessAdminTest, SmokeAWatcherWithoutAnIdLogsInAndWatchesLive) {
    IdlessRig d;
    d.request(TeamRequestKind::k_spectate);
    ASSERT_TRUE(d.delayed());
    d.say("/admin " + k_password);
    EXPECT_EQ(serverLinesEqual(d.w, "you are admin"), 1u);
    EXPECT_FALSE(d.delayed());
    EXPECT_TRUE(d.rig.host.clientIds().empty()) << "the login gave it an agent id";
}

// Delay 60, tdm: a joiner says Hello, asks for a team tdm has not got and stays delayed, then picks
// team 1, watches live, and spawns there.
TEST(GameHostIdlessPickTest, SmokeARefusedPickThenAValidOneThenASpawn) {
    IdlessRig d;
    ASSERT_TRUE(d.delayed());
    d.pick(3);
    EXPECT_TRUE(d.delayed());
    d.pick(1);
    EXPECT_FALSE(d.delayed());
    d.requestSpawn(d.w);
    ASSERT_NE(d.w.agent_id, k_unspawned_agent_id);
    EXPECT_EQ(d.rig.teamOf(d.w.agent_id), 1);
    EXPECT_FALSE(d.delayed());
}

}  // namespace
}  // namespace unbound
