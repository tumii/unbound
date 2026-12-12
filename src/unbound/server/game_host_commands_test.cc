/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/rules/match.hpp"
#include "src/unbound/server/bot_roster.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/server/server_command.hpp"
#include "src/unbound/server/vote.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/chat_rate.hpp"
#include "src/unbound/world/map_catalog.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/bot_limit.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/world.hpp"

// GameHost's command entry points over the loopback link -- the pending
// command queue a joiner's chat fills, and kickAgent / forceTeam / forceSpectate / addBot /
// resetTeamsForNewMode / commandPlayers as the session thread calls them between ticks.
namespace unbound {
namespace {

constexpr std::int64_t k_second_ns = 1'000'000'000;

/// \brief Ticks `host` through a held map switch, so a queued ChangeMapCommand is released.
void runOutMapSwitchHold(GameHost& host) {
    for (std::int64_t t = 0; t < k_map_switch_hold_s * k_second_ns / k_physics_tick_ns; ++t) {
        host.tick();
    }
}

// One test-side joiner: its endpoint, its reliable sub-stream and what it has heard.
struct Peer {
    Channel* link = nullptr;
    ReliableStream stream;
    std::int64_t now_ticks = 0;
    std::uint64_t agent_id = k_unspawned_agent_id;
    bool wants_body = true;  // answers an unspawned Welcome with a spawn request
    std::vector<ChatLine> chat;
    std::vector<TeamAssignedData> assigned;
    std::vector<JoinRefusalReason> refusals;
    std::vector<std::uint32_t> welcome_generations;
    std::vector<VoiceDelivery> voice;
};

struct Rig {
    LoopbackLink link;
    GameHost host;
    std::vector<MatchEventData> match_events;  // every tick's, accumulated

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
            switch (messageType(dg)) {
                case MessageType::k_chat_line:
                    peer.chat.push_back(decodeChatLine(dg));
                    break;
                case MessageType::k_team_assigned:
                    peer.assigned.push_back(decodeTeamAssigned(dg));
                    break;
                case MessageType::k_join_refused:
                    peer.refusals.push_back(decodeJoinRefused(dg));
                    break;
                case MessageType::k_voice_line:
                    peer.voice.push_back(decodeVoiceLine(dg));
                    break;
                case MessageType::k_welcome: {
                    peer.welcome_generations.push_back(decodeWelcomeMapGeneration(dg));
                    std::uint64_t const id = decodeWelcomeAgentId(dg);
                    if (id != k_unspawned_agent_id) {
                        peer.agent_id = id;
                    } else if (peer.wants_body) {
                        peer.link->send(encodeSpawnRequest(
                            SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
                    }
                    break;
                }
                default:
                    break;
            }
        }
    }

    // One host tick with every peer's outgoing drained first and its incoming read after.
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
            match_events.insert(match_events.end(), host.matchEvents().begin(),
                                host.matchEvents().end());
            link.advance();
            for (Peer* peer : peers) receive(*peer);
        }
    }

    // Hello (and the team pick, when given) -> spawned Welcome, optionally named.
    void join(Peer& peer, std::vector<Peer*> const& everyone, std::string const& name = "",
              std::optional<std::uint8_t> team = std::nullopt, std::uint32_t nonce = 0) {
        peer.link->send(encodeHello(k_game_version, nonce));
        if (team) {
            peer.stream.send(
                encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, *team}));
        }
        for (int t = 0; t < 200 && peer.agent_id == k_unspawned_agent_id; ++t) pump(everyone);
        peer.wants_body = false;
        if (!name.empty())
            peer.link->send(
                encodePlayerInfo(AgentIdentity{.name = name, .body_color = {1, 2, 3, 255}}));
        pump(everyone, 6);
    }

    void say(Peer& peer, std::vector<Peer*> const& everyone, std::string const& text) {
        peer.stream.send(encodeChat(ChatMessage{ChatScope::k_all, text}));
        pump(everyone, 6);
    }

    std::optional<CommandPlayer> player(std::uint64_t id) const {
        for (CommandPlayer const& p : host.commandPlayers()) {
            if (p.agent_id == id) return p;
        }
        return std::nullopt;
    }
};

bool heard(Peer const& peer, std::string const& text) {
    return std::any_of(peer.chat.begin(), peer.chat.end(), [&](ChatLine const& l) {
        return l.from_agent == k_server_chat_agent_id && l.text == text;
    });
}

std::size_t countLeft(std::vector<MatchEventData> const& events, std::uint64_t id) {
    return static_cast<std::size_t>(std::count_if(events.begin(), events.end(), [&](auto const& e) {
        return e.kind == MatchEventKind::k_player_left && e.subject_agent == id;
    }));
}

WorldState egoWorld() {
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    return initial;
}

constexpr std::uint64_t k_bot_id = 777;

WorldState egoAndBotWorld() {
    WorldState initial = egoWorld();
    initial.agents.push_back(makeAgent(1500.0, 5000.0, k_bot_id, suit::SuitType::k_heavy));
    return initial;
}

TEST(GameHostCommandsTest, AJoinersCommandIsQueuedOnceWithItsSender) {
    Rig rig(egoWorld());
    Peer a{&rig.link.client()};
    rig.join(a, {&a});
    ASSERT_NE(a.agent_id, k_unspawned_agent_id);
    rig.host.postLocalChat(ChatScope::k_all, "/force admin " + std::to_string(a.agent_id));

    rig.say(a, {&a}, "/force restart");
    std::vector<PendingCommand> const pending = rig.host.takePendingCommands();
    ASSERT_EQ(pending.size(), 1u);
    EXPECT_EQ(pending[0].from_agent, a.agent_id);
    EXPECT_TRUE(std::holds_alternative<RestartCommand>(pending[0].command));
    EXPECT_TRUE(rig.host.takePendingCommands().empty());
    EXPECT_TRUE(heard(a, "restarting the match")) << "the private reply never reached the sender";
}

TEST(GameHostCommandsTest, BackslashAndBangPrefixesQueueTheSameRestart) {
    Rig rig(egoWorld());
    Peer a{&rig.link.client()};
    Peer b{&rig.link.addClient()};
    rig.join(a, {&a, &b});
    rig.join(b, {&a, &b});
    rig.host.postLocalChat(ChatScope::k_all, "/force admin " + std::to_string(a.agent_id));
    for (char const* text : {"/force restart", "\\force restart", "!force restart"}) {
        a.chat.clear();
        rig.say(a, {&a, &b}, text);
        std::vector<PendingCommand> const pending = rig.host.takePendingCommands();
        ASSERT_EQ(pending.size(), 1u) << text;
        EXPECT_EQ(pending[0].from_agent, a.agent_id) << text;
        EXPECT_TRUE(std::holds_alternative<RestartCommand>(pending[0].command)) << text;
        EXPECT_TRUE(heard(a, "restarting the match")) << text;
        EXPECT_TRUE(
            std::none_of(b.chat.begin(), b.chat.end(),
                         [](ChatLine const& l) { return l.from_agent != k_server_chat_agent_id; }))
            << text << " was broadcast as chat";
    }
}

TEST(GameHostCommandsTest, TheHostsBangForceSpecTargetsTheJoiner) {
    Rig rig(egoAndBotWorld());
    rig.host.setModeRules(rulesFor(ModeKind::k_tdm));
    Peer a{&rig.link.client()};
    rig.join(a, {&a}, "alpha", 1);
    rig.host.postLocalChat(ChatScope::k_all, "!force spec alpha");
    std::vector<PendingCommand> const pending = rig.host.takePendingCommands();
    ASSERT_EQ(pending.size(), 1u);
    EXPECT_EQ(pending[0].from_agent, k_ego_agent_id);
    ASSERT_TRUE(std::holds_alternative<SpectateCommand>(pending[0].command));
    EXPECT_EQ(std::get<SpectateCommand>(pending[0].command).agent_id, a.agent_id);
}

TEST(GameHostCommandsTest, AJoinersBangsWithoutALetterAreBroadcastAsChat) {
    Rig rig(egoWorld());
    Peer a{&rig.link.client()};
    Peer b{&rig.link.addClient()};
    rig.join(a, {&a, &b});
    rig.join(b, {&a, &b});
    rig.say(a, {&a, &b}, "!!!");
    EXPECT_TRUE(rig.host.takePendingCommands().empty());
    EXPECT_TRUE(std::any_of(b.chat.begin(), b.chat.end(), [&](ChatLine const& l) {
        return l.from_agent == a.agent_id && l.text == "!!!";
    })) << "the other joiner never heard the line";
}

TEST(GameHostCommandsTest, ARefusedCommandQueuesNothing) {
    Rig rig(egoWorld());
    Peer a{&rig.link.client()};
    rig.join(a, {&a});
    rig.host.postLocalChat(ChatScope::k_all, "/force admin " + std::to_string(a.agent_id));
    rig.say(a, {&a}, "/force kick nobody_by_this_name");
    EXPECT_TRUE(rig.host.takePendingCommands().empty());
    EXPECT_TRUE(heard(a, "no player matches 'nobody_by_this_name'"));
}

TEST(GameHostCommandsTest, CommandsAreQueuedInArrivalOrder) {
    Rig rig(egoWorld());
    rig.host.postLocalChat(ChatScope::k_all, "/force restart");
    rig.host.postLocalChat(ChatScope::k_all, "/force mode tdm");
    std::vector<PendingCommand> const pending = rig.host.takePendingCommands();
    ASSERT_EQ(pending.size(), 2u);
    EXPECT_EQ(pending[0].from_agent, k_ego_agent_id);
    EXPECT_TRUE(std::holds_alternative<RestartCommand>(pending[0].command));
    ASSERT_TRUE(std::holds_alternative<SetModeCommand>(pending[1].command));
    EXPECT_EQ(std::get<SetModeCommand>(pending[1].command).kind, ModeKind::k_tdm);
}

TEST(GameHostCommandsTest, KickingAJoinerRefusesItAndAnnouncesItsDeparture) {
    Rig rig(egoWorld());
    Peer a{&rig.link.client()};
    Peer b{&rig.link.addClient()};
    rig.join(a, {&a, &b});
    rig.join(b, {&a, &b});
    ASSERT_EQ(rig.host.joinerCount(), 2u);
    rig.match_events.clear();

    EXPECT_TRUE(rig.host.kickAgent(a.agent_id));
    rig.pump({&a, &b}, 3);
    EXPECT_EQ(rig.host.joinerCount(), 1u);
    ASSERT_FALSE(a.refusals.empty()) << "the kicked joiner was never told";
    EXPECT_EQ(a.refusals.front(), JoinRefusalReason::k_kicked);
    EXPECT_EQ(countLeft(rig.match_events, a.agent_id), 1u);
    EXPECT_FALSE(hasAgent(rig.host.state(), a.agent_id));
    EXPECT_TRUE(b.refusals.empty());
    EXPECT_TRUE(hasAgent(rig.host.state(), b.agent_id));
}

TEST(GameHostCommandsTest, KickingABotRemovesItsBody) {
    Rig rig(egoAndBotWorld());
    ASSERT_TRUE(hasAgent(rig.host.state(), k_bot_id));
    EXPECT_TRUE(rig.host.kickAgent(k_bot_id));
    EXPECT_FALSE(hasAgent(rig.host.state(), k_bot_id));
    EXPECT_TRUE(hasAgent(rig.host.state(), k_ego_agent_id));
}

TEST(GameHostCommandsTest, KickingTheEgoOrAnUnknownIdChangesNothing) {
    Rig rig(egoAndBotWorld());
    std::size_t const agents = rig.host.state().agents.size();
    EXPECT_FALSE(rig.host.kickAgent(k_ego_agent_id));
    EXPECT_FALSE(rig.host.kickAgent(424242));
    EXPECT_EQ(rig.host.state().agents.size(), agents);
    EXPECT_TRUE(hasAgent(rig.host.state(), k_ego_agent_id));
}

TEST(GameHostCommandsTest, ForceTeamMovesAJoinerAndTellsIt) {
    Rig rig(egoAndBotWorld());
    rig.host.setModeRules(rulesFor(ModeKind::k_tdm));
    Peer a{&rig.link.client()};
    rig.join(a, {&a}, "alpha", 2);
    ASSERT_EQ(rig.player(a.agent_id)->team, 2);
    a.assigned.clear();

    EXPECT_TRUE(rig.host.forceTeam(a.agent_id, 1));
    rig.pump({&a}, 4);
    EXPECT_EQ(rig.player(a.agent_id)->team, 1);
    ASSERT_FALSE(a.assigned.empty());
    EXPECT_EQ(a.assigned.back().team_id, 1);
    EXPECT_TRUE(a.assigned.back().forced);
    EXPECT_TRUE(heard(a, "you were moved to " + std::string(k_team_names[1])));
}

