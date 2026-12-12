/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/rules/match.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/server/server_command.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/chat_rate.hpp"
#include "src/unbound/world/map_catalog.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/poll_state.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/world.hpp"

// GameHost's poll surface over the loopback link: pollStateFor, the per-joiner k_poll_state send
// rule, a joiner's k_poll_action and the host's localPollAction.
namespace unbound {
namespace {

/// \brief Ticks `host` through a held map switch, so a queued ChangeMapCommand is released.
void runOutMapSwitchHold(GameHost& host) {
    for (std::int64_t t = 0; t < k_map_switch_hold_s * 1'000'000'000LL / k_physics_tick_ns; ++t) {
        host.tick();
    }
}

// One test-side joiner: its endpoint, its reliable sub-stream and what it has received.
struct Peer {
    Channel* link = nullptr;
    ReliableStream stream;
    std::int64_t now_ticks = 0;
    std::uint64_t agent_id = k_unspawned_agent_id;
    bool wants_body = true;  // answers an unspawned Welcome with a spawn request
    std::vector<ChatLine> chat;
    std::vector<PollState> polls;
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
            switch (messageType(dg)) {
                case MessageType::k_chat_line:
                    peer.chat.push_back(decodeChatLine(dg));
                    break;
                case MessageType::k_poll_state:
                    peer.polls.push_back(decodePollState(dg));
                    break;
                case MessageType::k_welcome: {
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
        peer.stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, team}));
        for (int t = 0; t < 200 && peer.agent_id == k_unspawned_agent_id; ++t) pump(everyone);
        peer.wants_body = false;
        peer.link->send(
            encodePlayerInfo(AgentIdentity{.name = name, .body_color = {1, 2, 3, 255}}));
        pump(everyone, 6);
    }

    void say(Peer& peer, std::vector<Peer*> const& everyone, std::string const& text) {
        peer.stream.send(encodeChat(ChatMessage{ChatScope::k_all, text}));
        pump(everyone, 6);
    }

    std::string name(std::uint64_t id) const {
        for (CommandPlayer const& p : host.commandPlayers()) {
            if (p.agent_id == id) return p.name;
        }
        return {};
    }
};

bool heard(Peer const& peer, std::string const& text) {
    return std::any_of(peer.chat.begin(), peer.chat.end(), [&](ChatLine const& l) {
        return l.from_agent == k_server_chat_agent_id && l.text == text;
    });
}

bool serverLineIn(std::vector<ChatLine> const& lines, std::string const& text) {
    return std::any_of(lines.begin(), lines.end(), [&](ChatLine const& l) {
        return l.from_agent == k_server_chat_agent_id && l.text == text;
    });
}

std::size_t serverLines(std::vector<ChatLine> const& lines) {
    return static_cast<std::size_t>(std::count_if(lines.begin(), lines.end(), [](auto const& l) {
        return l.from_agent == k_server_chat_agent_id;
    }));
}

WorldState egoWorld() {
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    return initial;
}

constexpr std::uint64_t k_bot_id = 777;
constexpr std::uint64_t k_unknown_id = 4242;

ModeRules tdmRules(std::uint32_t warmup_s) {
    ModeRules rules = rulesFor(ModeKind::k_tdm);
    rules.warmup_s = warmup_s;
    return rules;
}

