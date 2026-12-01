/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// GameHost's scripted-bot members: setBotInput, setBotIdentity, placeAgent.
namespace unbound {
namespace {

struct Rig {
    LoopbackLink link;
    GameHost host;

    explicit Rig(WorldState initial)
        : host(
              makeFlatMap(), std::move(initial), &link.server(),
              [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5) {}

    void step(int ticks = 1) {
        for (int t = 0; t < ticks; ++t) {
            link.advance();
            host.poll();
            host.tick();
        }
    }
};

WorldState twoAgents() {
    WorldState w;
    w.agents.push_back(makeAgent(0.0, 0.0, k_ego_agent_id));
    w.agents.push_back(makeAgent(500.0, 0.0, 1));
    return w;
}

WorldState threeAgents() {
    WorldState w = twoAgents();
    w.agents.push_back(makeAgent(-500.0, 0.0, 2));
    return w;
}

PlayerInputState moveRight() {
    PlayerInputState in;
    in.controls.move_right = true;
    in.controls.jet_held = true;
    return in;
}

PlayerInputState moveLeft() {
    PlayerInputState in;
    in.controls.move_left = true;
    in.controls.jet_held = true;
    return in;
}

PlayerState const* agentOf(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

AgentIdentity identityOf(std::string name, Color body, Color effect) {
    AgentIdentity id;
    id.name = std::move(name);
    id.body_color = body;
    id.effect_color = effect;
    return id;
}

std::optional<AgentIdentity> rosterEntry(std::vector<AgentIdentity> const& roster,
                                         std::uint64_t id) {
    for (AgentIdentity const& e : roster) {
        if (e.agent_id == id) return e;
    }
    return std::nullopt;
}

// One joiner's Hello -> Welcome -> SpawnRequest -> spawned Welcome on `link.client()`; returns its
// agent id (k_unspawned_agent_id on timeout).
std::uint64_t handshake(Rig& rig) {
    Channel& client = rig.link.client();
    client.send(encodeHello());
    std::uint64_t my_id = k_unspawned_agent_id;
    for (int t = 0; t < 200 && my_id == k_unspawned_agent_id; ++t) {
        rig.step();
        for (auto& [from, dg] : client.receive()) {
            if (messageType(dg) != MessageType::k_welcome) continue;
            std::uint64_t const id = decodeWelcomeAgentId(dg);
            if (id == k_unspawned_agent_id) {
                client.send(encodeSpawnRequest(
                    SpawnRequestData{defaultLoadout(suit::SuitType::k_light), 0, 0}));
            } else {
                my_id = id;
            }
        }
    }
    return my_id;
}

TEST(GameHostSetBotInput, BotMovesAndKeepsMovingWithoutANewCall) {
    Rig idle(twoAgents());
    Rig once(twoAgents());
    Rig every(twoAgents());
    once.host.setBotInput(1, moveRight());
    for (int t = 0; t < 40; ++t) {
        every.host.setBotInput(1, moveRight());
        idle.step();
        once.step();
        every.step();
        EXPECT_EQ(worldSignature(once.host.state()), worldSignature(every.host.state()))
            << "tick " << t;
    }
    EXPECT_NE(worldSignature(once.host.state()), worldSignature(idle.host.state()));
}

TEST(GameHostSetBotInput, EgoInputIsLocalInput) {
    Rig bot_path(twoAgents());
    Rig local_path(twoAgents());
    for (int t = 0; t < 30; ++t) {
        bot_path.host.setBotInput(k_ego_agent_id, egoInput(t));
        local_path.host.setLocalInput(egoInput(t));
        bot_path.step();
        local_path.step();
        EXPECT_EQ(worldSignature(bot_path.host.state()), worldSignature(local_path.host.state()))
            << "tick " << t;
    }
}

TEST(GameHostSetBotInput, SecondCallBeforeATickReplacesTheFirst) {
    Rig replaced(twoAgents());
    Rig only_second(twoAgents());
    replaced.host.setBotInput(1, moveRight());
    replaced.host.setBotInput(1, moveLeft());
    only_second.host.setBotInput(1, moveLeft());
    for (int t = 0; t < 20; ++t) {
        replaced.step();
        only_second.step();
        EXPECT_EQ(worldSignature(replaced.host.state()), worldSignature(only_second.host.state()))
            << "tick " << t;
    }
}

TEST(GameHostSetBotIdentity, RecordFeedCarriesTheRosterEntryAfterOneTick) {
    Rig rig(twoAgents());
    rig.host.setRecordFeed(true);
    (void)rig.host.takeRecordFeed();
    Color const body{10, 20, 30, 255};
    Color const effect{40, 50, 60, 255};
    rig.host.setBotIdentity(1, identityOf("Bravo", body, effect));
    rig.step();
    std::optional<AgentIdentity> entry;
    for (std::vector<std::byte> const& dg : rig.host.takeRecordFeed()) {
        if (messageType(dg) != MessageType::k_roster) continue;
        if (auto e = rosterEntry(decodeRoster(dg), 1)) entry = e;
    }
    ASSERT_TRUE(entry.has_value());
    EXPECT_EQ(entry->name, "Bravo");
    EXPECT_EQ(entry->body_color, body);
    EXPECT_EQ(entry->effect_color, effect);
}

TEST(GameHostSetBotIdentity, RosterListsEgoFirstThenBotsAscending) {
    Rig rig(threeAgents());
    rig.host.setLocalIdentity(identityOf("Alpha", Color{1, 1, 1, 255}, Color{2, 2, 2, 255}));
    rig.host.setBotIdentity(2, identityOf("Charlie", Color{3, 3, 3, 255}, Color{4, 4, 4, 255}));
    rig.host.setBotIdentity(1, identityOf("Bravo", Color{5, 5, 5, 255}, Color{6, 6, 6, 255}));
    std::vector<AgentIdentity> const roster = rig.host.roster();
    ASSERT_EQ(roster.size(), 3U);
    EXPECT_EQ(roster[0].agent_id, k_ego_agent_id);
    EXPECT_EQ(roster[0].name, "Alpha");
    EXPECT_EQ(roster[1].agent_id, 1U);
    EXPECT_EQ(roster[1].name, "Bravo");
    EXPECT_EQ(roster[2].agent_id, 2U);
    EXPECT_EQ(roster[2].name, "Charlie");
}

TEST(GameHostSetBotIdentity, RosterListsEgoThenJoinersThenBotsAscending) {
    Rig rig(threeAgents());
    std::uint64_t const joiner_id = handshake(rig);
    ASSERT_NE(joiner_id, k_unspawned_agent_id);
    rig.link.client().send(encodePlayerInfo(AgentIdentity{.agent_id = 999, .name = "joiny"}));
    rig.step(5);
    rig.host.setLocalIdentity(identityOf("Alpha", Color{1, 1, 1, 255}, Color{2, 2, 2, 255}));
    rig.host.setBotIdentity(2, identityOf("Charlie", Color{3, 3, 3, 255}, Color{4, 4, 4, 255}));
    rig.host.setBotIdentity(1, identityOf("Bravo", Color{5, 5, 5, 255}, Color{6, 6, 6, 255}));
    std::vector<AgentIdentity> const roster = rig.host.roster();
    ASSERT_EQ(roster.size(), 4U);
    EXPECT_EQ(roster[0].agent_id, k_ego_agent_id);
    EXPECT_EQ(roster[1].agent_id, joiner_id);
    EXPECT_EQ(roster[1].name, "joiny");
    EXPECT_EQ(roster[2].agent_id, 1U);
    EXPECT_EQ(roster[3].agent_id, 2U);
}

TEST(GameHostSetBotIdentity, IdentityAgentIdFieldIsIgnored) {
    Rig rig(twoAgents());
    AgentIdentity id = identityOf("Bravo", Color{5, 5, 5, 255}, Color{6, 6, 6, 255});
    id.agent_id = 7;
    rig.host.setBotIdentity(1, id);
    std::vector<AgentIdentity> const roster = rig.host.roster();
    ASSERT_EQ(roster.size(), 1U);
    EXPECT_EQ(roster[0].agent_id, 1U);
}

TEST(GameHostSetBotIdentity, SecondCallReplacesTheFirst) {
    Rig rig(twoAgents());
    rig.host.setBotIdentity(1, identityOf("Bravo", Color{5, 5, 5, 255}, Color{6, 6, 6, 255}));
    Color const body{7, 8, 9, 255};
    rig.host.setBotIdentity(1, identityOf("Delta", body, Color{6, 6, 6, 255}));
    std::vector<AgentIdentity> const roster = rig.host.roster();
    ASSERT_EQ(roster.size(), 1U);
    EXPECT_EQ(roster[0].name, "Delta");
    EXPECT_EQ(roster[0].body_color, body);
}

TEST(GameHostSetBotIdentity, ScoreboardNameFollows) {
    Rig rig(twoAgents());
    rig.host.setBotIdentity(1, identityOf("Bravo", Color{5, 5, 5, 255}, Color{6, 6, 6, 255}));
    rig.step();
    bool found = false;
    for (ScoreEntryData const& row : rig.host.scores()) {
        if (row.agent_id != 1) continue;
        found = true;
        EXPECT_EQ(row.name, "Bravo");
    }
    EXPECT_TRUE(found);
}

TEST(GameHostSetBotIdentity, ChangeMapDropsBotEntries) {
    Rig rig(threeAgents());
    rig.host.setLocalIdentity(identityOf("Alpha", Color{1, 1, 1, 255}, Color{2, 2, 2, 255}));
    rig.host.setBotIdentity(1, identityOf("Bravo", Color{5, 5, 5, 255}, Color{6, 6, 6, 255}));
    rig.host.setBotIdentity(2, identityOf("Charlie", Color{3, 3, 3, 255}, Color{4, 4, 4, 255}));
    rig.step();
    rig.host.changeMap("other", makeFlatMap(), WorldState{});
    std::vector<AgentIdentity> const roster = rig.host.roster();
    EXPECT_FALSE(rosterEntry(roster, 1).has_value());
    EXPECT_FALSE(rosterEntry(roster, 2).has_value());
}

TEST(GameHostPlaceAgent, LivingBotIsAtThePlacedStateAndSteppedFromIt) {
    Rig rig(twoAgents());
    PlayerState const placed = makeAgent(-700.0, 0.0, 1);
    ASSERT_TRUE(rig.host.placeAgent(1, placed));
    PlayerState const* before = agentOf(rig.host.state(), 1);
    ASSERT_NE(before, nullptr);
    EXPECT_QUANTITY_EQ(before->live.body.position.x, placed.live.body.position.x);
    EXPECT_QUANTITY_EQ(before->live.body.position.y, placed.live.body.position.y);
    EXPECT_QUANTITY_EQ(before->live.body.position.z, placed.live.body.position.z);
    rig.step();
    PlayerState const* after = agentOf(rig.host.state(), 1);
    ASSERT_NE(after, nullptr);
    // Stepped from the placed spot (x = -700 mm), not from its old one (x = +500 mm).
    EXPECT_LT(after->live.body.position.x, 0 * mm);
}

TEST(GameHostPlaceAgent, SpectatingEgoIsRefusedAndGetsNoBody) {
    WorldState w;
    w.agents.push_back(makeAgent(500.0, 0.0, 1));
    Rig rig(std::move(w));
    rig.host.spectateLocal();
    EXPECT_FALSE(rig.host.placeAgent(k_ego_agent_id, makeAgent(0.0, 0.0, k_ego_agent_id)));
    EXPECT_FALSE(hasAgent(rig.host.state(), k_ego_agent_id));
    rig.step();
    EXPECT_FALSE(hasAgent(rig.host.state(), k_ego_agent_id));
}

}  // namespace
}  // namespace unbound