TEST(GameHostCommandsTest, ForceTeamRefusesABotAMissingTeamAndAnUnknownId) {
    Rig rig(egoAndBotWorld());
    rig.host.setModeRules(rulesFor(ModeKind::k_tdm));
    Peer a{&rig.link.client()};
    rig.join(a, {&a}, "alpha", 2);
    a.assigned.clear();
    a.chat.clear();

    EXPECT_FALSE(rig.host.forceTeam(k_bot_id, 1));
    EXPECT_FALSE(rig.host.forceTeam(a.agent_id, 3));
    EXPECT_FALSE(rig.host.forceTeam(424242, 1));
    rig.pump({&a}, 4);
    EXPECT_EQ(rig.player(a.agent_id)->team, 2);
    EXPECT_TRUE(a.assigned.empty()) << "a refused move still sent a notice";
    EXPECT_TRUE(std::none_of(a.chat.begin(), a.chat.end(), [](auto const& line) {
        return line.text.find("you were moved to") != std::string::npos;
    })) << "a refused move still sent a move line";
}

TEST(GameHostCommandsTest, ForceSpectateMovesAJoinerToSpectatorsAndTellsIt) {
    Rig rig(egoAndBotWorld());
    rig.host.setModeRules(rulesFor(ModeKind::k_tdm));
    Peer a{&rig.link.client()};
    rig.join(a, {&a}, "alpha", 1);
    a.assigned.clear();

    EXPECT_TRUE(rig.host.forceSpectate(a.agent_id));
    rig.pump({&a}, 4);
    EXPECT_EQ(rig.player(a.agent_id)->team, k_spectator_team);
    ASSERT_FALSE(a.assigned.empty());
    EXPECT_EQ(a.assigned.back().team_id, k_spectator_team);
    EXPECT_TRUE(a.assigned.back().forced);
    EXPECT_TRUE(heard(a, "you were moved to spectators"));

    EXPECT_FALSE(rig.host.forceSpectate(k_bot_id));
    EXPECT_FALSE(rig.host.forceSpectate(424242));
}

TEST(GameHostCommandsTest, AddBotReturnsAFreshIdWithABody) {
    Rig rig(egoAndBotWorld());
    std::vector<std::uint64_t> before;
    for (PlayerState const& p : rig.host.state().agents) before.push_back(p.spawn.agent_id);

    std::uint64_t const id =
        rig.host.addBot(makeAgent(3000.0, 5000.0, 0, suit::SuitType::k_medium));
    EXPECT_EQ(std::find(before.begin(), before.end(), id), before.end());
    EXPECT_TRUE(hasAgent(rig.host.state(), id));
    std::optional<CommandPlayer> const listed = rig.player(id);
    ASSERT_TRUE(listed.has_value());
    EXPECT_TRUE(listed->is_bot);
}

TEST(GameHostCommandsTest, AddBotTakesTheBotsOwnTeam) {
    Rig rig(egoWorld());
    rig.host.setModeRules(rulesFor(ModeKind::k_tdm));
    PlayerState bot = makeAgent(3000.0, 5000.0, 0, suit::SuitType::k_light);
    bot.spawn.team_id = 2;
    std::uint64_t const id = rig.host.addBot(bot);
    EXPECT_EQ(rig.player(id)->team, 2);
}

TEST(GameHostCommandsTest, ResetTeamsForNewModeSpectatesEveryHuman) {
    Rig rig(egoAndBotWorld());
    rig.host.configureServerInfo("s", "flat", 8, /*local_player_is_playing=*/true);
    rig.host.setModeRules(rulesFor(ModeKind::k_tdm));
    ASSERT_TRUE(rig.host.requestLocalTeam(1));
    Peer a{&rig.link.client()};
    rig.join(a, {&a}, "alpha", 2);

    WorldState bots_only;
    bots_only.agents = {makeAgent(1500.0, 5000.0, k_bot_id, suit::SuitType::k_heavy)};
    rig.host.setModeRules(rulesFor(ModeKind::k_ffa));
    rig.host.changeMap("flat", makeFlatMap(), bots_only);
    std::uint32_t const changes_before = rig.host.matchState().mode_changes;
    rig.host.resetTeamsForNewMode();
    EXPECT_EQ(rig.host.matchState().mode_changes, changes_before + 1);
    EXPECT_EQ(rig.player(a.agent_id)->team, k_spectator_team);
    EXPECT_EQ(rig.host.localTeam(), k_spectator_team);
    EXPECT_FALSE(hasAgent(rig.host.state(), a.agent_id));
}

WorldState botsOnlyWorld() {
    WorldState bots_only;
    bots_only.agents = {makeAgent(1500.0, 5000.0, k_bot_id, suit::SuitType::k_heavy)};
    return bots_only;
}

// What a mode command does to the host: new rules, a bots-only rebuild, then the team reset.
void changeModeTo(Rig& rig, ModeKind kind) {
    rig.host.setModeRules(rulesFor(kind));
    rig.host.changeMap("flat", makeFlatMap(), botsOnlyWorld());
    rig.host.resetTeamsForNewMode();
}

bool hasMarker(GameHost const& host, std::uint64_t id) {
    std::vector<SpawnMarkerEntryData> const markers = host.spawnMarkers();
    return std::any_of(markers.begin(), markers.end(),
                       [&](SpawnMarkerEntryData const& m) { return m.agent_id == id; });
}

// Two joiners, alpha on team 1 and bravo on team 2, both spawned under ctf.
struct CtfPairRig {
    Rig rig{egoAndBotWorld()};
    Peer a{&rig.link.client()};
    Peer b{&rig.link.addClient()};
    std::vector<Peer*> both{&a, &b};

    CtfPairRig() {
        rig.host.setModeRules(rulesFor(ModeKind::k_ctf));
        rig.join(a, both, "alpha", 1);
        rig.join(b, both, "bravo", 2);
    }
};

TEST(GameHostModeChangeTest, UnderTdmBothJoinersKeepTheirTeamsBodilessWithoutMarkers) {
    CtfPairRig r;
    ASSERT_GE(rulesFor(ModeKind::k_tdm).team_count, 2) << "test setup: tdm has teams 1 and 2";
    ASSERT_EQ(r.rig.player(r.a.agent_id)->team, 1);
    ASSERT_EQ(r.rig.player(r.b.agent_id)->team, 2);
    ASSERT_TRUE(hasMarker(r.rig.host, r.a.agent_id)) << "test setup: no marker to clear";
    ASSERT_TRUE(hasMarker(r.rig.host, r.b.agent_id)) << "test setup: no marker to clear";

    changeModeTo(r.rig, ModeKind::k_tdm);
    EXPECT_EQ(r.rig.player(r.a.agent_id)->team, 1);
    EXPECT_EQ(r.rig.player(r.b.agent_id)->team, 2);
    EXPECT_FALSE(hasAgent(r.rig.host.state(), r.a.agent_id));
    EXPECT_FALSE(hasAgent(r.rig.host.state(), r.b.agent_id));
    EXPECT_FALSE(hasMarker(r.rig.host, r.a.agent_id));
    EXPECT_FALSE(hasMarker(r.rig.host, r.b.agent_id));
}

TEST(GameHostModeChangeTest, UnderFfaBothJoinersBecomeSpectators) {
    CtfPairRig r;
    changeModeTo(r.rig, ModeKind::k_ffa);
    EXPECT_EQ(r.rig.player(r.a.agent_id)->team, k_spectator_team);
    EXPECT_EQ(r.rig.player(r.b.agent_id)->team, k_spectator_team);
    EXPECT_FALSE(hasAgent(r.rig.host.state(), r.a.agent_id));
    EXPECT_FALSE(hasAgent(r.rig.host.state(), r.b.agent_id));
    EXPECT_FALSE(hasMarker(r.rig.host, r.a.agent_id));
    EXPECT_FALSE(hasMarker(r.rig.host, r.b.agent_id));
}

TEST(GameHostModeChangeTest, UnderDuelBothJoinersBecomeSpectators) {
    CtfPairRig r;
    changeModeTo(r.rig, ModeKind::k_duel);
    EXPECT_EQ(r.rig.player(r.a.agent_id)->team, k_spectator_team);
    EXPECT_EQ(r.rig.player(r.b.agent_id)->team, k_spectator_team);
    EXPECT_FALSE(hasAgent(r.rig.host.state(), r.a.agent_id));
    EXPECT_FALSE(hasAgent(r.rig.host.state(), r.b.agent_id));
}

TEST(GameHostModeChangeTest, ThePlayingEgoKeepsAKeptTeamAndLosesItsMarker) {
    Rig rig(egoAndBotWorld());
    rig.host.configureServerInfo("s", "flat", 8, /*local_player_is_playing=*/true);
    rig.host.setModeRules(rulesFor(ModeKind::k_ctf));
    ASSERT_TRUE(rig.host.requestLocalTeam(2));
    changeModeTo(rig, ModeKind::k_tdm);
    EXPECT_EQ(rig.host.localTeam(), 2);
    EXPECT_FALSE(hasMarker(rig.host, k_ego_agent_id));
}

