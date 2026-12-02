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
#include "src/unbound/world/map_catalog.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/world.hpp"

// GameHost's map switch hold: a ChangeMapCommand is announced, counted down in server chat and
// released to takePendingCommands only once k_map_switch_hold_s seconds of ticks have run.
namespace unbound {
namespace {

constexpr std::int64_t k_hold_ns = k_map_switch_hold_s * 1'000'000'000LL;
constexpr std::int64_t k_hold_ticks = k_hold_ns / k_physics_tick_ns;
constexpr std::int64_t k_ticks_per_s = 1'000'000'000LL / k_physics_tick_ns;

// One test-side joiner: its endpoint, its reliable sub-stream and what it has received.
struct Peer {
    Channel* link = nullptr;
    ReliableStream stream;
    std::int64_t now_ticks = 0;
    std::uint64_t agent_id = k_unspawned_agent_id;
    bool wants_body = true;
    std::vector<ChatLine> chat;
    std::vector<std::uint32_t> welcome_generations;
};

struct Rig {
    LoopbackLink link;
    GameHost host;

    explicit Rig(WorldState initial)
        : host(
              makeFlatMap(), std::move(initial), &link.server(),
              [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5) {
        host.setModeRules(rulesFor(ModeKind::k_tdm));
        host.setMapCatalog(MapCatalog{.listed = {"cave", "drop"}, .all = {"cave", "drop"}});
    }

    void receive(Peer& peer) {
        std::vector<std::vector<std::byte>> inner;
        for (auto& [from, dg] : peer.link->receive()) {
            try {
                peer.stream.unwrap(std::move(dg), &inner);
            } catch (std::exception const&) {
            }
        }
        for (std::vector<std::byte> const& dg : inner) {
            if (messageType(dg) == MessageType::k_chat_line) {
                peer.chat.push_back(decodeChatLine(dg));
            } else if (messageType(dg) == MessageType::k_welcome) {
                peer.welcome_generations.push_back(decodeWelcomeMapGeneration(dg));
                std::uint64_t const id = decodeWelcomeAgentId(dg);
                if (id != k_unspawned_agent_id) {
                    peer.agent_id = id;
                } else if (peer.wants_body) {
                    peer.link->send(encodeSpawnRequest(
                        SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
                }
            }
        }
    }

    void pump(std::vector<Peer*> const& peers, int ticks = 1) {
        for (int t = 0; t < ticks; ++t) {
            for (Peer* peer : peers) {
                for (std::vector<std::byte>& out : peer->stream.drainOutgoing(++peer->now_ticks)) {
                    peer->link->send(std::move(out));
                }
                peer->link->send(encodePing(peer->now_ticks));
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
};

WorldState egoWorld() {
    WorldState initial;
    initial.agents = {makeAgent(0.0, 5000.0, k_ego_agent_id)};
    return initial;
}

bool isSwitchLine(ChatLine const& l) {
    return l.from_agent == k_server_chat_agent_id && l.text.starts_with("switching map");
}

std::vector<std::string> switchLines(std::vector<ChatLine> const& lines) {
    std::vector<std::string> out;
    for (ChatLine const& l : lines) {
        if (isSwitchLine(l)) out.push_back(l.text);
    }
    return out;
}

// The documented countdown for a switch to `stem` announced with `mode`.
std::vector<std::string> expectedSwitchLines(std::string const& stem, ModeKind mode) {
    std::vector<std::string> out{"switching map to " + stem + " (" + std::string(modeName(mode)) +
                                 ") in " + std::to_string(k_map_switch_hold_s) + " s"};
    for (int n = k_map_switch_hold_s - 1; n >= 1; --n) {
        out.push_back("switching map in " + std::to_string(n) + " s");
    }
    return out;
}

std::vector<ChangeMapCommand> changeMaps(std::vector<PendingCommand> const& pending) {
    std::vector<ChangeMapCommand> out;
    for (PendingCommand const& p : pending) {
        if (auto const* c = std::get_if<ChangeMapCommand>(&p.command)) out.push_back(*c);
    }
    return out;
}

// --- takePendingCommands -------------------------------------------------------------------

TEST(GameHostMapSwitchTest, WithoutAMapCommandNothingIsHeld) {
    Rig rig(egoWorld());
    EXPECT_FALSE(rig.host.pendingMapSwitch().has_value());
    for (std::int64_t t = 0; t < k_hold_ticks + 1; ++t) {
        rig.host.tick();
        EXPECT_FALSE(rig.host.pendingMapSwitch().has_value());
        EXPECT_TRUE(rig.host.takePendingCommands().empty());
    }
    EXPECT_TRUE(switchLines(rig.host.takeLocalChat()).empty());
}

TEST(GameHostMapSwitchTest, AForcedMapIsReturnedExactlyAtItsReleaseTick) {
    Rig rig(egoWorld());
    rig.host.postLocalChat(ChatScope::k_all, "/force map cave");
    EXPECT_TRUE(rig.host.takePendingCommands().empty()) << "returned before any tick";
    for (std::int64_t t = 1; t < k_hold_ticks; ++t) {
        rig.host.tick();
        ASSERT_TRUE(rig.host.takePendingCommands().empty()) << "returned after tick " << t;
    }
    rig.host.tick();
    std::vector<PendingCommand> const pending = rig.host.takePendingCommands();
    ASSERT_EQ(pending.size(), 1u);
    EXPECT_EQ(pending[0].from_agent, k_ego_agent_id);
    ASSERT_TRUE(std::holds_alternative<ChangeMapCommand>(pending[0].command));
    EXPECT_EQ(std::get<ChangeMapCommand>(pending[0].command).stem, "cave");
    EXPECT_FALSE(std::get<ChangeMapCommand>(pending[0].command).mode.has_value());

    for (std::int64_t t = 0; t < k_hold_ticks + 1; ++t) {
        rig.host.tick();
        ASSERT_TRUE(rig.host.takePendingCommands().empty()) << "released twice";
    }
}

TEST(GameHostMapSwitchTest, AJoinersForcedMapKeepsItsSender) {
    Rig rig(egoWorld());
    Peer a{&rig.link.client()};
    rig.join(a, {&a}, "alpha", 1);
    ASSERT_NE(a.agent_id, k_unspawned_agent_id);
    rig.host.postLocalChat(ChatScope::k_all, "/force admin alpha");
    a.stream.send(encodeChat(ChatMessage{ChatScope::k_all, "/force map drop"}));
    std::vector<PendingCommand> released;
    for (std::int64_t t = 0; t < k_hold_ticks + 10 && released.empty(); ++t) {
        rig.pump({&a});
        released = rig.host.takePendingCommands();
    }
    ASSERT_EQ(released.size(), 1u);
    EXPECT_EQ(released[0].from_agent, a.agent_id);
    ASSERT_TRUE(std::holds_alternative<ChangeMapCommand>(released[0].command));
    EXPECT_EQ(std::get<ChangeMapCommand>(released[0].command).stem, "drop");
}

TEST(GameHostMapSwitchTest, ASecondMapCommandReplacesTheHeldOneAndRestartsTheHold) {
    Rig rig(egoWorld());
    rig.host.postLocalChat(ChatScope::k_all, "/force map cave");
    std::int64_t const later = k_ticks_per_s;
    for (std::int64_t t = 0; t < later; ++t) rig.host.tick();
    ASSERT_TRUE(rig.host.takePendingCommands().empty());
    (void)rig.host.takeLocalChat();

    rig.host.postLocalChat(ChatScope::k_all, "/force map drop");
    std::optional<PendingMapSwitch> const held = rig.host.pendingMapSwitch();
    ASSERT_TRUE(held.has_value());
    EXPECT_EQ(held->map_stem, "drop");
    EXPECT_EQ(held->remaining_ns, k_hold_ns);

    std::vector<ChatLine> local = rig.host.takeLocalChat();
    for (std::int64_t t = 1; t < k_hold_ticks; ++t) {
        rig.host.tick();
        ASSERT_TRUE(rig.host.takePendingCommands().empty())
            << "something released " << t << " ticks after the replacement";
        std::vector<ChatLine> more = rig.host.takeLocalChat();
        local.insert(local.end(), more.begin(), more.end());
    }
    rig.host.tick();
    std::vector<PendingCommand> const pending = rig.host.takePendingCommands();
    ASSERT_EQ(pending.size(), 1u);
    ASSERT_TRUE(std::holds_alternative<ChangeMapCommand>(pending[0].command));
    EXPECT_EQ(std::get<ChangeMapCommand>(pending[0].command).stem, "drop");
    EXPECT_EQ(switchLines(local), expectedSwitchLines("drop", ModeKind::k_tdm));

    for (std::int64_t t = 0; t < k_hold_ticks + 1; ++t) {
        rig.host.tick();
        ASSERT_TRUE(rig.host.takePendingCommands().empty()) << "the replaced map was released";
    }
}

TEST(GameHostMapSwitchTest, OtherCommandsAreNotHeldBehindAMapSwitch) {
    Rig rig(egoWorld());
    rig.host.postLocalChat(ChatScope::k_all, "/force map cave");
    rig.host.tick();
    ASSERT_TRUE(rig.host.pendingMapSwitch().has_value());

    rig.host.postLocalChat(ChatScope::k_all, "/force restart");
    std::vector<PendingCommand> pending = rig.host.takePendingCommands();
    ASSERT_EQ(pending.size(), 1u);
    EXPECT_TRUE(std::holds_alternative<RestartCommand>(pending[0].command));

    rig.host.tick();
    rig.host.postLocalChat(ChatScope::k_all, "/force mode ffa");
    pending = rig.host.takePendingCommands();
    ASSERT_EQ(pending.size(), 1u);
    ASSERT_TRUE(std::holds_alternative<SetModeCommand>(pending[0].command));
    EXPECT_EQ(std::get<SetModeCommand>(pending[0].command).kind, ModeKind::k_ffa);

    EXPECT_TRUE(rig.host.pendingMapSwitch().has_value()) << "another command ended the hold";
}

TEST(GameHostMapSwitchTest, AReleasedMapComesAfterCommandsAlreadyWaiting) {
    Rig rig(egoWorld());
    rig.host.postLocalChat(ChatScope::k_all, "/force map cave");
    for (std::int64_t t = 1; t < k_hold_ticks; ++t) rig.host.tick();
    ASSERT_TRUE(rig.host.takePendingCommands().empty());
    rig.host.postLocalChat(ChatScope::k_all, "/force restart");
    rig.host.tick();
    std::vector<PendingCommand> const pending = rig.host.takePendingCommands();
    ASSERT_EQ(pending.size(), 2u);
    EXPECT_TRUE(std::holds_alternative<RestartCommand>(pending[0].command));
    EXPECT_TRUE(std::holds_alternative<ChangeMapCommand>(pending[1].command));
}

TEST(GameHostMapSwitchTest, AForcedMapBetweenTicksLosesOneTickAtTheNextTick) {
    Rig rig(egoWorld());
    rig.host.tick();
    rig.host.postLocalChat(ChatScope::k_all, "/force map cave");
    rig.host.tick();
    std::optional<PendingMapSwitch> const held = rig.host.pendingMapSwitch();
    ASSERT_TRUE(held.has_value());
    EXPECT_EQ(held->remaining_ns, k_hold_ns - k_physics_tick_ns);
}

// --- pendingMapSwitch ----------------------------------------------------------------------

TEST(GameHostMapSwitchTest, PendingMapSwitchFallsOneTickPerTickUntilRelease) {
    Rig rig(egoWorld());
    rig.host.postLocalChat(ChatScope::k_all, "/force map cave");
    std::optional<PendingMapSwitch> held = rig.host.pendingMapSwitch();
    ASSERT_TRUE(held.has_value());
    EXPECT_EQ(held->map_stem, "cave");
    EXPECT_EQ(held->mode, ModeKind::k_tdm) << "no mode given: the running one";
    EXPECT_EQ(held->remaining_ns, k_hold_ns);

    for (std::int64_t t = 1; t < k_hold_ticks; ++t) {
        std::int64_t const before = held->remaining_ns;
        rig.host.tick();
        held = rig.host.pendingMapSwitch();
        ASSERT_TRUE(held.has_value()) << "gone after tick " << t;
        EXPECT_EQ(held->remaining_ns, before - k_physics_tick_ns);
        EXPECT_GT(held->remaining_ns, 0);
        EXPECT_EQ(held->map_stem, "cave");
        EXPECT_EQ(held->mode, ModeKind::k_tdm);
    }
    rig.host.tick();
    EXPECT_FALSE(rig.host.pendingMapSwitch().has_value()) << "still held after its release";
}

TEST(GameHostMapSwitchTest, AHeldSwitchSurvivesChangeMap) {
    Rig rig(egoWorld());
    rig.host.postLocalChat(ChatScope::k_all, "/force map cave");
    for (int t = 0; t < 10; ++t) rig.host.tick();
    std::optional<PendingMapSwitch> const before = rig.host.pendingMapSwitch();
    ASSERT_TRUE(before.has_value());

    rig.host.changeMap("flat", makeFlatMap(), egoWorld());
    std::optional<PendingMapSwitch> const after = rig.host.pendingMapSwitch();
    ASSERT_TRUE(after.has_value()) << "changeMap dropped the held switch";
    EXPECT_EQ(after->map_stem, "cave");
    EXPECT_EQ(after->mode, before->mode);
    EXPECT_EQ(after->remaining_ns, before->remaining_ns);

    std::vector<ChangeMapCommand> released;
    for (std::int64_t t = 0; t < k_hold_ticks + 1 && released.empty(); ++t) {
        rig.host.tick();
        released = changeMaps(rig.host.takePendingCommands());
    }
    ASSERT_EQ(released.size(), 1u) << "the held switch was never released after changeMap";
    EXPECT_EQ(released[0].stem, "cave");
}

// --- chat lines ----------------------------------------------------------------------------

TEST(GameHostMapSwitchTest, ACountdownWithoutAModeNamesTheRunningModeOnSchedule) {
    Rig rig(egoWorld());
    rig.host.postLocalChat(ChatScope::k_all, "/force map cave");
    std::vector<std::string> lines = switchLines(rig.host.takeLocalChat());
    ASSERT_EQ(lines.size(), 1u) << "the announcement must go out when the change is queued";
    std::vector<std::string> const expected = expectedSwitchLines("cave", ModeKind::k_tdm);
    EXPECT_EQ(lines[0], expected[0]);

    for (std::int64_t t = 1; t <= k_hold_ticks + k_ticks_per_s; ++t) {
        rig.host.tick();
        std::vector<std::string> const now = switchLines(rig.host.takeLocalChat());
        // "in <n> s" is due once n whole seconds are left.
        bool const due = t % k_ticks_per_s == 0 && t < k_hold_ticks;
        if (due) {
            ASSERT_EQ(now.size(), 1u) << "tick " << t;
            EXPECT_EQ(now[0], "switching map in " +
                                  std::to_string(k_map_switch_hold_s - t / k_ticks_per_s) + " s");
        } else {
            EXPECT_TRUE(now.empty()) << "tick " << t << ": " << now.front();
        }
        lines.insert(lines.end(), now.begin(), now.end());
    }
    EXPECT_EQ(lines, expected);
}

TEST(GameHostMapSwitchTest, AVotedMapWithAModeIsAnnouncedWithThatModeAfterTheVotePassed) {
    Rig rig(egoWorld());
    rig.host.configureServerInfo("s", "flat", 8, /*local_player_is_playing=*/true);
    rig.host.postLocalChat(ChatScope::k_all, "/vote map cave ffa");
    ASSERT_FALSE(rig.host.voteRunning()) << "a lone human's call passes at once";

    std::optional<PendingMapSwitch> const held = rig.host.pendingMapSwitch();
    ASSERT_TRUE(held.has_value());
    EXPECT_EQ(held->map_stem, "cave");
    EXPECT_EQ(held->mode, ModeKind::k_ffa);
    EXPECT_EQ(held->remaining_ns, k_hold_ns);

    std::vector<ChatLine> local = rig.host.takeLocalChat();
    std::vector<PendingCommand> released;
    for (std::int64_t t = 1; t <= k_hold_ticks; ++t) {
        rig.host.tick();
        std::vector<ChatLine> more = rig.host.takeLocalChat();
        local.insert(local.end(), more.begin(), more.end());
        std::vector<PendingCommand> got = rig.host.takePendingCommands();
        if (t < k_hold_ticks) ASSERT_TRUE(got.empty()) << "released after tick " << t;
        released.insert(released.end(), got.begin(), got.end());
    }
    EXPECT_EQ(switchLines(local), expectedSwitchLines("cave", ModeKind::k_ffa));

    auto const passed = std::find_if(local.begin(), local.end(), [](ChatLine const& l) {
        return l.text.starts_with("vote passed: ");
    });
    auto const announced = std::find_if(local.begin(), local.end(), isSwitchLine);
    ASSERT_NE(passed, local.end());
    ASSERT_NE(announced, local.end());
    EXPECT_LT(passed - local.begin(), announced - local.begin());

    ASSERT_EQ(released.size(), 1u);
    EXPECT_EQ(released[0].from_agent, k_ego_agent_id);
    ASSERT_TRUE(std::holds_alternative<ChangeMapCommand>(released[0].command));
    EXPECT_EQ(std::get<ChangeMapCommand>(released[0].command).stem, "cave");
    EXPECT_EQ(std::get<ChangeMapCommand>(released[0].command).mode, ModeKind::k_ffa);
}

// The hold of a vote that passes on a joiner's ballot starts in the tick that passes it.
TEST(GameHostMapSwitchTest, AJoinersBallotStartsTheHoldInTheVerdictTick) {
    Rig rig(egoWorld());
    rig.host.configureServerInfo("s", "flat", 8, /*local_player_is_playing=*/true);
    Peer a{&rig.link.client()};
    rig.join(a, {&a}, "alpha", 1);
    ASSERT_NE(a.agent_id, k_unspawned_agent_id);
    rig.host.postLocalChat(ChatScope::k_all, "/vote map cave");
    ASSERT_TRUE(rig.host.voteRunning());
    ASSERT_FALSE(rig.host.pendingMapSwitch().has_value()) << "held before the vote passed";

    a.stream.send(encodeChat(ChatMessage{ChatScope::k_all, "/y"}));
    std::int64_t verdict_step = -1;
    std::vector<PendingCommand> released;
    for (std::int64_t step = 0; step < k_hold_ticks + 50 && released.empty(); ++step) {
        rig.pump({&a});
        if (verdict_step < 0 && !rig.host.voteRunning()) {
            verdict_step = step;
            std::optional<PendingMapSwitch> const held = rig.host.pendingMapSwitch();
            ASSERT_TRUE(held.has_value()) << "the passing tick did not start the hold";
            // Passed on the ballot in poll(), so this step's tick() already counted one off.
            EXPECT_EQ(held->remaining_ns, k_hold_ns - k_physics_tick_ns);
        } else if (verdict_step < 0) {
            EXPECT_FALSE(rig.host.pendingMapSwitch().has_value());
        }
        released = rig.host.takePendingCommands();
    }
    ASSERT_GE(verdict_step, 0) << "the vote never passed";
    ASSERT_EQ(released.size(), 1u);
    EXPECT_TRUE(std::holds_alternative<ChangeMapCommand>(released[0].command));

    auto const passed = std::find_if(a.chat.begin(), a.chat.end(), [](ChatLine const& l) {
        return l.text.starts_with("vote passed: ");
    });
    auto const announced = std::find_if(a.chat.begin(), a.chat.end(), isSwitchLine);
    ASSERT_NE(passed, a.chat.end());
    ASSERT_NE(announced, a.chat.end());
    EXPECT_LT(passed - a.chat.begin(), announced - a.chat.begin());
}

// --- smoke ---------------------------------------------------------------------------------

TEST(GameHostMapSwitchTest, SmokeAJoinersVotedMapReachesItOnlyAfterTheCountdown) {
    Rig rig(egoWorld());
    rig.host.configureServerInfo("s", "flat", 8, /*local_player_is_playing=*/true);
    Peer a{&rig.link.client()};
    std::vector<Peer*> const peers{&a};
    rig.join(a, peers, "alpha", 1);
    ASSERT_NE(a.agent_id, k_unspawned_agent_id);
    ASSERT_FALSE(a.welcome_generations.empty());
    std::uint32_t const old_generation = a.welcome_generations.back();

    a.stream.send(encodeChat(ChatMessage{ChatScope::k_all, "/vote map drop"}));
    for (int t = 0; t < 10 && !rig.host.voteRunning(); ++t) rig.pump(peers);
    ASSERT_TRUE(rig.host.voteRunning());
    rig.host.postLocalChat(ChatScope::k_all, "/y");

    // The session thread's loop: pump, then execute whatever the host released.
    std::optional<ChangeMapCommand> executed;
    for (std::int64_t t = 0; t < k_hold_ticks + 50 && !executed; ++t) {
        rig.pump(peers);
        for (ChangeMapCommand const& c : changeMaps(rig.host.takePendingCommands())) executed = c;
        if (!executed) {
            for (std::uint32_t g : a.welcome_generations) {
                ASSERT_EQ(g, old_generation) << "a map-change Welcome before the release";
            }
        }
    }
    ASSERT_TRUE(executed.has_value()) << "the voted map was never released";
    EXPECT_EQ(executed->stem, "drop");
    EXPECT_EQ(switchLines(a.chat), expectedSwitchLines("drop", ModeKind::k_tdm));

    rig.host.changeMap(executed->stem, makeFlatMap(), egoWorld());
    rig.pump(peers, 10);
    EXPECT_NE(a.welcome_generations.back(), old_generation)
        << "the joiner never got the new map's Welcome";
}

}  // namespace
}  // namespace unbound