std::string const k_tdm = std::string(modeName(ModeKind::k_tdm));
int const k_ticks_per_s = static_cast<int>(1'000'000'000 / k_physics_tick_ns);

// A listen host ("hosty", playing) in tdm with two listed maps and two joiners, alpha on CORE and
// bravo on DEEP: three eligible humans, so a vote needs two yes. `warmup_s` 0 runs it to live.
struct PollRig {
    Rig rig;
    Peer a{&rig.link.client()};
    Peer b{&rig.link.addClient()};
    std::vector<Peer*> peers{&a, &b};

    explicit PollRig(std::uint32_t warmup_s = 0, WorldState initial = egoWorld())
        : rig(std::move(initial)) {
        rig.host.configureServerInfo("s", "flat", 8, /*local_player_is_playing=*/true);
        rig.host.setLocalIdentity(AgentIdentity{.name = "hosty", .body_color = {10, 20, 30, 255}});
        rig.host.setModeRules(tdmRules(warmup_s));
        rig.host.setMapCatalog(MapCatalog{.listed = {"cave", "drop"}, .all = {"cave", "drop"}});
        rig.join(a, peers, "alpha", 1);
        rig.join(b, peers, "bravo", 2);
        if (warmup_s == 0) {
            for (int t = 0; t < 40 && rig.host.match().phase != MatchPhase::k_live; ++t) {
                rig.pump(peers);
            }
        }
        (void)rig.host.takeLocalChat();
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
        for (Peer* peer : peers) {
            peer->polls.clear();
            peer->chat.clear();
        }
    }
};

// --- pollStateFor ------------------------------------------------------------------------------

TEST(GameHostPollStateTest, LiveWithoutAVoteIsEmpty) {
    PollRig p;
    ASSERT_EQ(p.rig.host.match().phase, MatchPhase::k_live);
    ASSERT_FALSE(p.rig.host.voteRunning());
    for (std::uint64_t const id : {k_ego_agent_id, p.a.agent_id, p.b.agent_id, k_unknown_id}) {
        EXPECT_EQ(p.rig.host.pollStateFor(id), PollState{}) << id;
    }
}

TEST(GameHostPollStateTest, AVoteShowsTheCountAndEachViewersOwnBallot) {
    WorldState initial = egoWorld();
    initial.agents.push_back(makeAgent(1500.0, 5000.0, k_bot_id, suit::SuitType::k_heavy));
    PollRig p(0, initial);
    ASSERT_EQ(p.rig.host.match().phase, MatchPhase::k_live);
    p.rig.say(p.a, p.peers, "/vote map cave");
    ASSERT_TRUE(p.rig.host.voteRunning());
    p.rig.host.postLocalChat(ChatScope::k_all, "/n");
    ASSERT_TRUE(p.rig.host.voteRunning());

    PollState const caller = p.rig.host.pollStateFor(p.a.agent_id);
    ASSERT_TRUE(caller.vote.has_value());
    EXPECT_FALSE(caller.ready.has_value());
    EXPECT_EQ(caller.vote->question, "map cave (" + k_tdm + ")");
    EXPECT_EQ(caller.vote->yes, 1);
    EXPECT_EQ(caller.vote->no, 1);
    EXPECT_EQ(caller.vote->eligible, 3) << "the host and two joiners, not the bot";
    EXPECT_EQ(caller.vote->needed, 2);
    EXPECT_EQ(caller.vote->own, PollBallot::k_yes);

    std::optional<VotePoll> const host = p.rig.host.pollStateFor(k_ego_agent_id).vote;
    ASSERT_TRUE(host.has_value());
    EXPECT_EQ(host->own, PollBallot::k_no);

    // Without a ballot, a non-eligible bot and an unknown id: the same counts, own k_none.
    for (std::uint64_t const id : {p.b.agent_id, k_bot_id, k_unknown_id}) {
        std::optional<VotePoll> const v = p.rig.host.pollStateFor(id).vote;
        ASSERT_TRUE(v.has_value()) << id;
        EXPECT_EQ(v->own, PollBallot::k_none) << id;
        VotePoll same = *caller.vote;
        same.own = PollBallot::k_none;
        EXPECT_EQ(*v, same) << id;
    }
}

// The host's ballots land between ticks, so "time since the last ballot" is whole ticks.
TEST(GameHostPollStateTest, IdleRemainingCountsDownWithTicksAndABallotResetsIt) {
    PollRig p;
    std::int64_t const full_ms = k_vote_idle_close_ns / 1'000'000;
    p.rig.host.postLocalChat(ChatScope::k_all, "/vote map cave");
    ASSERT_TRUE(p.rig.host.voteRunning());
    auto const remaining = [&]() {
        return static_cast<std::int64_t>(
            p.rig.host.pollStateFor(p.a.agent_id).vote.value().idle_remaining_ms);
    };
    EXPECT_EQ(remaining(), full_ms);

    int const n = 3 * k_ticks_per_s;
    p.idle(n);
    ASSERT_TRUE(p.rig.host.voteRunning());
    EXPECT_EQ(remaining(), (k_vote_idle_close_ns - n * k_physics_tick_ns) / 1'000'000);

    p.rig.say(p.b, p.peers, "/n");  // b's ballot lands inside a tick: no exact time
    ASSERT_TRUE(p.rig.host.voteRunning());
    std::int64_t const after_ballot = remaining();
    EXPECT_GT(after_ballot, (k_vote_idle_close_ns - n * k_physics_tick_ns) / 1'000'000);
    EXPECT_LE(after_ballot, full_ms);
}

TEST(GameHostPollStateTest, WarmupShowsTheReadyTallyAndTheViewersStanding) {
    PollRig p(600);
    ASSERT_EQ(p.rig.host.match().phase, MatchPhase::k_warmup);
    std::vector<ReadyTally> const tally = readyTally(p.rig.host.match());
    ASSERT_FALSE(tally.empty());

    PollState const s = p.rig.host.pollStateFor(p.a.agent_id);
    EXPECT_FALSE(s.vote.has_value());
    ASSERT_TRUE(s.ready.has_value());
    ASSERT_EQ(s.ready->rows.size(), tally.size());
    for (std::size_t i = 0; i < tally.size(); ++i) {
        EXPECT_EQ(s.ready->rows[i].team_id, tally[i].team_id);
        EXPECT_EQ(s.ready->rows[i].humans, tally[i].humans);
        EXPECT_EQ(s.ready->rows[i].ready, tally[i].ready);
        if (i > 0) EXPECT_LT(s.ready->rows[i - 1].team_id, s.ready->rows[i].team_id);
    }
    EXPECT_TRUE(s.ready->own_counts);
    EXPECT_FALSE(s.ready->own_ready);

    p.rig.host.toggleReady(p.a.agent_id);
    ASSERT_TRUE(isReady(p.rig.host.match(), p.a.agent_id));
    PollState const after = p.rig.host.pollStateFor(p.a.agent_id);
    ASSERT_TRUE(after.ready.has_value());
    EXPECT_TRUE(after.ready->own_ready);
    std::vector<ReadyTally> const tally_after = readyTally(p.rig.host.match());
    ASSERT_EQ(after.ready->rows.size(), tally_after.size());
    for (std::size_t i = 0; i < tally_after.size(); ++i) {
        EXPECT_EQ(after.ready->rows[i].ready, tally_after[i].ready);
    }
}

TEST(GameHostPollStateTest, ASpectatorAndAnUnknownIdSeeTheRowsButDoNotCount) {
    PollRig p(600);
    ASSERT_EQ(p.rig.host.match().phase, MatchPhase::k_warmup);
    ASSERT_TRUE(p.rig.host.forceSpectate(p.a.agent_id));
    p.rig.pump(p.peers, 4);
    ASSERT_FALSE(readyCounts(p.rig.host.match(), p.a.agent_id));
    ASSERT_FALSE(readyTally(p.rig.host.match()).empty());

    PollState const counted = p.rig.host.pollStateFor(p.b.agent_id);
    ASSERT_TRUE(counted.ready.has_value());
    EXPECT_TRUE(counted.ready->own_counts);
    for (std::uint64_t const id : {p.a.agent_id, k_unknown_id}) {
        PollState const s = p.rig.host.pollStateFor(id);
        ASSERT_TRUE(s.ready.has_value()) << id;
        EXPECT_FALSE(s.ready->own_counts) << id;
        EXPECT_FALSE(s.ready->own_ready) << id;
        EXPECT_EQ(s.ready->rows, counted.ready->rows) << id;
    }
}

TEST(GameHostPollStateTest, WarmupWithoutACountingHumanShowsNoReady) {
    Rig rig(egoWorld());
    rig.host.configureServerInfo("s", "flat", 8, /*local_player_is_playing=*/false);
    rig.host.setModeRules(tdmRules(600));
    rig.pump({}, 4);
    ASSERT_EQ(rig.host.match().phase, MatchPhase::k_warmup);
    ASSERT_TRUE(readyTally(rig.host.match()).empty());
    EXPECT_EQ(rig.host.pollStateFor(k_ego_agent_id), PollState{});
}

// --- the k_poll_state send rule ----------------------------------------------------------------

TEST(GameHostPollSendTest, NothingIsSentWhileNothingChanges) {
    PollRig p;
    p.clearReceived();
    p.idle(50);
    EXPECT_TRUE(p.a.polls.empty());
    EXPECT_TRUE(p.b.polls.empty());

    p.rig.host.postLocalChat(ChatScope::k_all, "/vote map cave");
    p.rig.pump(p.peers, 4);
    p.clearReceived();
    p.idle(3 * k_ticks_per_s);  // idle_remaining_ms moves, the standing does not
    ASSERT_TRUE(p.rig.host.voteRunning());
    EXPECT_TRUE(p.a.polls.empty());
    EXPECT_TRUE(p.b.polls.empty());
}

TEST(GameHostPollSendTest, EachChangeIsSentOnceToEveryJoiner) {
    PollRig p;
    p.clearReceived();
    p.rig.say(p.a, p.peers, "/vote map cave");
    ASSERT_TRUE(p.rig.host.voteRunning());
    for (Peer* peer : p.peers) {
        ASSERT_EQ(peer->polls.size(), 1u);
        EXPECT_TRUE(samePollStanding(peer->polls.back(), p.rig.host.pollStateFor(peer->agent_id)));
    }
    EXPECT_EQ(p.a.polls.back().vote->own, PollBallot::k_yes);
    EXPECT_EQ(p.b.polls.back().vote->own, PollBallot::k_none);

    p.clearReceived();
    p.rig.host.postLocalChat(ChatScope::k_all, "/n");
    p.rig.pump(p.peers, 4);
    ASSERT_TRUE(p.rig.host.voteRunning());
    for (Peer* peer : p.peers) {
        ASSERT_EQ(peer->polls.size(), 1u);
        ASSERT_TRUE(peer->polls.back().vote.has_value());
        EXPECT_EQ(peer->polls.back().vote->no, 1);
    }

    // The verdict ends the vote: the next state has none, only the map switch it holds.
    p.clearReceived();
    p.sayLater(p.b, "/y");
    ASSERT_FALSE(p.rig.host.voteRunning());
    for (Peer* peer : p.peers) {
        ASSERT_FALSE(peer->polls.empty());
        EXPECT_FALSE(peer->polls.back().vote.has_value());
        EXPECT_FALSE(peer->polls.back().ready.has_value());
        ASSERT_TRUE(peer->polls.back().map_switch.has_value());
        EXPECT_EQ(peer->polls.back().map_switch->map, "cave");
        EXPECT_EQ(peer->polls.back().map_switch->mode, k_tdm);
    }
}

// --- a held map switch -------------------------------------------------------------------------

TEST(GameHostPollStateTest, AHeldSwitchIsTheSameForEveryAgentAndMatchesPendingMapSwitch) {
    PollRig p;
    p.rig.host.postLocalChat(ChatScope::k_all, "/force map drop");
    std::optional<PendingMapSwitch> const pending = p.rig.host.pendingMapSwitch();
    ASSERT_TRUE(pending.has_value());
    for (std::uint64_t const id : {k_ego_agent_id, p.a.agent_id, p.b.agent_id, k_unknown_id}) {
        std::optional<MapSwitchPoll> const s = p.rig.host.pollStateFor(id).map_switch;
        ASSERT_TRUE(s.has_value()) << id;
        EXPECT_EQ(s->map, pending->map_stem) << id;
        EXPECT_EQ(s->map, "drop") << id;
        EXPECT_EQ(s->mode, std::string(modeName(pending->mode))) << id;
        EXPECT_EQ(s->remaining_ms, static_cast<std::uint32_t>(pending->remaining_ns / 1'000'000))
            << id;
    }
}

TEST(GameHostPollStateTest, TheHeldSwitchCountsDownAndIsGoneOnRelease) {
    PollRig p;
    p.rig.host.postLocalChat(ChatScope::k_all, "/force map drop");
    ASSERT_TRUE(p.rig.host.pendingMapSwitch().has_value());
    std::uint32_t const first =
        p.rig.host.pollStateFor(p.a.agent_id).map_switch.value().remaining_ms;
    p.idle(k_ticks_per_s / 2);
    std::optional<PendingMapSwitch> const pending = p.rig.host.pendingMapSwitch();
    ASSERT_TRUE(pending.has_value());
    std::optional<MapSwitchPoll> const later = p.rig.host.pollStateFor(p.a.agent_id).map_switch;
    ASSERT_TRUE(later.has_value());
    EXPECT_LT(later->remaining_ms, first);
    EXPECT_EQ(later->remaining_ms, static_cast<std::uint32_t>(pending->remaining_ns / 1'000'000));

    runOutMapSwitchHold(p.rig.host);
    ASSERT_FALSE(p.rig.host.pendingMapSwitch().has_value());
    EXPECT_FALSE(p.rig.host.pollStateFor(p.a.agent_id).map_switch.has_value());
}

TEST(GameHostPollSendTest, TheReleaseSendsEachJoinerOneStateWithoutTheSwitch) {
    PollRig p;
    p.rig.host.postLocalChat(ChatScope::k_all, "/force map drop");
    p.rig.pump(p.peers, 2);
    ASSERT_TRUE(p.rig.host.pendingMapSwitch().has_value());
    for (Peer* peer : p.peers) {
        ASSERT_FALSE(peer->polls.empty());
        ASSERT_TRUE(peer->polls.back().map_switch.has_value());
    }
    p.clearReceived();
    for (int t = 0; t < 100'000 && p.rig.host.pendingMapSwitch().has_value(); ++t) p.idle(1);
    ASSERT_FALSE(p.rig.host.pendingMapSwitch().has_value());
    p.idle(10);  // no changeMap: the released command stays with the caller
    for (Peer* peer : p.peers) {
        ASSERT_EQ(peer->polls.size(), 1u);
        EXPECT_FALSE(peer->polls.back().map_switch.has_value());
        EXPECT_TRUE(samePollStanding(peer->polls.back(), p.rig.host.pollStateFor(peer->agent_id)));
    }
}

TEST(GameHostPollSendTest, AHeldSwitchIsSentOnceAndItsCountdownSendsNothing) {
    PollRig p;
    p.clearReceived();
    p.rig.host.postLocalChat(ChatScope::k_all, "/force map drop");
    p.rig.pump(p.peers, 2);
    ASSERT_TRUE(p.rig.host.pendingMapSwitch().has_value());
    for (Peer* peer : p.peers) {
        ASSERT_EQ(peer->polls.size(), 1u);
        ASSERT_TRUE(peer->polls.back().map_switch.has_value());
        EXPECT_EQ(peer->polls.back().map_switch->map, "drop");
    }
    p.clearReceived();
    p.idle(k_ticks_per_s);
    ASSERT_TRUE(p.rig.host.pendingMapSwitch().has_value());
    EXPECT_TRUE(p.a.polls.empty());
    EXPECT_TRUE(p.b.polls.empty());
}

TEST(GameHostPollSendTest, TheFirstStateAJoinerGetsIsNeverEmpty) {
    PollRig p;
    for (Peer* peer : p.peers) {
        if (!peer->polls.empty()) EXPECT_NE(peer->polls.front(), PollState{});
    }
    Peer c{&p.rig.link.addClient()};
    p.peers.push_back(&c);
    p.rig.join(c, p.peers, "charlie", 1);
    ASSERT_NE(c.agent_id, k_unspawned_agent_id);
    p.idle(20);
    EXPECT_TRUE(c.polls.empty()) << "a live match without a vote has nothing to show";
}

TEST(GameHostPollSendTest, AReconnectGetsTheRunningVoteAgain) {
    PollRig p;
    p.rig.say(p.a, p.peers, "/vote map cave");
    ASSERT_TRUE(p.rig.host.voteRunning());
    p.idle(static_cast<int>(k_hello_repeat_min_ticks));
    p.clearReceived();

    p.b.link->send(encodeHello(k_game_version, 1));
    p.b.stream = ReliableStream{{}, 1};
    p.b.now_ticks = 0;
    p.idle(20);
    ASSERT_EQ(p.rig.host.joinerCount(), 2u);
    ASSERT_TRUE(p.rig.host.voteRunning());
    ASSERT_FALSE(p.b.polls.empty());
    EXPECT_TRUE(samePollStanding(p.b.polls.back(), p.rig.host.pollStateFor(p.b.agent_id)));
    EXPECT_TRUE(p.a.polls.empty()) << "the other joiner's standing did not change";
}

TEST(GameHostPollSendTest, AReconnectWithNothingToShowGetsNothing) {
    PollRig p;
    p.clearReceived();
    p.b.link->send(encodeHello(k_game_version, 1));
    p.b.stream = ReliableStream{{}, 1};
    p.b.now_ticks = 0;
    p.idle(20);
    ASSERT_EQ(p.rig.host.joinerCount(), 2u);
    EXPECT_TRUE(p.b.polls.empty());
}

// --- a joiner's k_poll_action ------------------------------------------------------------------

TEST(GameHostPollActionTest, VoteNoCastsTheJoinersBallot) {
    PollRig p;
    p.rig.say(p.a, p.peers, "/vote map cave");
    ASSERT_TRUE(p.rig.host.voteRunning());
    p.act(p.b, PollAction::k_vote_no, 4);
    ASSERT_TRUE(p.rig.host.voteRunning());
    EXPECT_EQ(p.rig.host.pollStateFor(p.b.agent_id).vote->own, PollBallot::k_no);
    std::string const line = p.rig.name(p.b.agent_id) + " votes no: 1/2 yes, 1 no";
    EXPECT_TRUE(heard(p.a, line)) << line;
    EXPECT_TRUE(heard(p.b, line)) << line;
}

TEST(GameHostPollActionTest, VoteYesCastsTheJoinersBallotAndCanPassTheVote) {
    PollRig p;
    p.rig.say(p.a, p.peers, "/vote map cave");
    ASSERT_TRUE(p.rig.host.voteRunning());
    p.act(p.b, PollAction::k_vote_yes, 4);
    EXPECT_FALSE(p.rig.host.voteRunning());
    EXPECT_TRUE(heard(p.a, p.rig.name(p.b.agent_id) + " votes yes: 2/2 yes, 0 no"));
    runOutMapSwitchHold(p.rig.host);
    std::vector<PendingCommand> const pending = p.rig.host.takePendingCommands();
    ASSERT_EQ(pending.size(), 1u);
    EXPECT_EQ(pending[0].from_agent, p.a.agent_id);
}

TEST(GameHostPollActionTest, ToggleReadyTogglesTheJoinersReady) {
    PollRig p(600);
    ASSERT_EQ(p.rig.host.match().phase, MatchPhase::k_warmup);
    p.act(p.b, PollAction::k_toggle_ready, 4);
    EXPECT_TRUE(isReady(p.rig.host.match(), p.b.agent_id));
    ASSERT_FALSE(p.b.polls.empty());
    ASSERT_TRUE(p.b.polls.back().ready.has_value());
    EXPECT_TRUE(p.b.polls.back().ready->own_ready);
}

TEST(GameHostPollActionTest, AVoteActionEqualToTheStandingBallotIsDroppedSilently) {
    PollRig p;
    p.rig.say(p.a, p.peers, "/vote map cave");  // the call is alpha's yes
    ASSERT_TRUE(p.rig.host.voteRunning());
    PollState const before = p.rig.host.pollStateFor(p.a.agent_id);
    p.clearReceived();
    (void)p.rig.host.takeLocalChat();

    p.act(p.a, PollAction::k_vote_yes, 6);
    EXPECT_TRUE(samePollStanding(p.rig.host.pollStateFor(p.a.agent_id), before));
    EXPECT_EQ(serverLines(p.a.chat), 0u);
    EXPECT_EQ(serverLines(p.b.chat), 0u);
    EXPECT_EQ(serverLines(p.rig.host.takeLocalChat()), 0u);
    EXPECT_TRUE(p.a.polls.empty());
}

// The two actions arrive (n + 1) ticks apart: one tick short of the interval, then one past it.
TEST(GameHostPollActionTest, AnActionInsideTheMinIntervalIsDroppedSilentlyAndOutsideRuns) {
    int const interval_ticks = static_cast<int>(
        (k_poll_action_min_interval_ns + k_physics_tick_ns - 1) / k_physics_tick_ns);
    for (bool const inside : {true, false}) {
        PollRig p;
        p.rig.say(p.a, p.peers, "/vote map cave");
        ASSERT_TRUE(p.rig.host.voteRunning());
        p.act(p.b, PollAction::k_vote_no);
        ASSERT_EQ(p.rig.host.pollStateFor(p.b.agent_id).vote->own, PollBallot::k_no);
        int const gap = inside ? interval_ticks - 1 : interval_ticks + 1;
        p.rig.pump(p.peers, gap - 1);
        p.clearReceived();
        p.act(p.b, PollAction::k_vote_yes, 4);
        if (inside) {
            ASSERT_TRUE(p.rig.host.voteRunning());
            EXPECT_EQ(p.rig.host.pollStateFor(p.b.agent_id).vote->own, PollBallot::k_no);
            EXPECT_EQ(serverLines(p.b.chat), 0u) << "the drop answered with a line";
        } else {
            EXPECT_FALSE(p.rig.host.voteRunning()) << "the second yes did not pass the vote";
        }
    }
}

TEST(GameHostPollActionTest, TheChatCooldownDoesNotApply) {
    PollRig p;
    p.rig.host.postLocalChat(ChatScope::k_all, "/vote map cave");
    ASSERT_TRUE(p.rig.host.voteRunning());
    p.rig.say(p.b, p.peers, "hello");
    p.act(p.b, PollAction::k_vote_no, 4);
    EXPECT_EQ(p.rig.host.pollStateFor(p.b.agent_id).vote->own, PollBallot::k_no);
}

TEST(GameHostPollActionTest, AJoinerWithoutAnIdIsIgnored) {
    PollRig p;
    p.rig.host.postLocalChat(ChatScope::k_all, "/vote map cave");
    ASSERT_TRUE(p.rig.host.voteRunning());
    PollState const before = p.rig.host.pollStateFor(k_ego_agent_id);
    Peer c{&p.rig.link.addClient()};
    c.wants_body = false;
    p.peers.push_back(&c);
    c.link->send(encodeHello());
    p.rig.pump(p.peers, 6);
    ASSERT_EQ(p.rig.host.joinerCount(), 3u);
    ASSERT_EQ(c.agent_id, k_unspawned_agent_id);

    p.act(c, PollAction::k_vote_no, 6);
    EXPECT_TRUE(samePollStanding(p.rig.host.pollStateFor(k_ego_agent_id), before));
    EXPECT_TRUE(c.polls.empty());
}

// --- localPollAction ---------------------------------------------------------------------------

TEST(GameHostLocalPollActionTest, WithoutAVoteTheHostIsToldPrivately) {
    PollRig p;
    p.clearReceived();
    p.rig.host.localPollAction(PollAction::k_vote_yes);
    EXPECT_TRUE(serverLineIn(p.rig.host.takeLocalChat(), "no vote is running"));
    p.rig.pump(p.peers, 4);
    EXPECT_FALSE(heard(p.a, "no vote is running"));
    EXPECT_FALSE(p.rig.host.voteRunning());
}

TEST(GameHostLocalPollActionTest, VoteActionsCastTheHostsBallotAndAnEqualOneDoesNothing) {
    PollRig p;
    p.rig.say(p.a, p.peers, "/vote map cave");
    ASSERT_TRUE(p.rig.host.voteRunning());
    (void)p.rig.host.takeLocalChat();
    std::string const host_name = p.rig.name(k_ego_agent_id);

    p.rig.host.localPollAction(PollAction::k_vote_no);
    EXPECT_EQ(p.rig.host.pollStateFor(k_ego_agent_id).vote->own, PollBallot::k_no);
    EXPECT_TRUE(serverLineIn(p.rig.host.takeLocalChat(), host_name + " votes no: 1/2 yes, 1 no"));

    PollState const standing = p.rig.host.pollStateFor(k_ego_agent_id);
    p.rig.host.localPollAction(PollAction::k_vote_no);
    EXPECT_EQ(serverLines(p.rig.host.takeLocalChat()), 0u);
    EXPECT_EQ(p.rig.host.pollStateFor(k_ego_agent_id), standing);

    // Never rate limited: the change of mind right away passes the vote.
    p.rig.host.localPollAction(PollAction::k_vote_yes);
    EXPECT_FALSE(p.rig.host.voteRunning());
    EXPECT_TRUE(serverLineIn(p.rig.host.takeLocalChat(), host_name + " votes yes: 2/2 yes, 0 no"));
    p.rig.pump(p.peers, 4);
    EXPECT_TRUE(heard(p.a, host_name + " votes yes: 2/2 yes, 0 no"));
    runOutMapSwitchHold(p.rig.host);
    std::vector<PendingCommand> const pending = p.rig.host.takePendingCommands();
    ASSERT_EQ(pending.size(), 1u);
    EXPECT_EQ(pending[0].from_agent, p.a.agent_id);
}

TEST(GameHostLocalPollActionTest, ToggleReadyTogglesTheHostsReady) {
    PollRig p(600);
    ASSERT_EQ(p.rig.host.match().phase, MatchPhase::k_warmup);
    ASSERT_TRUE(p.rig.host.requestLocalTeam(1));
    p.rig.pump(p.peers, 4);
    ASSERT_TRUE(readyCounts(p.rig.host.match(), k_ego_agent_id));
    p.rig.host.localPollAction(PollAction::k_toggle_ready);
    EXPECT_TRUE(isReady(p.rig.host.match(), k_ego_agent_id));
    p.rig.host.localPollAction(PollAction::k_toggle_ready);
    EXPECT_FALSE(isReady(p.rig.host.match(), k_ego_agent_id));
}

// --- transitions and header closures ------------------------------------------------------------

TEST(GameHostPollActionTest, ToggleReadyOutsideWarmupIsRefusedPrivatelyLikeSlashReady) {
    PollRig p;
    ASSERT_EQ(p.rig.host.match().phase, MatchPhase::k_live);
    p.clearReceived();
    p.act(p.b, PollAction::k_toggle_ready, 4);
    EXPECT_FALSE(isReady(p.rig.host.match(), p.b.agent_id));
    EXPECT_TRUE(heard(p.b, "ready is only in warmup"));
    EXPECT_FALSE(heard(p.a, "ready is only in warmup"));
}

// A short warmup, so the forced ready's countdown can run out.
TEST(GameHostPollSendTest, GoingLiveSendsEachJoinerOneStateWithoutReady) {
    PollRig p(20);
    ASSERT_EQ(p.rig.host.match().phase, MatchPhase::k_warmup);
    p.rig.pump(p.peers, 4);
    for (Peer* peer : p.peers) {
        ASSERT_FALSE(peer->polls.empty());
        ASSERT_TRUE(peer->polls.back().ready.has_value());
    }
    p.clearReceived();
    p.rig.host.forceReady(p.a.agent_id);
    for (int t = 0; t < 600 && p.rig.host.match().phase != MatchPhase::k_live; ++t) {
        p.idle(k_ticks_per_s / 10);
    }
    ASSERT_EQ(p.rig.host.match().phase, MatchPhase::k_live);
    p.idle(10);
    for (Peer* peer : p.peers) {
        std::size_t const without = static_cast<std::size_t>(std::count_if(
            peer->polls.begin(), peer->polls.end(), [](PollState const& s) { return !s.ready; }));
        EXPECT_EQ(without, 1u);
        ASSERT_FALSE(peer->polls.empty());
        EXPECT_EQ(peer->polls.back(), PollState{});
    }
}

TEST(GameHostPollSendTest, AMapChangeDuringAVoteSendsAStateWithoutTheVote) {
    PollRig p;
    p.rig.say(p.a, p.peers, "/vote map drop");
    ASSERT_TRUE(p.rig.host.voteRunning());
    p.clearReceived();
    p.rig.host.changeMap("flat", makeFlatMap(), egoWorld());
    ASSERT_FALSE(p.rig.host.voteRunning());
    p.idle(10);
    for (Peer* peer : p.peers) {
        ASSERT_FALSE(peer->polls.empty());
        EXPECT_FALSE(peer->polls.back().vote.has_value());
    }
}

// A map change sends each joiner its current standing again, even one equal to the last sent.
TEST(GameHostPollSendTest, AMapChangeResendsEachJoinerItsStandingEvenWhenUnchanged) {
    PollRig p(600);
    ASSERT_EQ(p.rig.host.match().phase, MatchPhase::k_warmup);
    p.idle(10);
    for (Peer* peer : p.peers) {
        ASSERT_FALSE(peer->polls.empty());
        ASSERT_TRUE(peer->polls.back().ready.has_value());
    }
    p.rig.host.postLocalChat(ChatScope::k_all, "/force map drop");
    ASSERT_TRUE(p.rig.host.pendingMapSwitch().has_value()) << "/force map was not held";
    for (int t = 0; t < 100'000 && p.rig.host.pendingMapSwitch().has_value(); ++t) p.idle(1);
    ASSERT_FALSE(p.rig.host.pendingMapSwitch().has_value());
    p.idle(2);
    std::vector<PollState> last_sent;
    for (Peer* peer : p.peers) {
        ASSERT_FALSE(peer->polls.empty());
        last_sent.push_back(peer->polls.back());
    }
    p.clearReceived();

    p.rig.host.changeMap("drop", makeFlatMap(), egoWorld());
    for (std::size_t i = 0; i < p.peers.size(); ++i) {
        PollState const now = p.rig.host.pollStateFor(p.peers[i]->agent_id);
        ASSERT_TRUE(now.ready.has_value()) << "test setup: the new map's warmup shows no ready";
        EXPECT_TRUE(samePollStanding(now, last_sent[i]))
            << "test setup: the standing changed, so this does not test the unchanged case";
    }
    p.idle(5);
    for (Peer* peer : p.peers) {
        ASSERT_FALSE(peer->polls.empty()) << "no k_poll_state after the map change";
        EXPECT_TRUE(samePollStanding(peer->polls.back(), p.rig.host.pollStateFor(peer->agent_id)));
    }
}

// changeMap does not reset a joiner's poll-action rate limit.
TEST(GameHostPollActionTest, AMapChangeDoesNotResetTheActionMinInterval) {
    int const interval_ticks = static_cast<int>(
        (k_poll_action_min_interval_ns + k_physics_tick_ns - 1) / k_physics_tick_ns);
    if (interval_ticks < 4) GTEST_SKIP() << "the interval is too short to act across a changeMap";
    PollRig p(600);
    ASSERT_EQ(p.rig.host.match().phase, MatchPhase::k_warmup);
    p.act(p.b, PollAction::k_toggle_ready);
    ASSERT_TRUE(isReady(p.rig.host.match(), p.b.agent_id));

    p.rig.host.changeMap("drop", makeFlatMap(), egoWorld());
    ASSERT_FALSE(isReady(p.rig.host.match(), p.b.agent_id));
    p.act(p.b, PollAction::k_toggle_ready);
    EXPECT_FALSE(isReady(p.rig.host.match(), p.b.agent_id))
        << "an action inside the interval ran after a map change";

    p.idle(interval_ticks + 1);
    p.act(p.b, PollAction::k_toggle_ready);
    EXPECT_TRUE(isReady(p.rig.host.match(), p.b.agent_id))
        << "test control: an action outside the interval did not run";
}

// No ready flag survives a map change: the match is back in warmup with nobody ready.
TEST(GameHostPollActionTest, AMapChangeClearsEveryReadyFlag) {
    PollRig p(600);
    ASSERT_EQ(p.rig.host.match().phase, MatchPhase::k_warmup);
    p.rig.host.toggleReady(p.a.agent_id);
    p.rig.host.toggleReady(p.b.agent_id);
    ASSERT_TRUE(isReady(p.rig.host.match(), p.a.agent_id));
    ASSERT_TRUE(isReady(p.rig.host.match(), p.b.agent_id));

    p.rig.host.changeMap("drop", makeFlatMap(), egoWorld());
    EXPECT_EQ(p.rig.host.match().phase, MatchPhase::k_warmup);
    for (std::uint64_t const id : {k_ego_agent_id, p.a.agent_id, p.b.agent_id}) {
        EXPECT_FALSE(isReady(p.rig.host.match(), id)) << id;
    }
    std::optional<ReadyPoll> const ready = p.rig.host.pollStateFor(p.a.agent_id).ready;
    ASSERT_TRUE(ready.has_value());
    EXPECT_FALSE(ready->own_ready);
    for (ReadyPollRow const& row : ready->rows) EXPECT_EQ(row.ready, 0) << int(row.team_id);
}

// A dropped equal ballot is no ballot: the idle close keeps counting from the call.
TEST(GameHostPollActionTest, ADroppedEqualBallotDoesNotRestartTheIdleClose) {
    PollRig p;
    p.rig.say(p.a, p.peers, "/vote map cave");
    ASSERT_TRUE(p.rig.host.voteRunning());
    p.idle(2 * k_ticks_per_s);
    std::uint32_t const before = p.rig.host.pollStateFor(p.a.agent_id).vote->idle_remaining_ms;
    p.act(p.a, PollAction::k_vote_yes, 6);
    ASSERT_TRUE(p.rig.host.voteRunning());
    EXPECT_LT(p.rig.host.pollStateFor(p.a.agent_id).vote->idle_remaining_ms, before);
}

// Actions arriving exactly k_poll_action_min_interval_ns apart: the second is accepted. Arrivals
// fall on tick boundaries, so the exact interval is reachable only when it is whole ticks.
TEST(GameHostPollActionTest, AnActionExactlyAtTheMinIntervalRuns) {
    if (k_poll_action_min_interval_ns % k_physics_tick_ns != 0) {
        GTEST_SKIP() << "the interval is not a whole number of ticks";
    }
    int const gap = static_cast<int>(k_poll_action_min_interval_ns / k_physics_tick_ns);
    PollRig p;
    p.rig.say(p.a, p.peers, "/vote map cave");
    ASSERT_TRUE(p.rig.host.voteRunning());
    p.act(p.b, PollAction::k_vote_no);
    ASSERT_EQ(p.rig.host.pollStateFor(p.b.agent_id).vote->own, PollBallot::k_no);
    p.rig.pump(p.peers, gap - 1);
    p.act(p.b, PollAction::k_vote_yes, 4);
    EXPECT_FALSE(p.rig.host.voteRunning()) << "the action at the interval was dropped";
}

TEST(GameHostPollActionTest, AServerAuthoredTypeFromAJoinerIsIgnored) {
    PollRig p;
    p.rig.host.postLocalChat(ChatScope::k_all, "/vote map cave");
    ASSERT_TRUE(p.rig.host.voteRunning());
    p.rig.pump(p.peers, 4);
    PollState const before = p.rig.host.pollStateFor(p.b.agent_id);
    p.clearReceived();
    (void)p.rig.host.takeLocalChat();

    p.b.stream.send(encodeRoster({AgentIdentity{.name = "x", .body_color = {1, 1, 1, 255}}}));
    p.b.stream.send(encodePollState(PollState{}));
    p.rig.pump(p.peers, 6);
    EXPECT_TRUE(p.rig.host.voteRunning());
    EXPECT_EQ(p.rig.host.pollStateFor(p.b.agent_id).vote->own, PollBallot::k_none);
    EXPECT_TRUE(samePollStanding(p.rig.host.pollStateFor(p.b.agent_id), before));
    EXPECT_EQ(serverLines(p.a.chat), 0u);
    EXPECT_EQ(serverLines(p.b.chat), 0u);
    EXPECT_EQ(serverLines(p.rig.host.takeLocalChat()), 0u);
    EXPECT_TRUE(p.b.polls.empty());
    EXPECT_FALSE(isReady(p.rig.host.match(), p.b.agent_id));
}

// --- smoke -------------------------------------------------------------------------------------

// Host plus two joiners: alpha calls a map vote by chat, bravo sees it on its poll and answers
// with a k_poll_action; with three humans the second yes passes and both see the vote gone.
TEST(GameHostPollActionTest, SmokeAJoinerAnswersAMapVoteFromItsPoll) {
    PollRig p;
    ASSERT_EQ(p.rig.host.match().phase, MatchPhase::k_live);
    p.clearReceived();
    p.rig.say(p.a, p.peers, "/vote map drop");
    ASSERT_TRUE(p.rig.host.voteRunning());

    ASSERT_FALSE(p.b.polls.empty());
    PollState const seen = p.b.polls.back();
    ASSERT_TRUE(seen.vote.has_value());
    EXPECT_EQ(seen.vote->yes, 1);
    EXPECT_EQ(seen.vote->own, PollBallot::k_none);
    EXPECT_EQ(seen.vote->question, "map drop (" + k_tdm + ")");

    p.clearReceived();
    p.act(p.b, PollAction::k_vote_yes, 6);
    EXPECT_FALSE(p.rig.host.voteRunning());
    for (Peer* peer : p.peers) {
        ASSERT_FALSE(peer->polls.empty());
        EXPECT_FALSE(peer->polls.back().vote.has_value());
        EXPECT_TRUE(heard(*peer, "vote passed: map drop (" + k_tdm + ")"));
    }
    runOutMapSwitchHold(p.rig.host);
    std::vector<PendingCommand> const pending = p.rig.host.takePendingCommands();
    ASSERT_EQ(pending.size(), 1u);
    ASSERT_TRUE(std::holds_alternative<ChangeMapCommand>(pending[0].command));
    EXPECT_EQ(std::get<ChangeMapCommand>(pending[0].command).stem, "drop");
}

}  // namespace
}  // namespace unbound