// A joiner that picked a team but has no id yet: its first spawn shows whether the pick survived.
std::uint8_t firstSpawnTeamAfterModeChange(ModeKind to) {
    Rig rig(egoAndBotWorld());
    rig.host.setModeRules(rulesFor(ModeKind::k_ctf));
    Peer a{&rig.link.client()};
    a.wants_body = false;
    a.link->send(encodeHello());
    a.stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, 2}));
    rig.pump({&a}, 6);
    EXPECT_EQ(a.agent_id, k_unspawned_agent_id) << "test setup: the joiner already has an id";

    changeModeTo(rig, to);
    a.link->send(
        encodeSpawnRequest(SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
    for (int t = 0; t < 200 && a.agent_id == k_unspawned_agent_id; ++t) rig.pump({&a});
    EXPECT_NE(a.agent_id, k_unspawned_agent_id) << "the first spawn gave no id";
    std::optional<CommandPlayer> const p = rig.player(a.agent_id);
    return p ? p->team : k_spectator_team;
}

TEST(GameHostModeChangeTest, APendingTeamIsKeptUnderTdm) {
    EXPECT_EQ(firstSpawnTeamAfterModeChange(ModeKind::k_tdm), 2);
}

TEST(GameHostModeChangeTest, APendingTeamIsResetUnderFfa) {
    // A teamless mode puts a joiner with no pending team on team 0, its only team.
    EXPECT_EQ(firstSpawnTeamAfterModeChange(ModeKind::k_ffa), k_merc_team);
}

TEST(GameHostModeChangeTest, EveryCallRaisesTheAnnouncedModeChangesByOne) {
    CtfPairRig r;
    std::uint32_t const before = r.rig.host.matchState().mode_changes;
    changeModeTo(r.rig, ModeKind::k_tdm);
    EXPECT_EQ(r.rig.host.matchState().mode_changes, before + 1);
    changeModeTo(r.rig, ModeKind::k_ffa);
    EXPECT_EQ(r.rig.host.matchState().mode_changes, before + 2);
}

TEST(GameHostCommandsTest, CommandPlayersListsHostJoinersAndBots) {
    Rig rig(egoAndBotWorld());
    rig.host.configureServerInfo("s", "flat", 8, /*local_player_is_playing=*/true);
    rig.host.setLocalIdentity(AgentIdentity{.name = "hosty", .body_color = {10, 20, 30, 255}});
    Peer a{&rig.link.client()};
    rig.join(a, {&a}, "joiny");

    std::vector<CommandPlayer> const players = rig.host.commandPlayers();
    ASSERT_EQ(players.size(), 3u);
    EXPECT_EQ(players[0].agent_id, k_ego_agent_id);
    EXPECT_EQ(players[0].name, "hosty");
    EXPECT_TRUE(players[0].is_host);
    EXPECT_FALSE(players[0].is_bot);

    std::optional<CommandPlayer> const joiner = rig.player(a.agent_id);
    ASSERT_TRUE(joiner.has_value());
    EXPECT_EQ(joiner->name, "joiny");
    EXPECT_FALSE(joiner->is_bot);
    EXPECT_FALSE(joiner->is_host);

    std::optional<CommandPlayer> const bot = rig.player(k_bot_id);
    ASSERT_TRUE(bot.has_value());
    EXPECT_TRUE(bot->is_bot);
    EXPECT_FALSE(bot->is_host);
}

TEST(GameHostCommandsTest, ADedicatedServerListsNoHost) {
    Rig rig(egoAndBotWorld());
    rig.host.configureServerInfo("s", "flat", 8, /*local_player_is_playing=*/false);
    for (CommandPlayer const& p : rig.host.commandPlayers()) EXPECT_FALSE(p.is_host);
}

TEST(GameHostCommandsTest, AJoinerWithoutAnIdIsNotListed) {
    Rig rig(egoWorld());
    rig.host.configureServerInfo("s", "flat", 8, /*local_player_is_playing=*/true);
    Peer a{&rig.link.client()};
    a.wants_body = false;
    a.link->send(encodeHello());
    rig.pump({&a}, 6);
    ASSERT_EQ(rig.host.joinerCount(), 1u);
    EXPECT_EQ(rig.host.commandPlayers().size(), 1u);  // the host alone
}

TEST(GameHostCommandsTest, ASameMapChangeRaisesTheWelcomeGeneration) {
    Rig rig(egoWorld());
    Peer a{&rig.link.client()};
    rig.join(a, {&a});
    ASSERT_FALSE(a.welcome_generations.empty());
    std::uint32_t const before =
        *std::max_element(a.welcome_generations.begin(), a.welcome_generations.end());
    a.welcome_generations.clear();

    rig.host.changeMap("flat", makeFlatMap(), egoWorld());
    rig.pump({&a}, 6);
    ASSERT_FALSE(a.welcome_generations.empty()) << "no Welcome after the map change";
    EXPECT_GT(*std::min_element(a.welcome_generations.begin(), a.welcome_generations.end()),
              before);
}

// Two /force bot spawn lines before the session thread drains the first: the second is parsed
// against the roster plus the still-pending spawn, so together they cannot pass k_max_bots.
TEST(GameHostCommandsTest, APendingBotSpawnCountsAgainstTheCap) {
    Rig rig(egoWorld());
    rig.host.setModeRules(rulesFor(ModeKind::k_tdm));
    rig.host.setCommandSessionFacts(k_max_bots - 2, false);
    rig.host.postLocalChat(ChatScope::k_all, "/force bot spawn 1 2");
    (void)rig.host.takeLocalChat();
    rig.host.postLocalChat(ChatScope::k_all, "/force bot spawn 1 1");
    std::vector<PendingCommand> const pending = rig.host.takePendingCommands();
    ASSERT_EQ(pending.size(), 1u);
    EXPECT_EQ(std::get<SpawnBotsCommand>(pending[0].command).count, 2);
    std::vector<ChatLine> const replies = rig.host.takeLocalChat();
    ASSERT_EQ(replies.size(), 1u);
    EXPECT_EQ(replies[0].text, "bot limit is " + std::to_string(k_max_bots) + " (" +
                                   std::to_string(k_max_bots) + " present or queued)");
}

// ISSUE 26-11-07-01 Slice-wars map fact untested while slice wars is hidden
TEST(GameHostCommandsTest, SessionFactsReachTheParser) {
    Rig rig(egoWorld());
    rig.host.setModeRules(rulesFor(ModeKind::k_tdm));
    rig.host.setCommandSessionFacts(31, false);
    rig.host.postLocalChat(ChatScope::k_all, "/force bot spawn 1 2");
    EXPECT_TRUE(rig.host.takePendingCommands().empty());
    rig.host.setCommandSessionFacts(30, true);
    rig.host.postLocalChat(ChatScope::k_all, "/force bot spawn 1 2");
    EXPECT_EQ(rig.host.takePendingCommands().size(), 1u);
}

// --- Smoke: the end-to-end scenario --------------------------------------------------

// The test plays the session thread: it drains the queue and executes each command through the
// same GameHost entry points the three thread mains use.
TEST(GameHostCommandsTest, SmokeBotSpawnTeamMoveRestartAndKick) {
    WorldState initial = egoWorld();
    Rig rig(initial);
    rig.host.configureServerInfo("s", "flat", 8, /*local_player_is_playing=*/true);
    rig.host.setLocalIdentity(AgentIdentity{.name = "hosty", .body_color = {10, 20, 30, 255}});
    rig.host.setModeRules(rulesFor(ModeKind::k_tdm));

    std::vector<BotEntry> roster;
    auto const spawn_bot = [&](std::uint8_t team, suit::SuitType suit) {
        PlayerState bot =
            makeAgent(1000.0 * static_cast<double>(roster.size() + 2), 5000.0, 0, suit);
        bot.spawn.team_id = team;
        std::uint64_t const id = rig.host.addBot(bot);
        roster.push_back(BotEntry{id, team, suit});
    };
    for (BotEntry const& seeded : seedBotRoster(2, 2, 0)) spawn_bot(seeded.team, seeded.suit);
    rig.host.setCommandSessionFacts(roster.size(), false);

    Peer a{&rig.link.client()};
    Peer b{&rig.link.addClient()};
    std::vector<Peer*> const both = {&a, &b};
    rig.join(a, both, "alpha", 2);
    rig.join(b, both, "bravo", 1);
    ASSERT_NE(a.agent_id, k_unspawned_agent_id);
    ASSERT_NE(b.agent_id, k_unspawned_agent_id);
    rig.host.postLocalChat(ChatScope::k_all, "/force admin alpha");
    rig.host.postLocalChat(ChatScope::k_all, "/force admin bravo");

    auto const drain_one = [&]() -> PendingCommand {
        std::vector<PendingCommand> pending = rig.host.takePendingCommands();
        EXPECT_EQ(pending.size(), 1u);
        return pending.empty() ? PendingCommand{} : pending.front();
    };

    // 1. /force bot spawn 1 2 m
    rig.say(a, both, "/force bot spawn 1 2 m");
    PendingCommand const spawn = drain_one();
    ASSERT_TRUE(std::holds_alternative<SpawnBotsCommand>(spawn.command));
    SpawnBotsCommand const& bots = std::get<SpawnBotsCommand>(spawn.command);
    for (int i = 0; i < bots.count; ++i) {
        spawn_bot(bots.team, bots.suit.value_or(rotatedBotSuit(static_cast<std::size_t>(i))));
    }
    rig.host.setCommandSessionFacts(roster.size(), false);
    rig.pump(both, 2);

    std::size_t medium_on_one = 0;
    for (BotEntry const& entry : roster) {
        ASSERT_TRUE(hasAgent(rig.host.state(), entry.agent_id));
        for (PlayerState const& p : rig.host.state().agents) {
            if (p.spawn.agent_id == entry.agent_id &&
                p.spawn.suit_type == suit::SuitType::k_medium && p.spawn.team_id == 1) {
                ++medium_on_one;
            }
        }
    }
    EXPECT_EQ(roster.size(), 4u);
    EXPECT_EQ(medium_on_one, 2u);
    std::size_t listed_bots = 0;
    for (CommandPlayer const& p : rig.host.commandPlayers()) listed_bots += p.is_bot ? 1 : 0;
    EXPECT_EQ(listed_bots, 4u);

    // 2. B: /force core alpha
    a.assigned.clear();
    rig.say(b, both, "/force core alpha");
    PendingCommand const move = drain_one();
    ASSERT_TRUE(std::holds_alternative<MoveTeamCommand>(move.command));
    EXPECT_EQ(move.from_agent, b.agent_id);
    MoveTeamCommand const& to_team = std::get<MoveTeamCommand>(move.command);
    EXPECT_EQ(to_team.agent_id, a.agent_id);
    EXPECT_TRUE(rig.host.forceTeam(to_team.agent_id, to_team.team));
    rig.pump(both, 4);
    EXPECT_EQ(rig.player(a.agent_id)->team, 1);
    ASSERT_FALSE(a.assigned.empty());
    EXPECT_TRUE(a.assigned.back().forced);
    EXPECT_EQ(a.assigned.back().team_id, 1);

    // 3. A: /force restart -- rebuild the world from the roster and reload the same map. First give
    // the scoreboard something to clear: the host's own death.
    ASSERT_TRUE(rig.host.killLocal());
    rig.pump(both, 2);
    auto const any_nonzero_row = [&] {
        std::vector<ScoreEntryData> const rows = rig.host.scores();
        return std::any_of(rows.begin(), rows.end(), [](ScoreEntryData const& r) {
            return r.kills != 0 || r.deaths != 0 || r.score != 0;
        });
    };
    std::vector<ScoreEntryData> const before_restart = rig.host.scores();
    ASSERT_TRUE(std::any_of(before_restart.begin(), before_restart.end(),
                            [](ScoreEntryData const& r) { return r.deaths > 0; }))
        << "test setup: the death was not recorded";
    rig.say(a, both, "/force restart");
    ASSERT_TRUE(std::holds_alternative<RestartCommand>(drain_one().command));
    WorldState rebuilt;
    for (BotEntry const& entry : roster) {
        PlayerState bot = makeAgent(1000.0 * static_cast<double>(entry.agent_id % 8 + 2), 5000.0,
                                    entry.agent_id, entry.suit);
        bot.spawn.team_id = entry.team;
        rebuilt.agents.push_back(bot);
    }
    rig.host.changeMap("flat", makeFlatMap(), rebuilt);
    for (ScoreEntryData const& row : rig.host.scores()) {
        EXPECT_EQ(row.kills, 0) << row.agent_id;
        EXPECT_EQ(row.deaths, 0) << row.agent_id;
        EXPECT_EQ(row.score, 0) << row.agent_id;
    }
    for (BotEntry const& entry : roster) {
        EXPECT_TRUE(hasAgent(rig.host.state(), entry.agent_id)) << "bot lost on restart";
    }
    rig.pump(both, 4);
    EXPECT_FALSE(any_nonzero_row()) << "the restart kept a stat";
    EXPECT_EQ(rig.player(a.agent_id)->team, 1) << "a restart keeps teams";

    // 4. A: /force kick bravo
    rig.match_events.clear();
    rig.say(a, both, "/force kick bravo");
    PendingCommand const kick = drain_one();
    ASSERT_TRUE(std::holds_alternative<KickCommand>(kick.command));
    EXPECT_EQ(std::get<KickCommand>(kick.command).agent_id, b.agent_id);
    EXPECT_TRUE(rig.host.kickAgent(b.agent_id));
    rig.pump(both, 4);
    ASSERT_FALSE(b.refusals.empty());
    EXPECT_EQ(b.refusals.front(), JoinRefusalReason::k_kicked);
    EXPECT_EQ(countLeft(rig.match_events, b.agent_id), 1u);
    EXPECT_EQ(rig.host.joinerCount(), 1u);
    EXPECT_TRUE(a.refusals.empty());
}

TEST(GameHostCommandsTest, SmokeInternalMapsReachableOnlyThroughDevTestMap) {
    Rig rig(egoWorld());
    Peer a{&rig.link.client()};
    rig.host.setMapCatalog(MapCatalog{.listed = {"cave"}, .all = {"cave", "testbed"}});
    rig.join(a, {&a});
    ASSERT_NE(a.agent_id, k_unspawned_agent_id);
    rig.host.postLocalChat(ChatScope::k_all, "/force admin " + std::to_string(a.agent_id));

    rig.say(a, {&a}, "/force map testbed");
    EXPECT_TRUE(rig.host.takePendingCommands().empty());
    EXPECT_FALSE(rig.host.pendingMapSwitch().has_value()) << "a refused map was held";
    EXPECT_TRUE(heard(a, "no map matches 'testbed'"));

    rig.say(a, {&a}, "/force dev_test_map testbed");
    runOutMapSwitchHold(rig.host);
    std::vector<PendingCommand> const pending = rig.host.takePendingCommands();
    ASSERT_EQ(pending.size(), 1u);
    EXPECT_EQ(pending[0].from_agent, a.agent_id);
    ASSERT_TRUE(std::holds_alternative<ChangeMapCommand>(pending[0].command));
    EXPECT_EQ(std::get<ChangeMapCommand>(pending[0].command).stem, "testbed");
}

// --- toggleReady / forceReady -------------------------------------------------------------

ModeRules tdmRules(std::uint32_t warmup_s) {
    ModeRules rules = rulesFor(ModeKind::k_tdm);
    rules.warmup_s = warmup_s;
    return rules;
}

// The documented tally text: "<TEAM> <ready>/<humans>" rows joined by ", ", or the no-row text.
std::string tallyText(MatchState const& match) {
    std::vector<ReadyTally> const rows = readyTally(match);
    if (rows.empty()) return "no players on teams";
    std::string text;
    for (ReadyTally const& row : rows) {
        if (!text.empty()) text += ", ";
        text += teamDisplayName(row.team_id) + " " + std::to_string(row.ready) + "/" +
                std::to_string(row.humans);
    }
    return text;
}

bool serverLineIn(std::vector<ChatLine> const& lines, std::string const& text) {
    return std::any_of(lines.begin(), lines.end(), [&](ChatLine const& l) {
        return l.from_agent == k_server_chat_agent_id && l.text == text;
    });
}

std::vector<ChatLine> feedChat(GameHost& host) {
    std::vector<ChatLine> out;
    for (std::vector<std::byte> const& dg : host.takeRecordFeed()) {
        if (messageType(dg) == MessageType::k_chat_line) out.push_back(decodeChatLine(dg));
    }
    return out;
}

// Two joiners on CORE (alpha) and DEEP (bravo) in a long tdm warmup.
struct WarmupRig {
    Rig rig{egoWorld()};
    Peer a{&rig.link.client()};
    Peer b{&rig.link.addClient()};
    std::vector<Peer*> both{&a, &b};

    explicit WarmupRig(std::uint32_t warmup_s = 600) {
        rig.host.setModeRules(tdmRules(warmup_s));
        rig.join(a, both, "alpha", 1);
        rig.join(b, both, "bravo", 2);
    }
};

TEST(GameHostReadyTest, ToggleReadyOnAndOffBroadcastsTheNameAndTheTallyAfterTheChange) {
    WarmupRig w;
    ASSERT_NE(w.a.agent_id, k_unspawned_agent_id);
    ASSERT_EQ(w.rig.host.match().phase, MatchPhase::k_warmup);
    std::string const name = w.rig.player(w.a.agent_id)->name;
    w.rig.host.setRecordFeed(true);
    (void)w.rig.host.takeRecordFeed();
    (void)w.rig.host.takeLocalChat();

    w.rig.host.toggleReady(w.a.agent_id);
    EXPECT_TRUE(isReady(w.rig.host.match(), w.a.agent_id));
    std::string const on = name + " is ready (" + tallyText(w.rig.host.match()) + ")";
    std::vector<ChatLine> const local_on = w.rig.host.takeLocalChat();
    std::vector<ChatLine> const feed_on = feedChat(w.rig.host);
    w.rig.pump(w.both, 4);
    EXPECT_TRUE(heard(w.a, on)) << on;
    EXPECT_TRUE(heard(w.b, on)) << on;
    EXPECT_TRUE(serverLineIn(local_on, on)) << on;
    EXPECT_TRUE(serverLineIn(feed_on, on)) << on;

    w.rig.host.toggleReady(w.a.agent_id);
    EXPECT_FALSE(isReady(w.rig.host.match(), w.a.agent_id));
    std::string const off = name + " is not ready (" + tallyText(w.rig.host.match()) + ")";
    EXPECT_NE(on, off);
    std::vector<ChatLine> const local_off = w.rig.host.takeLocalChat();
    std::vector<ChatLine> const feed_off = feedChat(w.rig.host);
    w.rig.pump(w.both, 4);
    EXPECT_TRUE(heard(w.a, off)) << off;
    EXPECT_TRUE(heard(w.b, off)) << off;
    EXPECT_TRUE(serverLineIn(local_off, off)) << off;
    EXPECT_TRUE(serverLineIn(feed_off, off)) << off;
}

TEST(GameHostReadyTest, TheTallyNamesBothTeamsInAscendingOrder) {
    WarmupRig w;
    ASSERT_EQ(w.rig.host.match().phase, MatchPhase::k_warmup);
    w.rig.host.toggleReady(w.b.agent_id);
    std::string const text = tallyText(w.rig.host.match());
    std::size_t const core = text.find("CORE ");
    std::size_t const deep = text.find("DEEP ");
    ASSERT_NE(core, std::string::npos) << text;
    ASSERT_NE(deep, std::string::npos) << text;
    EXPECT_LT(core, deep);
    w.rig.pump(w.both, 4);
    EXPECT_TRUE(heard(w.a, w.rig.player(w.b.agent_id)->name + " is ready (" + text + ")"));
}

// A warmup as long as the ready countdown goes live once the countdown a forced ready starts runs
// out; the budget covers that countdown with a margin.
int const k_ready_live_budget_ticks =
    static_cast<int>(k_ready_countdown_s * k_second_ns / k_physics_tick_ns) + 20;

TEST(GameHostReadyTest, ToggleReadyOutsideWarmupIsRefusedPrivately) {
    WarmupRig w(static_cast<std::uint32_t>(k_ready_countdown_s));
    ASSERT_EQ(w.rig.host.match().phase, MatchPhase::k_warmup);
    w.rig.host.forceReady(w.b.agent_id);
    for (int t = 0; t < k_ready_live_budget_ticks && w.rig.host.match().phase != MatchPhase::k_live;
         ++t) {
        w.rig.pump(w.both);
    }
    ASSERT_EQ(w.rig.host.match().phase, MatchPhase::k_live);
    w.rig.pump(w.both, 4);
    w.a.chat.clear();
    w.b.chat.clear();
    (void)w.rig.host.takeLocalChat();

    w.rig.host.toggleReady(w.a.agent_id);
    EXPECT_FALSE(isReady(w.rig.host.match(), w.a.agent_id));
    EXPECT_FALSE(serverLineIn(w.rig.host.takeLocalChat(), "ready is only in warmup"));
    w.rig.pump(w.both, 4);
    EXPECT_TRUE(heard(w.a, "ready is only in warmup"));
    EXPECT_FALSE(heard(w.b, "ready is only in warmup"));
}

TEST(GameHostReadyTest, ASpectatorIsRefusedPrivately) {
    WarmupRig w;
    ASSERT_EQ(w.rig.host.match().phase, MatchPhase::k_warmup);
    ASSERT_TRUE(w.rig.host.forceSpectate(w.a.agent_id));
    w.rig.pump(w.both, 4);

    w.rig.host.toggleReady(w.a.agent_id);
    EXPECT_FALSE(isReady(w.rig.host.match(), w.a.agent_id));
    w.rig.pump(w.both, 4);
    EXPECT_TRUE(heard(w.a, "only players on a team ready up"));
    EXPECT_FALSE(heard(w.b, "only players on a team ready up"));
}

TEST(GameHostReadyTest, ForceReadyInWarmupPassesTheReadyAndIsAnnounced) {
    WarmupRig w;
    ASSERT_EQ(w.rig.host.match().phase, MatchPhase::k_warmup);
    ASSERT_FALSE(readyPassed(w.rig.host.match()));
    std::string const line = w.rig.player(w.b.agent_id)->name + " forced ready";

    w.rig.host.forceReady(w.b.agent_id);
    EXPECT_TRUE(readyPassed(w.rig.host.match()));
    EXPECT_TRUE(serverLineIn(w.rig.host.takeLocalChat(), line));
    w.rig.pump(w.both, 4);
    EXPECT_TRUE(heard(w.a, line));
    EXPECT_TRUE(heard(w.b, line));
}

TEST(GameHostReadyTest, ForceReadyWhenLiveIsRefusedPrivately) {
    WarmupRig w(static_cast<std::uint32_t>(k_ready_countdown_s));
    ASSERT_EQ(w.rig.host.match().phase, MatchPhase::k_warmup);
    w.rig.host.forceReady(w.b.agent_id);
    for (int t = 0; t < k_ready_live_budget_ticks && w.rig.host.match().phase != MatchPhase::k_live;
         ++t) {
        w.rig.pump(w.both);
    }
    ASSERT_EQ(w.rig.host.match().phase, MatchPhase::k_live);
    w.rig.pump(w.both, 4);
    w.a.chat.clear();
    w.b.chat.clear();
    std::string const announced = w.rig.player(w.a.agent_id)->name + " forced ready";

    w.rig.host.forceReady(w.a.agent_id);
    w.rig.pump(w.both, 4);
    EXPECT_TRUE(heard(w.a, "ready is only in warmup"));
    EXPECT_FALSE(heard(w.b, "ready is only in warmup"));
    EXPECT_FALSE(heard(w.b, announced));
}

// Both joiners type /ready; the session executes each queued ReadyCommand as toggleReady.
TEST(GameHostReadyTest, SmokeBothTeamsReadyUpThroughChat) {
    WarmupRig w;
    ASSERT_NE(w.a.agent_id, k_unspawned_agent_id);
    ASSERT_NE(w.b.agent_id, k_unspawned_agent_id);
    ASSERT_EQ(w.rig.host.match().phase, MatchPhase::k_warmup);
    ASSERT_FALSE(readyPassed(w.rig.host.match()));

    auto const execute = [&]() {
        for (PendingCommand const& p : w.rig.host.takePendingCommands()) {
            ASSERT_TRUE(std::holds_alternative<ReadyCommand>(p.command));
            EXPECT_EQ(std::get<ReadyCommand>(p.command).agent_id, p.from_agent);
            w.rig.host.toggleReady(std::get<ReadyCommand>(p.command).agent_id);
        }
    };
    w.rig.say(w.a, w.both, "/ready");
    execute();
    w.rig.say(w.b, w.both, "/ready");
    execute();
    EXPECT_TRUE(readyPassed(w.rig.host.match()));
    w.rig.pump(w.both, 4);

    for (Peer const* peer : w.both) {
        std::size_t const tallies = static_cast<std::size_t>(
            std::count_if(peer->chat.begin(), peer->chat.end(), [](ChatLine const& l) {
                return l.from_agent == k_server_chat_agent_id &&
                       l.text.find(" is ready (") != std::string::npos;
            }));
        EXPECT_EQ(tallies, 2u);
    }
}

// --- votes ------------------------------------------------------------------------------------

std::string modeText(ModeKind kind) { return std::string(modeName(kind)); }

// A listen host ("hosty") in tdm with two listed maps and two joiners, alpha on CORE and bravo on
// DEEP: three eligible humans, so a vote needs two yes.
struct VoteRig {
    Rig rig;
    Peer a{&rig.link.client()};
    Peer b{&rig.link.addClient()};
    std::vector<Peer*> peers{&a, &b};

    explicit VoteRig(WorldState initial = egoWorld()) : rig(std::move(initial)) {
        rig.host.configureServerInfo("s", "flat", 8, /*local_player_is_playing=*/true);
        rig.host.setLocalIdentity(AgentIdentity{.name = "hosty", .body_color = {10, 20, 30, 255}});
        rig.host.setModeRules(rulesFor(ModeKind::k_tdm));
        rig.host.setMapCatalog(MapCatalog{.listed = {"cave", "drop"}, .all = {"cave", "drop"}});
        rig.join(a, peers, "alpha", 1);
        rig.join(b, peers, "bravo", 2);
        (void)rig.host.takeLocalChat();
    }

    std::string name(std::uint64_t id) const { return rig.player(id)->name; }

    // A joiner's next rated (non-command) line only after its chat cooldown window has fully
    // lapsed; command lines neither wait for nor advance the cooldown, so they go out through
    // rig.say directly.
    void sayLater(Peer& peer, std::string const& text) {
        rig.pump(peers, static_cast<int>(2 * k_chat_base_cooldown_ns / k_physics_tick_ns) + 1);
        rig.say(peer, peers, text);
    }

    // `ticks` host ticks with every joiner pinging often enough to stay connected.
    void idle(int ticks) {
        while (ticks > 0) {
            for (Peer* peer : peers) peer->link->send(encodePing(peer->now_ticks));
            int const chunk = std::min(ticks, 100);
            rig.pump(peers, chunk);
            ticks -= chunk;
        }
    }

    void hostSays(std::string const& text) {
        rig.host.postLocalChat(ChatScope::k_all, text);
        rig.pump(peers, 4);
    }
};

int const k_idle_close_ticks = static_cast<int>(k_vote_idle_close_ns / k_physics_tick_ns);

TEST(GameHostVoteTest, ALoneHumansCallPassesAtOnceAndBotsDoNotVote) {
    Rig rig(egoAndBotWorld());
    rig.host.configureServerInfo("s", "flat", 8, /*local_player_is_playing=*/true);
    rig.host.setModeRules(rulesFor(ModeKind::k_tdm));
    rig.host.setMapCatalog(MapCatalog{.listed = {"cave", "drop"}, .all = {"cave", "drop"}});
    ASSERT_TRUE(rig.player(k_bot_id)->is_bot);

    rig.host.postLocalChat(ChatScope::k_all, "/vote map cave");
    EXPECT_FALSE(rig.host.voteRunning());
    runOutMapSwitchHold(rig.host);
    std::vector<PendingCommand> const pending = rig.host.takePendingCommands();
    ASSERT_EQ(pending.size(), 1u);
    EXPECT_EQ(pending[0].from_agent, k_ego_agent_id);
    ASSERT_TRUE(std::holds_alternative<ChangeMapCommand>(pending[0].command));
    EXPECT_EQ(std::get<ChangeMapCommand>(pending[0].command).stem, "cave");
    EXPECT_FALSE(std::get<ChangeMapCommand>(pending[0].command).mode.has_value());
    EXPECT_TRUE(serverLineIn(rig.host.takeLocalChat(),
                             "vote passed: map cave (" + modeText(ModeKind::k_tdm) + ")"));
}

TEST(GameHostVoteTest, ACallIsBroadcastAndStaysOpenBelowTheMajority) {
    VoteRig v;
    v.rig.say(v.a, v.peers, "/vote map drop");
    EXPECT_TRUE(v.rig.host.voteRunning());
    EXPECT_TRUE(v.rig.host.takePendingCommands().empty());
    std::string const call = v.name(v.a.agent_id) + " called a vote: map drop (" +
                             modeText(ModeKind::k_tdm) + "); /y or /n (1/2 yes)";
    EXPECT_TRUE(heard(v.a, call)) << call;
    EXPECT_TRUE(heard(v.b, call)) << call;
    EXPECT_TRUE(serverLineIn(v.rig.host.takeLocalChat(), call)) << call;
}

TEST(GameHostVoteTest, TwoNoBallotsFailItAtOnce) {
    VoteRig v;
    v.rig.say(v.a, v.peers, "/vote deep alpha");  // alpha is on CORE
    ASSERT_TRUE(v.rig.host.voteRunning());
    std::string const question =
        "move " + v.name(v.a.agent_id) + " to " + std::string(k_team_names[2]);

    v.hostSays("/n");
    EXPECT_TRUE(v.rig.host.voteRunning()) << "one no still leaves a second yes reachable";
    EXPECT_TRUE(heard(v.b, v.name(k_ego_agent_id) + " votes no: 1/2 yes, 1 no"));

    v.rig.say(v.b, v.peers, "/no");
    EXPECT_FALSE(v.rig.host.voteRunning());
    EXPECT_TRUE(v.rig.host.takePendingCommands().empty());
    EXPECT_TRUE(heard(v.a, "vote failed: " + question));
    EXPECT_TRUE(heard(v.b, "vote failed: " + question));
}

TEST(GameHostVoteTest, ABallotRestartsTheIdleCloseAndSilenceFailsIt) {
    VoteRig v;
    v.rig.say(v.a, v.peers, "/vote map cave");
    ASSERT_TRUE(v.rig.host.voteRunning());

    v.idle(k_idle_close_ticks / 2);
    v.hostSays("/n");
    ASSERT_TRUE(v.rig.host.voteRunning());

    // Past the idle close counted from the call, short of it counted from the ballot.
    v.idle(k_idle_close_ticks * 3 / 4);
    EXPECT_TRUE(v.rig.host.voteRunning()) << "the ballot did not restart the idle close";

    v.idle(k_idle_close_ticks / 2);
    ASSERT_EQ(v.rig.host.joinerCount(), 2u) << "test setup: a joiner timed out";
    EXPECT_FALSE(v.rig.host.voteRunning());
    EXPECT_TRUE(v.rig.host.takePendingCommands().empty());
    EXPECT_FALSE(v.rig.host.pendingMapSwitch().has_value()) << "a failed vote held a map switch";
    EXPECT_TRUE(heard(v.b, "vote failed: map cave (" + modeText(ModeKind::k_tdm) + ")"));
}

// Only a voter's first ballot restarts the idle close: the caller flipping its ballot every
// second, past the poll gate, does not keep the vote open.
TEST(GameHostVoteTest, ReCastBallotsDoNotKeepAVoteOpenPastTheIdleClose) {
    VoteRig v;
    v.rig.say(v.a, v.peers, "/vote map cave");
    ASSERT_TRUE(v.rig.host.voteRunning());

    int const step_ticks = static_cast<int>(k_poll_action_min_interval_ns / k_physics_tick_ns) + 1;
    int elapsed = 6;
    bool yes = false;
    while (elapsed + step_ticks + 6 < k_idle_close_ticks) {
        v.idle(step_ticks);
        v.rig.say(v.a, v.peers, yes ? "/y" : "/n");
        elapsed += step_ticks + 6;
        yes = !yes;
    }
    ASSERT_TRUE(v.rig.host.voteRunning());
    EXPECT_TRUE(heard(v.b, v.name(v.a.agent_id) + " votes no: 0/2 yes, 1 no"));
    EXPECT_TRUE(heard(v.b, v.name(v.a.agent_id) + " votes yes: 1/2 yes, 0 no"));

    v.idle(k_idle_close_ticks - elapsed + 6);
    ASSERT_EQ(v.rig.host.joinerCount(), 2u) << "test setup: a joiner timed out";
    EXPECT_FALSE(v.rig.host.voteRunning()) << "re-cast ballots held the vote open";
    EXPECT_TRUE(heard(v.b, "vote failed: map cave (" + modeText(ModeKind::k_tdm) + ")"));
}

// The host calls between ticks, so the call time is exact: the vote is still open after
// k_idle_close_ticks - 1 ticks and fails on the next one.
TEST(GameHostVoteTest, ASilentVoteFailsOnTheIdleCloseTickNotOneEarlier) {
    VoteRig v;
    v.rig.host.postLocalChat(ChatScope::k_all, "/vote map cave");
    ASSERT_TRUE(v.rig.host.voteRunning());
    v.idle(k_idle_close_ticks - 1);
    ASSERT_EQ(v.rig.host.joinerCount(), 2u) << "test setup: a joiner timed out";
    EXPECT_TRUE(v.rig.host.voteRunning()) << "closed before the idle close";
    v.idle(1);
    EXPECT_FALSE(v.rig.host.voteRunning()) << "still open on the idle close tick";
    EXPECT_TRUE(heard(v.a, "vote failed: map cave (" + modeText(ModeKind::k_tdm) + ")"));
}

TEST(GameHostVoteTest, ASecondCallIsRefusedPrivatelyAndLeavesTheRunningVote) {
    VoteRig v;
    v.rig.say(v.a, v.peers, "/vote map drop");
    ASSERT_TRUE(v.rig.host.voteRunning());
    std::string const running = "a vote is running: map drop (" + modeText(ModeKind::k_tdm) + ")";

    v.rig.host.postLocalChat(ChatScope::k_all, "/vote map cave");
    EXPECT_TRUE(serverLineIn(v.rig.host.takeLocalChat(), running));
    v.rig.pump(v.peers, 4);
    EXPECT_FALSE(heard(v.b, running));
    EXPECT_TRUE(v.rig.host.voteRunning());
    EXPECT_TRUE(v.rig.host.takePendingCommands().empty());

    v.rig.say(v.b, v.peers, "/y");
    runOutMapSwitchHold(v.rig.host);
    std::vector<PendingCommand> const pending = v.rig.host.takePendingCommands();
    ASSERT_EQ(pending.size(), 1u);
    EXPECT_EQ(pending[0].from_agent, v.a.agent_id);
    ASSERT_TRUE(std::holds_alternative<ChangeMapCommand>(pending[0].command));
    EXPECT_EQ(std::get<ChangeMapCommand>(pending[0].command).stem, "drop");
}

TEST(GameHostVoteTest, ABallotWithoutAVoteIsAnsweredPrivately) {
    VoteRig v;
    v.rig.host.postLocalChat(ChatScope::k_all, "/y");
    EXPECT_TRUE(serverLineIn(v.rig.host.takeLocalChat(), "no vote is running"));
    v.rig.say(v.a, v.peers, "/no");
    EXPECT_TRUE(heard(v.a, "no vote is running"));
    EXPECT_FALSE(heard(v.b, "no vote is running"));
    EXPECT_FALSE(v.rig.host.voteRunning());
    EXPECT_TRUE(v.rig.host.takePendingCommands().empty());
}

TEST(GameHostVoteTest, AMapChangeCancelsTheRunningVote) {
    VoteRig v;
    v.rig.say(v.a, v.peers, "/vote map drop");
    ASSERT_TRUE(v.rig.host.voteRunning());
    (void)v.rig.host.takeLocalChat();

    v.rig.host.changeMap("flat", makeFlatMap(), egoWorld());
    EXPECT_FALSE(v.rig.host.voteRunning());
    std::string const cancelled = "vote cancelled: map drop (" + modeText(ModeKind::k_tdm) + ")";
    EXPECT_TRUE(serverLineIn(v.rig.host.takeLocalChat(), cancelled));
    v.rig.pump(v.peers, 6);
    EXPECT_TRUE(heard(v.a, cancelled));
    EXPECT_TRUE(heard(v.b, cancelled));
    EXPECT_TRUE(v.rig.host.takePendingCommands().empty());
    EXPECT_FALSE(v.rig.host.pendingMapSwitch().has_value()) << "a cancelled vote held a switch";
}

TEST(GameHostVoteTest, ALeaversBallotStopsCountingAndNeededShrinks) {
    VoteRig v;
    Peer c{&v.rig.link.addClient()};
    std::vector<Peer*> const all = {&v.a, &v.b, &c};
    v.peers = all;
    v.rig.join(c, all, "charlie", 1);
    ASSERT_NE(c.agent_id, k_unspawned_agent_id);

    // Four humans: needed 3.
    v.rig.say(v.a, all, "/vote map cave");
    v.rig.say(v.b, v.peers, "/y");
    ASSERT_TRUE(v.rig.host.voteRunning()) << "2 of 4 passed";

    // bravo leaves: three humans, needed 2, and only alpha's yes still counts.
    ASSERT_TRUE(v.rig.host.kickAgent(v.b.agent_id));
    v.peers = {&v.a, &c};
    v.rig.pump(v.peers, 4);
    EXPECT_TRUE(v.rig.host.voteRunning()) << "the leaver's yes still counted";

    v.rig.host.postLocalChat(ChatScope::k_all, "/y");
    EXPECT_FALSE(v.rig.host.voteRunning());
    std::vector<ChatLine> const local = v.rig.host.takeLocalChat();
    EXPECT_TRUE(serverLineIn(local, v.name(k_ego_agent_id) + " votes yes: 2/2 yes, 0 no"));
    runOutMapSwitchHold(v.rig.host);
    std::vector<PendingCommand> const pending = v.rig.host.takePendingCommands();
    ASSERT_EQ(pending.size(), 1u);
    EXPECT_EQ(pending[0].from_agent, v.a.agent_id);
}

// The plan's scenario: a joiner calls a map-and-mode vote, the other joiner's yes passes it, and
// the session thread receives the /force map twin from the caller.
TEST(GameHostVoteTest, SmokeAJoinersMapVotePassesOnTheSecondYes) {
    VoteRig v;
    v.rig.say(v.a, v.peers, "/vote map drop ctf");
    ASSERT_TRUE(v.rig.host.voteRunning());
    EXPECT_TRUE(v.rig.host.takePendingCommands().empty());

    v.rig.say(v.b, v.peers, "/y");
    EXPECT_FALSE(v.rig.host.voteRunning());
    std::string const question = "map drop (" + modeText(ModeKind::k_ctf) + ")";
    std::string const ballot = v.name(v.b.agent_id) + " votes yes: 2/2 yes, 0 no";
    std::vector<ChatLine> const local = v.rig.host.takeLocalChat();
    EXPECT_TRUE(serverLineIn(local, ballot)) << ballot;
    EXPECT_TRUE(serverLineIn(local, "vote passed: " + question));
    v.rig.pump(v.peers, 4);
    for (Peer const* peer : v.peers) {
        EXPECT_TRUE(heard(*peer, ballot)) << ballot;
        EXPECT_TRUE(heard(*peer, "vote passed: " + question));
    }

    runOutMapSwitchHold(v.rig.host);
    std::vector<PendingCommand> const pending = v.rig.host.takePendingCommands();
    ASSERT_EQ(pending.size(), 1u);
    EXPECT_EQ(pending[0].from_agent, v.a.agent_id);
    ASSERT_TRUE(std::holds_alternative<ChangeMapCommand>(pending[0].command));
    ChangeMapCommand const& change = std::get<ChangeMapCommand>(pending[0].command);
    EXPECT_EQ(change.stem, "drop");
    EXPECT_EQ(change.mode, ModeKind::k_ctf);
}

// --- admin rights -------------------------------------------------------------------------------

std::string const k_force_needs_admin = "/force needs admin: /admin <password>";

std::size_t countHeard(Peer const& peer, std::string const& text) {
    return static_cast<std::size_t>(
        std::count_if(peer.chat.begin(), peer.chat.end(), [&](ChatLine const& l) {
            return l.from_agent == k_server_chat_agent_id && l.text == text;
        }));
}

// A changed ballot inside k_poll_action_min_interval_ns of the last counted one is dropped by
// the gate /y and /n share with k_poll_action; an unchanged ballot is dropped at any time.
TEST(GameHostVoteTest, ChatBallotsSkipAnUnchangedBallotAndShareThePollGate) {
    VoteRig v;
    v.rig.say(v.a, v.peers, "/vote map drop");
    ASSERT_TRUE(v.rig.host.voteRunning());
    std::string const no_line = v.name(v.b.agent_id) + " votes no: 1/2 yes, 1 no";
    v.rig.say(v.b, v.peers, "/n");
    EXPECT_EQ(countHeard(v.a, no_line), 1u);
    v.rig.say(v.b, v.peers, "/y");
    EXPECT_TRUE(v.rig.host.voteRunning()) << "a ballot inside the poll interval counted";

    v.idle(static_cast<int>(k_poll_action_min_interval_ns / k_physics_tick_ns));
    v.rig.say(v.b, v.peers, "/no");
    EXPECT_EQ(countHeard(v.a, no_line), 1u) << "an unchanged ballot was broadcast again";
    v.rig.say(v.b, v.peers, "/y");
    EXPECT_FALSE(v.rig.host.voteRunning());
    EXPECT_TRUE(heard(v.a, "vote passed: map drop (" + modeText(ModeKind::k_tdm) + ")"));
}

// After its vote fails, the caller may not call again for k_vote_call_cooldown_ns; another
// player may.
TEST(GameHostVoteTest, AFailedVoteHoldsItsCallerOffTheNextCall) {
    VoteRig v;
    v.rig.say(v.a, v.peers, "/vote map cave");
    v.hostSays("/n");
    v.rig.say(v.b, v.peers, "/no");
    ASSERT_FALSE(v.rig.host.voteRunning());

    v.rig.say(v.a, v.peers, "/vote map drop");
    EXPECT_FALSE(v.rig.host.voteRunning());
    std::string const blocked =
        "vote call blocked, wait " +
        std::to_string((k_vote_call_cooldown_ns + 999'999'999) / 1'000'000'000) + " s";
    EXPECT_TRUE(heard(v.a, blocked));
    EXPECT_FALSE(heard(v.b, blocked));

    v.idle(static_cast<int>(k_vote_call_cooldown_ns / k_physics_tick_ns));
    v.rig.say(v.a, v.peers, "/vote map drop");
    EXPECT_TRUE(v.rig.host.voteRunning());
}

// A passed vote leaves its caller free to call the next one at once.
TEST(GameHostVoteTest, APassedVoteLeavesNoCooldown) {
    VoteRig v;
    v.rig.say(v.a, v.peers, "/vote map cave");
    v.rig.say(v.b, v.peers, "/y");
    ASSERT_FALSE(v.rig.host.voteRunning());
    v.rig.say(v.a, v.peers, "/vote restart");
    EXPECT_TRUE(v.rig.host.voteRunning());
}

// /admin attempts past k_admin_login_attempts in the window are refused unread, even with the
// right password; once the window has passed, the login works.
TEST(GameHostAdminTest, AdminAttemptsAreLimitedPerWindow) {
    VoteRig v;
    v.rig.host.setAdminPassword("pw");
    for (std::size_t i = 0; i < k_admin_login_attempts; ++i) v.rig.say(v.a, v.peers, "/admin x");
    EXPECT_EQ(countHeard(v.a, "wrong admin password"), k_admin_login_attempts);
    v.rig.say(v.a, v.peers, "/admin pw");
    EXPECT_FALSE(v.rig.host.isAdmin(v.a.agent_id));
    std::string const refused =
        "too many admin attempts, wait " +
        std::to_string((k_admin_login_window_ns + 999'999'999) / 1'000'000'000) + " s";
    EXPECT_TRUE(heard(v.a, refused));
    EXPECT_FALSE(heard(v.b, refused));

    v.idle(static_cast<int>(k_admin_login_window_ns / k_physics_tick_ns));
    v.rig.say(v.a, v.peers, "/admin pw");
    EXPECT_TRUE(v.rig.host.isAdmin(v.a.agent_id));
}

TEST(GameHostAdminTest, TheRightPasswordMakesAJoinerAdminAndTellsEveryone) {
    VoteRig v;
    v.rig.host.setAdminPassword("pw");
    v.rig.say(v.a, v.peers, "/admin pw");
    EXPECT_TRUE(v.rig.host.isAdmin(v.a.agent_id));
    EXPECT_FALSE(v.rig.host.isAdmin(v.b.agent_id));
    std::string const line = v.name(v.a.agent_id) + " is admin";
    EXPECT_TRUE(heard(v.a, line)) << line;
    EXPECT_TRUE(heard(v.b, line)) << line;
    EXPECT_TRUE(serverLineIn(v.rig.host.takeLocalChat(), line)) << line;
    EXPECT_TRUE(v.rig.host.takePendingCommands().empty()) << "a grant is never queued";
}

TEST(GameHostAdminTest, AWrongPasswordIsAnsweredPrivatelyAndChangesNothing) {
    VoteRig v;
    v.rig.host.setAdminPassword("pw");
    v.rig.say(v.a, v.peers, "/admin nope");
    EXPECT_FALSE(v.rig.host.isAdmin(v.a.agent_id));
    EXPECT_TRUE(heard(v.a, "wrong admin password"));
    EXPECT_FALSE(heard(v.b, "wrong admin password"));
    v.rig.say(v.a, v.peers, "/admin PW");
    EXPECT_FALSE(v.rig.host.isAdmin(v.a.agent_id)) << "the password is case-sensitive";
}

TEST(GameHostAdminTest, WithoutAPasswordTheLoginIsOff) {
    VoteRig v;
    v.rig.say(v.a, v.peers, "/admin pw");
    EXPECT_FALSE(v.rig.host.isAdmin(v.a.agent_id));
    EXPECT_TRUE(heard(v.a, "admin login is off"));
}

TEST(GameHostAdminTest, AdminEndsWithTheJoinersNextHello) {
    VoteRig v;
    v.rig.host.setAdminPassword("pw");
    v.rig.say(v.a, v.peers, "/admin pw");
    ASSERT_TRUE(v.rig.host.isAdmin(v.a.agent_id));
    v.idle(static_cast<int>(k_hello_repeat_min_ticks));
    std::uint64_t const before = v.a.agent_id;
    v.a.agent_id = k_unspawned_agent_id;
    v.a.wants_body = true;
    v.a.stream.reset(1);
    v.rig.join(v.a, v.peers, "", std::nullopt, 1);
    EXPECT_FALSE(v.rig.host.isAdmin(before));
    EXPECT_FALSE(v.rig.host.isAdmin(v.a.agent_id));
}

TEST(GameHostAdminTest, AdminEndsWithTheJoinersRelease) {
    VoteRig v;
    v.rig.host.setAdminPassword("pw");
    v.rig.say(v.a, v.peers, "/admin pw");
    ASSERT_TRUE(v.rig.host.isAdmin(v.a.agent_id));
    ASSERT_TRUE(v.rig.host.kickAgent(v.a.agent_id));
    v.peers = {&v.b};
    v.rig.pump(v.peers, 4);
    EXPECT_FALSE(v.rig.host.isAdmin(v.a.agent_id));
}

TEST(GameHostAdminTest, TheEgoBotsAndUnknownIdsAreNeverAdmin) {
    Rig rig(egoAndBotWorld());
    rig.host.setAdminPassword("pw");
    rig.host.postLocalChat(ChatScope::k_all, "/admin pw");
    EXPECT_TRUE(serverLineIn(rig.host.takeLocalChat(), "you are the host"));
    EXPECT_FALSE(rig.host.isAdmin(k_ego_agent_id));
    EXPECT_FALSE(rig.host.isAdmin(k_bot_id));
    EXPECT_FALSE(rig.host.isAdmin(424242));
}

TEST(GameHostAdminTest, TheHostGrantsAJoinerByNameAndCommandPlayersMirrorsIt) {
    VoteRig v;
    v.hostSays("/force admin alpha");
    EXPECT_TRUE(v.rig.host.isAdmin(v.a.agent_id));
    EXPECT_TRUE(heard(v.b, "alpha is admin"));
    for (CommandPlayer const& p : v.rig.host.commandPlayers()) {
        EXPECT_EQ(p.is_admin, v.rig.host.isAdmin(p.agent_id)) << p.name;
    }
    EXPECT_TRUE(v.rig.player(v.a.agent_id)->is_admin);
    EXPECT_FALSE(v.rig.player(v.b.agent_id)->is_admin);
    EXPECT_FALSE(v.rig.player(k_ego_agent_id)->is_admin);
}

TEST(GameHostAdminTest, AJoinersForceRunsOnlyAfterTheGrant) {
    VoteRig v;
    v.rig.say(v.a, v.peers, "/force restart");
    EXPECT_TRUE(heard(v.a, k_force_needs_admin));
    EXPECT_FALSE(heard(v.b, k_force_needs_admin));
    EXPECT_TRUE(v.rig.host.takePendingCommands().empty());

    v.hostSays("/force admin " + std::to_string(v.a.agent_id));
    v.rig.say(v.a, v.peers, "/force restart");
    std::vector<PendingCommand> const pending = v.rig.host.takePendingCommands();
    ASSERT_EQ(pending.size(), 1u);
    EXPECT_EQ(pending[0].from_agent, v.a.agent_id);
    EXPECT_TRUE(std::holds_alternative<RestartCommand>(pending[0].command));
}

TEST(GameHostAdminTest, AJoinerTypingAChangeCommandBareIsToldToVoteOrForce) {
    VoteRig v;
    v.rig.say(v.a, v.peers, "/restart");
    EXPECT_TRUE(heard(v.a, "use /vote restart or, as admin, /force restart"));
    EXPECT_TRUE(v.rig.host.takePendingCommands().empty());
}

TEST(GameHostAdminTest, TheHostTypesAChangeCommandBare) {
    Rig rig(egoWorld());
    rig.host.postLocalChat(ChatScope::k_all, "/restart");
    std::vector<PendingCommand> const pending = rig.host.takePendingCommands();
    ASSERT_EQ(pending.size(), 1u);
    EXPECT_EQ(pending[0].from_agent, k_ego_agent_id);
    EXPECT_TRUE(std::holds_alternative<RestartCommand>(pending[0].command));
}

TEST(GameHostVoteTest, PassedModeAndRestartVotesQueueTheirCommands) {
    for (std::string const line : {"/vote mode ffa", "/vote restart"}) {
        Rig rig(egoAndBotWorld());
        rig.host.configureServerInfo("s", "flat", 8, /*local_player_is_playing=*/true);
        rig.host.setModeRules(rulesFor(ModeKind::k_tdm));
        rig.host.postLocalChat(ChatScope::k_all, line);
        EXPECT_FALSE(rig.host.voteRunning()) << line;
        runOutMapSwitchHold(rig.host);
        std::vector<PendingCommand> const pending = rig.host.takePendingCommands();
        ASSERT_EQ(pending.size(), 1u) << line;
        EXPECT_EQ(pending[0].from_agent, k_ego_agent_id);
        if (line == "/vote restart") {
            EXPECT_TRUE(std::holds_alternative<RestartCommand>(pending[0].command));
        } else {
            ASSERT_TRUE(std::holds_alternative<SetModeCommand>(pending[0].command));
            EXPECT_EQ(std::get<SetModeCommand>(pending[0].command).kind, ModeKind::k_ffa);
        }
    }
}

// The plan's scenario: a joiner's /force is refused until the host makes it admin, after which it
// reaches the session thread; /list players shows the joiner's number.
TEST(GameHostAdminTest, SmokeAHostGrantedAdminForcesARestartAndFindsItsNumber) {
    VoteRig v;
    v.rig.say(v.a, v.peers, "/force restart");
    EXPECT_TRUE(heard(v.a, k_force_needs_admin));
    EXPECT_TRUE(v.rig.host.takePendingCommands().empty());

    std::string const name = v.name(v.a.agent_id);
    v.hostSays("/force admin " + name);
    for (Peer const* peer : v.peers) EXPECT_TRUE(heard(*peer, name + " is admin"));

    v.rig.say(v.a, v.peers, "/force restart");
    std::vector<PendingCommand> const pending = v.rig.host.takePendingCommands();
    ASSERT_EQ(pending.size(), 1u);
    EXPECT_EQ(pending[0].from_agent, v.a.agent_id);
    EXPECT_TRUE(std::holds_alternative<RestartCommand>(pending[0].command));

    v.rig.say(v.a, v.peers, "/list players");
    std::string const entry = "#" + std::to_string(v.a.agent_id) + " " + name;
    EXPECT_TRUE(std::any_of(v.a.chat.begin(), v.a.chat.end(), [&](ChatLine const& l) {
        return l.from_agent == k_server_chat_agent_id && l.text.starts_with("players: ") &&
               l.text.find(entry) != std::string::npos;
    })) << entry;
}

// --- kickban and mute -------------------------------------------------------------------------

constexpr std::uint64_t k_alpha_uid = 1001;
constexpr std::uint64_t k_bravo_uid = 2002;

void announce(Peer& peer, std::string const& name, std::uint64_t uid) {
    peer.link->send(
        encodePlayerInfo(AgentIdentity{.name = name, .body_color = {1, 2, 3, 255}, .uid = uid}));
}

// VoteRig with alpha and bravo announcing their uids.
struct ModRig : VoteRig {
    ModRig() {
        announce(a, "alpha", k_alpha_uid);
        announce(b, "bravo", k_bravo_uid);
        rig.pump(peers, 6);
        (void)rig.host.takeLocalChat();
    }
};

bool chatFrom(std::vector<ChatLine> const& lines, std::uint64_t from, std::string const& text) {
    return std::any_of(lines.begin(), lines.end(),
                       [&](ChatLine const& l) { return l.from_agent == from && l.text == text; });
}

// A fresh peer that says Hello, takes a body on team 1 and then announces `uid`.
void joinAs(Rig& rig, Peer& peer, std::vector<Peer*> const& everyone, std::uint64_t uid) {
    rig.join(peer, everyone, "", 1);
    announce(peer, "again", uid);
    rig.pump(everyone, 6);
}

TEST(GameHostKickBanTest, AJoinerWithAUidIsKickedAndItsUidBanned) {
    ModRig v;
    EXPECT_FALSE(v.rig.host.isBanned(k_alpha_uid));
    EXPECT_EQ(v.rig.host.kickBan(v.a.agent_id), GameHost::KickBanResult::k_banned);
    EXPECT_TRUE(v.rig.host.isBanned(k_alpha_uid));
    EXPECT_FALSE(v.rig.host.isBanned(k_bravo_uid));
    v.rig.pump(v.peers, 3);
    ASSERT_FALSE(v.a.refusals.empty());
    EXPECT_EQ(v.a.refusals.front(), JoinRefusalReason::k_kicked);
    EXPECT_EQ(v.rig.host.joinerCount(), 1u);
    EXPECT_FALSE(v.rig.player(v.a.agent_id).has_value());
}

TEST(GameHostKickBanTest, AJoinerWithoutIdentityOrWithUidZeroIsKickedButNothingBanned) {
    Rig rig(egoWorld());
    Peer a{&rig.link.client()};
    Peer b{&rig.link.addClient()};
    rig.join(a, {&a, &b});
    rig.join(b, {&a, &b}, "zero");  // identity with uid 0
    EXPECT_EQ(rig.host.kickBan(a.agent_id), GameHost::KickBanResult::k_kicked);
    EXPECT_EQ(rig.host.kickBan(b.agent_id), GameHost::KickBanResult::k_kicked);
    rig.pump({&a, &b}, 3);
    EXPECT_EQ(rig.host.joinerCount(), 0u);
    EXPECT_FALSE(a.refusals.empty());
    EXPECT_FALSE(b.refusals.empty());
    EXPECT_FALSE(rig.host.isBanned(0));
}

TEST(GameHostKickBanTest, ABotTheEgoAndAnUnknownIdAreGoneAndNothingChanges) {
    Rig rig(egoAndBotWorld());
    std::size_t const agents = rig.host.state().agents.size();
    EXPECT_EQ(rig.host.kickBan(k_bot_id), GameHost::KickBanResult::k_gone);
    EXPECT_EQ(rig.host.kickBan(k_ego_agent_id), GameHost::KickBanResult::k_gone);
    EXPECT_EQ(rig.host.kickBan(424242), GameHost::KickBanResult::k_gone);
    EXPECT_EQ(rig.host.state().agents.size(), agents);
    EXPECT_TRUE(hasAgent(rig.host.state(), k_bot_id));
}

TEST(GameHostKickBanTest, UidZeroIsNeverBanned) {
    Rig rig(egoWorld());
    EXPECT_FALSE(rig.host.isBanned(0));
}

TEST(GameHostKickBanTest, ANewPeerAnnouncingABannedUidIsRefusedAndReleased) {
    ModRig v;
    ASSERT_EQ(v.rig.host.kickBan(v.a.agent_id), GameHost::KickBanResult::k_banned);
    v.peers = {&v.b};
    v.rig.pump(v.peers, 3);

    Peer c{&v.rig.link.addClient()};
    std::vector<Peer*> const all = {&v.b, &c};
    joinAs(v.rig, c, all, k_alpha_uid);
    ASSERT_NE(c.agent_id, k_unspawned_agent_id) << "test setup: the fresh peer never spawned";
    ASSERT_FALSE(c.refusals.empty()) << "the banned uid was let in";
    EXPECT_EQ(c.refusals.front(), JoinRefusalReason::k_kicked);
    EXPECT_FALSE(v.rig.player(c.agent_id).has_value());
    EXPECT_EQ(v.rig.host.joinerCount(), 1u);
    EXPECT_TRUE(v.b.refusals.empty());
}

TEST(GameHostKickBanTest, ANewPeerWithAnotherUidIsAdmitted) {
    ModRig v;
    ASSERT_EQ(v.rig.host.kickBan(v.a.agent_id), GameHost::KickBanResult::k_banned);
    Peer c{&v.rig.link.addClient()};
    std::vector<Peer*> const all = {&v.b, &c};
    joinAs(v.rig, c, all, 3003);
    EXPECT_TRUE(c.refusals.empty());
    EXPECT_TRUE(v.rig.player(c.agent_id).has_value());
}

TEST(GameHostMuteTest, MutingAJoinerWithAUidIsAnnouncedOnceAndListed) {
    ModRig v;
    std::string const line = v.name(v.a.agent_id) + " is muted";
    EXPECT_TRUE(v.rig.host.setMuted(v.a.agent_id, true));
    EXPECT_TRUE(v.rig.host.isMuted(v.a.agent_id));
    EXPECT_FALSE(v.rig.host.isMuted(v.b.agent_id));
    EXPECT_TRUE(v.rig.player(v.a.agent_id)->is_muted);
    EXPECT_FALSE(v.rig.player(v.b.agent_id)->is_muted);
    EXPECT_FALSE(v.rig.host.setMuted(v.a.agent_id, true)) << "a double mute changed state";
    std::vector<ChatLine> const local = v.rig.host.takeLocalChat();
    EXPECT_EQ(std::count_if(local.begin(), local.end(),
                            [&](ChatLine const& l) {
                                return l.from_agent == k_server_chat_agent_id && l.text == line;
                            }),
              1);
    v.rig.pump(v.peers, 4);
    EXPECT_TRUE(heard(v.a, line));
    EXPECT_TRUE(heard(v.b, line));
}

TEST(GameHostMuteTest, UnmutingRestoresAndIsAnnounced) {
    ModRig v;
    EXPECT_FALSE(v.rig.host.setMuted(v.a.agent_id, false)) << "unmute of a not-muted joiner";
    ASSERT_TRUE(v.rig.host.setMuted(v.a.agent_id, true));
    EXPECT_TRUE(v.rig.host.setMuted(v.a.agent_id, false));
    EXPECT_FALSE(v.rig.host.isMuted(v.a.agent_id));
    v.rig.pump(v.peers, 4);
    EXPECT_TRUE(heard(v.b, v.name(v.a.agent_id) + " is unmuted"));
}

TEST(GameHostMuteTest, AJoinerWithoutAUidIsMutedByItsAgentId) {
    VoteRig v;  // alpha and bravo announce names with uid 0
    EXPECT_TRUE(v.rig.host.setMuted(v.a.agent_id, true));
    EXPECT_TRUE(v.rig.host.isMuted(v.a.agent_id));
    EXPECT_FALSE(v.rig.host.isMuted(v.b.agent_id)) << "two uid-less joiners share a key";
    EXPECT_TRUE(v.rig.host.setMuted(v.a.agent_id, false));
    EXPECT_FALSE(v.rig.host.isMuted(v.a.agent_id));
}

TEST(GameHostMuteTest, TheEgoBotsAndUnknownIdsAreNeverMutedAndNothingIsSaid) {
    Rig rig(egoAndBotWorld());
    rig.host.configureServerInfo("s", "flat", 8, /*local_player_is_playing=*/true);
    (void)rig.host.takeLocalChat();
    for (std::uint64_t id : {k_ego_agent_id, k_bot_id, std::uint64_t{424242}}) {
        EXPECT_FALSE(rig.host.setMuted(id, true)) << id;
        EXPECT_FALSE(rig.host.isMuted(id)) << id;
    }
    std::vector<ChatLine> const local = rig.host.takeLocalChat();
    EXPECT_TRUE(std::none_of(local.begin(), local.end(),
                             [](ChatLine const& l) { return l.text.ends_with(" is muted"); }));
}

TEST(GameHostMuteTest, AMutedUidStaysMutedThroughAReconnectOnANewPeer) {
    ModRig v;
    ASSERT_TRUE(v.rig.host.setMuted(v.a.agent_id, true));
    ASSERT_TRUE(v.rig.host.kickAgent(v.a.agent_id));
    v.peers = {&v.b};
    v.rig.pump(v.peers, 3);

    Peer c{&v.rig.link.addClient()};
    std::vector<Peer*> const all = {&v.b, &c};
    joinAs(v.rig, c, all, k_alpha_uid);
    ASSERT_NE(c.agent_id, k_unspawned_agent_id);
    EXPECT_TRUE(v.rig.host.isMuted(c.agent_id));
}

TEST(GameHostMuteTest, AMutedJoinersLineReachesNobodyAndItIsToldSo) {
    ModRig v;
    v.sayLater(v.b, "before");  // routed: the backlog control
    ASSERT_TRUE(v.rig.host.setMuted(v.a.agent_id, true));
    (void)v.rig.host.takeLocalChat();
    v.sayLater(v.a, "hush");
    EXPECT_FALSE(chatFrom(v.b.chat, v.a.agent_id, "hush"));
    EXPECT_FALSE(chatFrom(v.rig.host.takeLocalChat(), v.a.agent_id, "hush"));
    EXPECT_TRUE(heard(v.a, "you are muted"));
    EXPECT_FALSE(heard(v.b, "you are muted"));

    Peer c{&v.rig.link.addClient()};
    std::vector<Peer*> const all = {&v.a, &v.b, &c};
    v.rig.join(c, all);
    ASSERT_TRUE(chatFrom(c.chat, v.b.agent_id, "before")) << "test setup: no backlog on Hello";
    EXPECT_FALSE(chatFrom(c.chat, v.a.agent_id, "hush")) << "the muted line was kept";
}

TEST(GameHostMuteTest, AMutedJoinersCommandsStillRun) {
    ModRig v;
    ASSERT_TRUE(v.rig.host.setMuted(v.a.agent_id, true));
    v.rig.say(v.a, v.peers, "/list players");
    EXPECT_TRUE(std::any_of(v.a.chat.begin(), v.a.chat.end(), [](ChatLine const& l) {
        return l.from_agent == k_server_chat_agent_id && l.text.starts_with("players: ");
    }));
    EXPECT_FALSE(heard(v.a, "you are muted"));
}

TEST(GameHostMuteTest, AMutedSpeakersVoiceCallReachesNobodyAndUsesNoBudget) {
    ModRig v;
    ASSERT_TRUE(v.rig.host.setMuted(v.a.agent_id, true));
    (void)v.rig.host.takeLocalVoiceLines();
    for (std::size_t i = 0; i < k_voice_rate_max_lines + 1; ++i) {
        v.rig.host.routeVoiceCall(v.a.agent_id, VoiceCall{});
    }
    v.rig.pump(v.peers, 4);
    EXPECT_TRUE(v.rig.host.takeLocalVoiceLines().empty());
    EXPECT_TRUE(v.b.voice.empty());
    EXPECT_TRUE(v.a.voice.empty());
    EXPECT_TRUE(heard(v.a, "you are muted"));
    EXPECT_FALSE(heard(v.b, "you are muted"));

    ASSERT_TRUE(v.rig.host.setMuted(v.a.agent_id, false));
    v.rig.host.routeVoiceCall(v.a.agent_id, VoiceCall{});
    v.rig.pump(v.peers, 4);
    EXPECT_EQ(v.b.voice.size(), 1u) << "unmuted call not routed, or the muted calls used budget";
}

TEST(GameHostMuteTest, TheHostsOwnLinesAndVoiceAreNeverHeldBack) {
    ModRig v;
    v.hostSays("all clear");
    EXPECT_TRUE(chatFrom(v.b.chat, k_ego_agent_id, "all clear"));
    v.rig.host.postLocalVoiceCall(VoiceCall{});
    v.rig.pump(v.peers, 4);
    EXPECT_EQ(v.b.voice.size(), 1u);
    EXPECT_FALSE(v.rig.host.isMuted(k_ego_agent_id));
}

TEST(GameHostMuteTest, PassedKickbanAndMuteVotesQueueTheirCommands) {
    ModRig v;
    v.rig.say(v.a, v.peers, "/vote mute bravo");
    v.hostSays("/y");
    std::vector<PendingCommand> const mute = v.rig.host.takePendingCommands();
    ASSERT_EQ(mute.size(), 1u);
    ASSERT_TRUE(std::holds_alternative<MuteCommand>(mute[0].command));
    EXPECT_EQ(std::get<MuteCommand>(mute[0].command).agent_id, v.b.agent_id);
    EXPECT_TRUE(std::get<MuteCommand>(mute[0].command).muted);

    v.rig.say(v.a, v.peers, "/vote kickban bravo");
    v.hostSays("/y");
    std::vector<PendingCommand> const kickban = v.rig.host.takePendingCommands();
    ASSERT_EQ(kickban.size(), 1u);
    ASSERT_TRUE(std::holds_alternative<KickBanCommand>(kickban[0].command));
    EXPECT_EQ(std::get<KickBanCommand>(kickban[0].command).agent_id, v.b.agent_id);
}

// --- chat cooldown: commands skip it, a uid keeps it ------------------------------------------

constexpr char const* k_wait_prefix = "chat blocked, wait ";

// Queues `text` on `peer`'s reliable stream; it reaches the host on the next pump.
void queueLine(Peer& peer, std::string const& text) {
    peer.stream.send(encodeChat(ChatMessage{ChatScope::k_all, text}));
}

bool drewWaitLine(Peer const& peer) {
    return std::any_of(peer.chat.begin(), peer.chat.end(), [](ChatLine const& l) {
        return l.from_agent == k_server_chat_agent_id && l.text.starts_with(k_wait_prefix);
    });
}

int ticksCovering(std::int64_t ns) { return static_cast<int>(ns / k_physics_tick_ns) + 1; }

// Builds `peer`'s cooldown up past its base: each rated line lands just after the last silence,
// inside the window, so each one doubles it (world/chat_rate.hpp). Returns the silence after the
// last line, as a lower bound.
std::int64_t lengthenCooldown(VoteRig& v, Peer& peer, int lines) {
    std::int64_t silence = k_chat_base_cooldown_ns;
    for (int i = 0; i < lines; ++i) {
        queueLine(peer, "line " + std::to_string(i));
        v.rig.pump(v.peers, 1);
        if (i + 1 < lines) {
            v.idle(ticksCovering(silence));
            silence *= 2;
        }
    }
    return silence;
}

TEST(GameHostChatCooldownTest, ACommandRightAfterAChatLineIsAnswered) {
    VoteRig v;
    queueLine(v.a, "hi");
    v.rig.pump(v.peers, 1);
    queueLine(v.a, "/y");
    v.rig.pump(v.peers, 6);
    EXPECT_TRUE(chatFrom(v.b.chat, v.a.agent_id, "hi")) << "test setup: the chat line was refused";
    EXPECT_TRUE(heard(v.a, "no vote is running"));
    EXPECT_FALSE(drewWaitLine(v.a));
}

TEST(GameHostChatCooldownTest, InsideTheSilenceACommandIsAnsweredAndAChatLineIsBlocked) {
    VoteRig v;
    queueLine(v.a, "first");
    v.rig.pump(v.peers, 1);
    queueLine(v.a, "second");
    queueLine(v.a, "/y");
    v.rig.pump(v.peers, 6);
    EXPECT_TRUE(heard(v.a, "no vote is running"));
    EXPECT_TRUE(drewWaitLine(v.a));
    EXPECT_FALSE(chatFrom(v.b.chat, v.a.agent_id, "second"));
}

// Line A, then (optionally) ten commands spread over A's silence with the last one just past it,
// then line B one tick after that. Returns whether B was routed.
bool secondLineRouted(bool with_commands) {
    VoteRig v;
    int const silence_ticks = ticksCovering(k_chat_base_cooldown_ns);
    queueLine(v.a, "A");
    v.rig.pump(v.peers, 1);
    for (int i = 0; i < 9; ++i) {
        if (with_commands) queueLine(v.a, "/y");
        v.rig.pump(v.peers, 1);
    }
    v.rig.pump(v.peers, silence_ticks - 9);
    if (with_commands) queueLine(v.a, "/help");
    v.rig.pump(v.peers, 1);
    queueLine(v.a, "B");
    v.rig.pump(v.peers, 6);
    EXPECT_TRUE(chatFrom(v.b.chat, v.a.agent_id, "A"));
    if (with_commands) EXPECT_TRUE(heard(v.a, "no vote is running"));
    return chatFrom(v.b.chat, v.a.agent_id, "B");
}

// A uid-holder whose vote fails after it left is still held off the next call when it comes back
// under a new agent id.
TEST(GameHostVoteTest, AFailedVoteCooldownFollowsTheCallersUidAfterItLeft) {
    ModRig v;
    v.rig.say(v.a, v.peers, "/vote map cave");
    ASSERT_TRUE(v.rig.host.voteRunning());
    ASSERT_TRUE(v.rig.host.kickAgent(v.a.agent_id));
    v.peers = {&v.b};
    v.rig.pump(v.peers, 3);
    ASSERT_TRUE(v.rig.host.voteRunning()) << "test setup: leaving cancelled the vote";
    v.hostSays("/n");
    v.rig.say(v.b, v.peers, "/no");
    ASSERT_FALSE(v.rig.host.voteRunning());

    Peer c{&v.rig.link.addClient()};
    std::vector<Peer*> const all = {&v.b, &c};
    v.peers = all;
    joinAs(v.rig, c, all, k_alpha_uid);
    ASSERT_NE(c.agent_id, k_unspawned_agent_id);
    ASSERT_NE(c.agent_id, v.a.agent_id);
    v.rig.say(c, all, "/vote map drop");
    EXPECT_FALSE(v.rig.host.voteRunning()) << "the reconnect reset the vote-call cooldown";
}

TEST(GameHostChatCooldownTest, CommandsDoNotAdvanceTheCooldown) {
    bool const without = secondLineRouted(false);
    EXPECT_TRUE(without) << "test setup: B is refused even without commands";
    EXPECT_EQ(secondLineRouted(true), without);
}

// A refused uid-holder that reconnects with the same uid inside its silence is still refused.
void expectReconnectStillBlocked(bool change_map) {
    ModRig v;
    std::int64_t const silence = lengthenCooldown(v, v.a, 4);
    queueLine(v.a, "refused");
    v.rig.pump(v.peers, 3);
    ASSERT_TRUE(drewWaitLine(v.a)) << "test setup: the line inside the silence went through";

    std::int64_t const ticks_before = v.b.now_ticks;
    ASSERT_TRUE(v.rig.host.kickAgent(v.a.agent_id));
    v.peers = {&v.b};
    v.rig.pump(v.peers, 3);
    if (change_map) v.rig.host.changeMap("flat", makeFlatMap(), egoWorld());

    Peer c{&v.rig.link.addClient()};
    std::vector<Peer*> const all = {&v.b, &c};
    v.peers = all;
    joinAs(v.rig, c, all, k_alpha_uid);
    ASSERT_NE(c.agent_id, k_unspawned_agent_id);
    queueLine(c, "again");
    v.rig.pump(all, 6);
    ASSERT_LT((v.b.now_ticks - ticks_before) * k_physics_tick_ns, silence / 2)
        << "test setup: the reconnect outlasted the silence";
    EXPECT_TRUE(drewWaitLine(c)) << "the reconnect reset the cooldown";
    EXPECT_FALSE(chatFrom(v.b.chat, c.agent_id, "again"));
}

TEST(GameHostChatCooldownTest, AUidKeepsItsCooldownThroughAReconnect) {
    expectReconnectStillBlocked(false);
}

TEST(GameHostChatCooldownTest, AUidKeepsItsCooldownThroughAReconnectAcrossAMapChange) {
    expectReconnectStillBlocked(true);
}

TEST(GameHostChatCooldownTest, AJoinerWithoutAUidStartsFreshOnReconnect) {
    VoteRig v;  // uid 0
    queueLine(v.a, "first");
    v.rig.pump(v.peers, 1);
    queueLine(v.a, "refused");
    v.rig.pump(v.peers, 3);
    ASSERT_TRUE(drewWaitLine(v.a)) << "test setup: the line inside the silence went through";

    ASSERT_TRUE(v.rig.host.kickAgent(v.a.agent_id));
    v.peers = {&v.b};
    v.rig.pump(v.peers, 3);
    Peer c{&v.rig.link.addClient()};
    std::vector<Peer*> const all = {&v.b, &c};
    joinAs(v.rig, c, all, 0);
    ASSERT_NE(c.agent_id, k_unspawned_agent_id);
    queueLine(c, "fresh");
    v.rig.pump(all, 6);
    EXPECT_TRUE(chatFrom(v.b.chat, c.agent_id, "fresh"));
    EXPECT_FALSE(drewWaitLine(c));
}

TEST(GameHostChatCooldownTest, TwoConnectionsWithOneUidShareOneCooldown) {
    ModRig v;
    Peer c{&v.rig.link.addClient()};
    std::vector<Peer*> const all = {&v.a, &v.b, &c};
    v.peers = all;
    joinAs(v.rig, c, all, k_alpha_uid);
    ASSERT_NE(c.agent_id, k_unspawned_agent_id);
    ASSERT_TRUE(c.refusals.empty());

    queueLine(v.a, "from a");
    v.rig.pump(all, 1);
    queueLine(c, "from c");
    v.rig.pump(all, 6);
    EXPECT_TRUE(chatFrom(v.b.chat, v.a.agent_id, "from a"));
    EXPECT_FALSE(chatFrom(v.b.chat, c.agent_id, "from c"));
    EXPECT_TRUE(drewWaitLine(c));
}

// The plan's scenario: a joiner calls a vote, the other chats and votes yes one tick later; the
// vote passes and the voter is never told to wait.
TEST(GameHostChatCooldownTest, SmokeABallotRightAfterAChatLinePassesTheVote) {
    VoteRig v;
    v.rig.say(v.a, v.peers, "/vote map drop");
    ASSERT_TRUE(v.rig.host.voteRunning());
    queueLine(v.b, "sure");
    v.rig.pump(v.peers, 1);
    queueLine(v.b, "/y");
    v.rig.pump(v.peers, 6);
    EXPECT_TRUE(chatFrom(v.a.chat, v.b.agent_id, "sure"));
    EXPECT_FALSE(v.rig.host.voteRunning());
    EXPECT_TRUE(heard(v.a, "vote passed: map drop (" + modeText(ModeKind::k_tdm) + ")"));
    EXPECT_FALSE(drewWaitLine(v.b));
    runOutMapSwitchHold(v.rig.host);
    std::vector<PendingCommand> const pending = v.rig.host.takePendingCommands();
    ASSERT_EQ(pending.size(), 1u);
    EXPECT_TRUE(std::holds_alternative<ChangeMapCommand>(pending[0].command));
}

}  // namespace
}  // namespace unbound
