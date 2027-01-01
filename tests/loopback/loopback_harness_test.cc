/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// LoopbackHarness end to end: a listen host and joining clients run the app's own thread mains in
// one process behind the impairment relay; each test asserts on the players' dumps.
#include "tests/loopback/loopback_harness.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/shell/connect_progress.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/world/chat.hpp"
#include "tests/loopback/impair_relay.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_phase.hpp"

namespace unbound::loopback {
namespace {

using std::chrono::milliseconds;

Loadout const k_loadout = defaultLoadout(suit::SuitType::k_medium);

// The dump's lines starting with `prefix`.
std::vector<std::string> linesWith(std::string const& dump, std::string const& prefix) {
    std::vector<std::string> out;
    std::istringstream in(dump);
    for (std::string line; std::getline(in, line);) {
        if (line.rfind(prefix, 0) == 0) out.push_back(line);
    }
    return out;
}

// The x of a line's `pos_mm=<x>,<y>,<z>` field, in mm; nullopt without one.
std::optional<std::int64_t> posX(std::string const& line) {
    auto const at = line.find("pos_mm=");
    if (at == std::string::npos) return std::nullopt;
    return std::stoll(line.substr(at + 7));
}

// The x of player `who`'s own `self` line; nullopt without a body.
std::optional<std::int64_t> selfX(LoopbackHarness const& h, std::size_t who) {
    auto const lines = linesWith(h.dump(who), "self ");
    if (lines.size() != 1) return std::nullopt;
    return posX(lines.front());
}

// The x of the `agent <id>` line in player `who`'s dump; nullopt without one.
std::optional<std::int64_t> agentX(LoopbackHarness const& h, std::size_t who, std::uint64_t id) {
    auto const lines = linesWith(h.dump(who), "agent " + std::to_string(id) + " ");
    if (lines.size() != 1) return std::nullopt;
    return posX(lines.front());
}

// The y of a line's `pos_mm=<x>,<y>,<z>` field, in mm; nullopt without one.
std::optional<std::int64_t> posY(std::string const& line) {
    auto const at = line.find("pos_mm=");
    if (at == std::string::npos) return std::nullopt;
    auto const comma = line.find(',', at);
    if (comma == std::string::npos) return std::nullopt;
    return std::stoll(line.substr(comma + 1));
}

// Waits until player `who` stands on the flat map (its `self` z is 0): a spawn starts 10 m up.
bool waitLanded(LoopbackHarness const& h, std::size_t who) {
    return h.waitFor(who, [&](SessionView const&) {
        auto const lines = linesWith(h.dump(who), "self ");
        return lines.size() == 1 && lines.front().find(",0 armor=") != std::string::npos;
    });
}

// The agent id player `who` sees as its own.
std::uint64_t agentOf(LoopbackHarness const& h, std::size_t who) {
    return h.view(who).local.agent_id.value_or(~std::uint64_t{0});
}

// Builds a harness, or nullptr when this machine has no loopback UDP.
std::unique_ptr<LoopbackHarness> makeHarness(HostSpec spec, std::string* why) {
    try {
        return std::make_unique<LoopbackHarness>(std::move(spec));
    } catch (std::exception const& e) {
        *why = e.what();
        return nullptr;
    }
}

#define MAKE_HARNESS(name, spec)                \
    std::string name##_why;                     \
    auto name = makeHarness(spec, &name##_why); \
    if (!name) GTEST_SKIP() << "no loopback UDP here: " << name##_why

// Team 1 for the host and client 1, team 2 for client 2, then everybody spawns, spread along x.
void teamUpAndSpawn(LoopbackHarness& h) {
    ASSERT_TRUE(h.pickTeam(0, 1));
    ASSERT_TRUE(h.spawn(0, 0.0, 0.0, k_loadout)) << "the host never spawned";
    for (std::size_t who = 1; who <= h.clientCount(); ++who) {
        auto const team = static_cast<std::uint8_t>(who == 2 ? 2 : 1);
        ASSERT_TRUE(h.pickTeam(who, team));
        ASSERT_TRUE(h.spawn(who, 20.0 * static_cast<double>(who), 0.0, k_loadout))
            << "client " << who << " never spawned";
    }
}

TEST(LoopbackHarnessTest, ClientsAreNumberedFromOneAndCountedAndTeardownReturns) {
    MAKE_HARNESS(h, HostSpec{});
    EXPECT_EQ(h->clientCount(), 0U);
    EXPECT_EQ(h->addClient("one"), std::optional<std::size_t>{1});
    EXPECT_EQ(h->addClient("two"), std::optional<std::size_t>{2});
    EXPECT_EQ(h->clientCount(), 2U);
    EXPECT_TRUE(h->view(1).connect.connected);
    EXPECT_TRUE(h->view(2).connect.connected);
    h.reset();  // the destructor stops everything and returns
}

TEST(LoopbackHarnessTest, HostHasNoTeamAndNoBodyAtStart) {
    MAKE_HARNESS(h, HostSpec{});
    EXPECT_FALSE(h->view(0).local.has_body);
    EXPECT_TRUE(linesWith(h->dump(0), "self ").empty());
}

TEST(LoopbackHarnessTest, SpawnRightAfterPickTeamSucceeds) {
    MAKE_HARNESS(h, HostSpec{});
    ASSERT_EQ(h->addClient("one"), std::optional<std::size_t>{1});
    teamUpAndSpawn(*h);  // spawn published at once after pickTeam
    EXPECT_TRUE(h->view(1).local.has_body) << h->dump(1);
}

TEST(LoopbackHarnessTest, EveryoneSpawnsSeesTheOthersAndClientsShowTheirPickedTeam) {
    MAKE_HARNESS(h, HostSpec{});
    ASSERT_EQ(h->addClient("one"), std::optional<std::size_t>{1});
    ASSERT_EQ(h->addClient("two"), std::optional<std::size_t>{2});
    teamUpAndSpawn(*h);

    EXPECT_EQ(h->view(0).local.server_team, 1);
    EXPECT_TRUE(h->waitFor(1, [](SessionView const& v) { return v.local.server_team == 1; }));
    EXPECT_TRUE(h->waitFor(2, [](SessionView const& v) { return v.local.server_team == 2; }));

    std::vector<std::uint64_t> ids;
    for (std::size_t who = 0; who <= 2; ++who) {
        EXPECT_TRUE(h->view(who).local.has_body) << who;
        ASSERT_TRUE(h->view(who).local.agent_id.has_value()) << who;
        ids.push_back(agentOf(*h, who));
    }
    EXPECT_NE(ids[0], ids[1]);
    EXPECT_NE(ids[1], ids[2]);
    EXPECT_NE(ids[0], ids[2]);

    for (std::size_t who = 0; who <= 2; ++who) {
        EXPECT_TRUE(h->waitFor(who,
                               [&](SessionView const&) {
                                   std::string const dump = h->dump(who);
                                   if (linesWith(dump, "self ").size() != 1) return false;
                                   if (linesWith(dump, "agent ").size() != 2) return false;
                                   for (std::size_t other = 0; other <= 2; ++other) {
                                       if (other == who) continue;
                                       auto const id = std::to_string(ids[other]);
                                       if (linesWith(dump, "agent " + id + " ").size() != 1)
                                           return false;
                                   }
                                   return true;
                               }))
            << "player " << who << ":\n"
            << h->dump(who);
    }
}

TEST(LoopbackHarnessTest, ChatOfOneClientReachesTheOtherClientAndTheHost) {
    MAKE_HARNESS(h, HostSpec{});
    ASSERT_TRUE(h->addClient("one").has_value());
    ASSERT_TRUE(h->addClient("two").has_value());
    teamUpAndSpawn(*h);

    h->say(1, "hello there");
    std::string const line = "chat " + std::to_string(agentOf(*h, 1)) + " all hello there";
    for (std::size_t who : {std::size_t{2}, std::size_t{0}}) {
        EXPECT_TRUE(h->waitFor(
            who, [&](SessionView const&) { return linesWith(h->dump(who), line).size() == 1; }))
            << "player " << who << " lacks '" << line << "':\n"
            << h->dump(who);
    }
}

TEST(LoopbackHarnessTest, PlayedMoveWalksTheClientAndTheOtherClientSeesIt) {
    MAKE_HARNESS(h, HostSpec{});
    ASSERT_TRUE(h->addClient("one").has_value());
    ASSERT_TRUE(h->addClient("two").has_value());
    teamUpAndSpawn(*h);
    std::uint64_t const mover = agentOf(*h, 1);
    ASSERT_TRUE(
        h->waitFor(2, [&](SessionView const&) { return agentX(*h, 2, mover).has_value(); }));
    ASSERT_TRUE(waitLanded(*h, 1)) << h->dump(1);
    std::optional<std::int64_t> const start = selfX(*h, 1);
    ASSERT_TRUE(start.has_value());

    EXPECT_EQ(h->play(1, "move:f:1000@0"), std::nullopt);
    EXPECT_TRUE(h->waitFor(
        1,
        [&](SessionView const&) {
            auto const x = selfX(*h, 1);
            return x.has_value() && *x - *start >= 1000;
        },
        milliseconds(2000)))
        << "client 1 did not walk 1 m along +x:\n"
        << h->dump(1);
    EXPECT_TRUE(h->waitFor(2,
                           [&](SessionView const&) {
                               auto const x = agentX(*h, 2, mover);
                               return x.has_value() && *x - *start >= 1000;
                           }))
        << "client 2 never saw client 1 move:\n"
        << h->dump(2);
    h->stop(1);
}

TEST(LoopbackHarnessTest, PlayRefusesAimActionsAndMalformedScripts) {
    MAKE_HARNESS(h, HostSpec{});
    EXPECT_EQ(h->play(0, "aim_at:0@0"),
              std::optional<std::string>{"aim_at, aim_lead and aim_point need the scene runner"});
    std::optional<std::string> const malformed = h->play(0, "not_an_action@@x");
    ASSERT_TRUE(malformed.has_value());
    EXPECT_FALSE(malformed->empty());
    h->stop(0);  // nothing is driven: no effect
}

TEST(LoopbackHarnessTest, ImpairedClientConnectsSpawnsSeesAndHearsTheOthersSmoke) {
    MAKE_HARNESS(h, HostSpec{});
    ASSERT_TRUE(h->addClient("clear").has_value());
    Impairment const rough{.delay_ms = 50, .jitter_ms = 10, .loss_pct = 5.0};
    ASSERT_EQ(h->addClient("rough", rough, rough), std::optional<std::size_t>{2})
        << "the impaired client never connected";
    teamUpAndSpawn(*h);

    std::uint64_t const clear = agentOf(*h, 1);
    std::uint64_t const impaired = agentOf(*h, 2);
    EXPECT_TRUE(h->waitFor(2, [&](SessionView const&) { return agentX(*h, 2, clear).has_value(); }))
        << h->dump(2);
    EXPECT_TRUE(h->waitFor(1, [&](SessionView const&) {
        return agentX(*h, 1, impaired).has_value();
    })) << h->dump(1);

    h->say(1, "over the bad link");
    std::string const line = "chat " + std::to_string(clear) + " all over the bad link";
    EXPECT_TRUE(h->waitFor(2, [&](SessionView const&) {
        return linesWith(h->dump(2), line).size() == 1;
    })) << h->dump(2);
}

TEST(LoopbackHarnessTest, ClientHearsChatAgainAfterAnOutageEnds) {
    MAKE_HARNESS(h, HostSpec{});
    ASSERT_TRUE(h->addClient("one").has_value());
    ASSERT_TRUE(h->addClient("two").has_value());
    teamUpAndSpawn(*h);

    Impairment const cut{.loss_pct = 100.0};
    h->setImpairment(1, cut, cut);
    std::this_thread::sleep_for(milliseconds(1000));
    h->setImpairment(1, {}, {});

    h->say(2, "after the outage");
    EXPECT_TRUE(h->waitFor(1, [&](SessionView const&) {
        auto const lines = linesWith(h->dump(1), "chat ");
        for (auto const& l : lines) {
            if (l.size() >= 16 && l.compare(l.size() - 16, 16, "after the outage") == 0) {
                return true;
            }
        }
        return false;
    })) << h->dump(1);
}

// The rebuild names the map in its path form, and a client leaves for a name it cannot load. The
// harness's map is no file, so both sides start under that form, as the app's do.
TEST(LoopbackHarnessTest, HostModeCommandReachesAClient) {
    MAKE_HARNESS(h, HostSpec{.map_name = "maps/test.map.ubd"});
    ASSERT_TRUE(h->addClient("one").has_value());
    h->say(0, "/mode ffa");
    EXPECT_TRUE(h->waitFor(1, [&](SessionView const&) {
        auto const match = linesWith(h->dump(1), "match ");
        return match.size() == 1 && match.front().rfind("match mode=ffa ", 0) == 0;
    })) << h->dump(1);
    EXPECT_EQ(h->view(1).connect.refusal, ConnectRefusal::k_none) << "the client left";
}

TEST(LoopbackHarnessTest, RuleOverlayAppliesOverTheModeRulesOnTheHost) {
    MAKE_HARNESS(h, (HostSpec{.mode = ModeKind::k_tdm,
                              .rule_overlay = {{"score_limit", 3}, {"warmup_s", 5}}}));
    ASSERT_TRUE(h->pickTeam(0, 1));
    ASSERT_TRUE(h->spawn(0, 0.0, 0.0, k_loadout));
    h->say(0, "/ready");
    ASSERT_TRUE(h->waitFor(
        0, [](SessionView const& v) { return v.match.phase == MatchPhase::k_live; },
        std::chrono::seconds{20}))
        << h->dump(0);
    EXPECT_EQ(h->view(0).match.team_scores[1], 3) << h->dump(0);
}

TEST(LoopbackHarnessTest, RoamSpawnsAfterTeamZeroForHostAndClient) {
    MAKE_HARNESS(h, HostSpec{.mode = ModeKind::k_roam});
    ASSERT_TRUE(h->addClient("one").has_value());
    ASSERT_TRUE(h->pickTeam(0, 0));
    EXPECT_TRUE(h->spawn(0, 0.0, 0.0, k_loadout)) << h->dump(0);
    ASSERT_TRUE(h->pickTeam(1, 0));
    EXPECT_TRUE(h->spawn(1, 20.0, 0.0, k_loadout)) << h->dump(1);
}

TEST(LoopbackHarnessTest, SpawnStartsAboveTheSurfaceAndLands) {
    MAKE_HARNESS(h, HostSpec{});
    ASSERT_TRUE(h->pickTeam(0, 1));
    ASSERT_TRUE(h->spawn(0, 0.0, 0.0, k_loadout));
    auto const first = linesWith(h->dump(0), "self ");
    ASSERT_EQ(first.size(), 1U);
    EXPECT_EQ(first.front().find(",0 armor="), std::string::npos)
        << "the body should start above the z = 0 surface: " << first.front();
    EXPECT_TRUE(waitLanded(*h, 0)) << h->dump(0);
}

TEST(LoopbackHarnessTest, PlayedMoveFollowsTheScriptLookYaw) {
    MAKE_HARNESS(h, HostSpec{});
    ASSERT_TRUE(h->addClient("one").has_value());
    teamUpAndSpawn(*h);
    ASSERT_TRUE(waitLanded(*h, 1)) << h->dump(1);
    auto const self = [&] { return linesWith(h->dump(1), "self ").at(0); };
    std::int64_t const x0 = *posX(self());
    std::int64_t const y0 = *posY(self());

    EXPECT_EQ(h->play(1, "look:90,0@0,move:f:1000@0"), std::nullopt);
    EXPECT_TRUE(h->waitFor(
        1, [&](SessionView const&) { return *posY(self()) - y0 >= 1000; }, milliseconds(2000)))
        << "yaw 90 did not walk client 1 along +y:\n"
        << h->dump(1);
    EXPECT_LT(std::abs(*posX(self()) - x0), *posY(self()) - y0)
        << "the walk should run mostly along +y: " << self();
    h->stop(1);
}

TEST(LoopbackHarnessTest, ServerChatLinesCarryTheServerAgentId) {
    MAKE_HARNESS(h, HostSpec{});
    ASSERT_TRUE(h->addClient("one").has_value());
    teamUpAndSpawn(*h);
    h->say(0, "/vote spec one");
    std::string const prefix = "chat " + std::to_string(k_server_chat_agent_id) + " ";
    EXPECT_TRUE(h->waitFor(1, [&](SessionView const&) {
        return !linesWith(h->dump(1), prefix).empty();
    })) << h->dump(1);
}

}  // namespace
}  // namespace unbound::loopback
