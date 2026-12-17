/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/local_record.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/server/record_feed.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/world.hpp"

// LocalRecordFeed: one tick's record messages built from an in-process GameServer.
namespace unbound {
namespace {

using Datagrams = std::vector<std::vector<std::byte>>;

constexpr std::uint64_t k_bot_id = 7;

std::vector<MessageType> const k_convergent_order = {
    MessageType::k_roster,       MessageType::k_spawn_markers, MessageType::k_stats,
    MessageType::k_session_info, MessageType::k_match_state,   MessageType::k_sim_rules};

bool isConvergent(MessageType type) {
    return std::find(k_convergent_order.begin(), k_convergent_order.end(), type) !=
           k_convergent_order.end();
}

std::vector<MessageType> typesOf(Datagrams const& feed) {
    std::vector<MessageType> out;
    for (std::vector<std::byte> const& dg : feed) out.push_back(messageType(dg));
    return out;
}

std::vector<MessageType> convergentTypesOf(Datagrams const& feed) {
    std::vector<MessageType> out;
    for (MessageType type : typesOf(feed)) {
        if (isConvergent(type)) out.push_back(type);
    }
    return out;
}

std::vector<std::byte> const* firstOf(Datagrams const& feed, MessageType type) {
    for (std::vector<std::byte> const& dg : feed) {
        if (messageType(dg) == type) return &dg;
    }
    return nullptr;
}

struct Rig {
    GameServer server;
    LocalRecordFeed feed;
    LocalRecordFacts facts;

    explicit Rig(ModeKind mode = ModeKind::k_roam)
        : server(makeFlatMap(), worldWithABot(), k_server_history_capacity) {
        server.setModeRules(rulesFor(mode));
        facts.roster = {AgentIdentity{.name = "ego", .body_color = {1, 2, 3, 255}}};
        facts.session.map_name = "maps/flat.map.ubd";
        facts.session.respawn_delay_s = 2.0;
    }

    static WorldState worldWithABot() {
        WorldState initial;
        initial.agents = {makeAgent(0.0, 0.0, k_ego_agent_id), makeAgent(3000.0, 0.0, k_bot_id)};
        return initial;
    }

    Datagrams step(std::vector<ChatLine> const& chat = {}) {
        server.tick();
        return feed.afterTick(server, facts, chat, {});
    }
};

TEST(LocalRecordFeedTest, TheFirstCallEndsWithTheSixConvergentMessagesInOrder) {
    Rig rig;
    Datagrams const feed = rig.step();

    std::vector<MessageType> const types = typesOf(feed);
    ASSERT_GE(types.size(), k_convergent_order.size());
    EXPECT_EQ(
        std::vector<MessageType>(
            types.end() - static_cast<std::ptrdiff_t>(k_convergent_order.size()), types.end()),
        k_convergent_order);
    EXPECT_EQ(convergentTypesOf(feed), k_convergent_order) << "each exactly once";
}

TEST(LocalRecordFeedTest, TheConvergentMessagesCarryTheFactsAndTheServersState) {
    Rig rig;
    rig.facts.mode_changes = 3;
    Datagrams const feed = rig.step();

    std::vector<std::byte> const* roster = firstOf(feed, MessageType::k_roster);
    ASSERT_NE(roster, nullptr);
    std::vector<AgentIdentity> const identities = decodeRoster(*roster);
    ASSERT_EQ(identities.size(), 1u);
    EXPECT_EQ(identities[0].name, "ego");

    std::vector<std::byte> const* markers = firstOf(feed, MessageType::k_spawn_markers);
    ASSERT_NE(markers, nullptr);
    EXPECT_TRUE(decodeSpawnMarkers(*markers).empty());

    std::vector<std::byte> const* stats = firstOf(feed, MessageType::k_stats);
    ASSERT_NE(stats, nullptr);
    std::vector<ScoreEntryData> const rows = decodeStats(*stats);
    std::vector<ScoreEntryData> const expected_rows = scoreEntries(rig.server);
    ASSERT_EQ(rows.size(), expected_rows.size());
    for (std::size_t i = 0; i < rows.size(); ++i) {
        EXPECT_EQ(rows[i].agent_id, expected_rows[i].agent_id);
    }

    std::vector<std::byte> const* session = firstOf(feed, MessageType::k_session_info);
    ASSERT_NE(session, nullptr);
    SessionInfoData const info = decodeSessionInfo(*session);
    EXPECT_EQ(info.map_name, "maps/flat.map.ubd");
    EXPECT_EQ(info.respawn_delay_s, 2.0);

    std::vector<std::byte> const* match = firstOf(feed, MessageType::k_match_state);
    ASSERT_NE(match, nullptr);
    MatchStateData const state = decodeMatchState(*match);
    EXPECT_EQ(state.mode_changes, 3u);
    EXPECT_EQ(state.mode, rig.server.matchStateData().mode);
    EXPECT_EQ(state.phase, rig.server.match().phase);

    std::vector<std::byte> const* rules = firstOf(feed, MessageType::k_sim_rules);
    ASSERT_NE(rules, nullptr);
    SimRulesData const sim = decodeSimRules(*rules);
    EXPECT_EQ(sim.phase, rig.server.match().phase);
    EXPECT_EQ(sim.friendly_fire, rig.server.state().rules.friendly_fire);
}

TEST(LocalRecordFeedTest, AnUnchangedNextCallEmitsNoConvergentMessage) {
    Rig rig;
    (void)rig.step();
    EXPECT_TRUE(convergentTypesOf(rig.step()).empty());
}

TEST(LocalRecordFeedTest, ARosterChangeEmitsTheRosterOnly) {
    Rig rig;
    (void)rig.step();
    (void)rig.step();
    rig.facts.roster[0].name = "renamed";

    Datagrams const feed = rig.step();

    EXPECT_EQ(convergentTypesOf(feed), std::vector<MessageType>{MessageType::k_roster});
    std::vector<std::byte> const* roster = firstOf(feed, MessageType::k_roster);
    ASSERT_NE(roster, nullptr);
    EXPECT_EQ(decodeRoster(*roster).at(0).name, "renamed");
}

TEST(LocalRecordFeedTest, ASessionInfoChangeEmitsTheSessionInfoOnly) {
    Rig rig;
    (void)rig.step();
    rig.facts.session.map_name = "maps/other.map.ubd";

    Datagrams const feed = rig.step();

    EXPECT_EQ(convergentTypesOf(feed), std::vector<MessageType>{MessageType::k_session_info});
}

TEST(LocalRecordFeedTest, AModeChangeCountEmitsTheMatchStateOnly) {
    Rig rig;
    (void)rig.step();
    rig.facts.mode_changes = 1;

    Datagrams const feed = rig.step();

    EXPECT_EQ(convergentTypesOf(feed), std::vector<MessageType>{MessageType::k_match_state});
    std::vector<std::byte> const* match = firstOf(feed, MessageType::k_match_state);
    ASSERT_NE(match, nullptr);
    EXPECT_EQ(decodeMatchState(*match).mode_changes, 1u);
}

TEST(LocalRecordFeedTest, AMatchPhaseChangeEmitsTheSimRulesAndNoUnchangedGroupMessage) {
    Rig rig(ModeKind::k_ffa);
    (void)rig.step();
    MatchPhase const before = rig.server.match().phase;
    ASSERT_EQ(before, MatchPhase::k_warmup) << "test setup: ffa starts at warmup";
    // roam pins the phase live at once: the next call sees a phase change between ticks.
    rig.server.setModeRules(rulesFor(ModeKind::k_roam));
    Datagrams const feed = rig.step();
    ASSERT_NE(rig.server.match().phase, before) << "test setup: the phase did not change";

    std::vector<MessageType> const convergent = convergentTypesOf(feed);
    std::vector<std::byte> const* rules = firstOf(feed, MessageType::k_sim_rules);
    ASSERT_NE(rules, nullptr) << "a phase change must emit the sim rules";
    EXPECT_EQ(decodeSimRules(*rules).phase, rig.server.match().phase);
    for (MessageType type : {MessageType::k_roster, MessageType::k_spawn_markers,
                             MessageType::k_stats, MessageType::k_session_info}) {
        EXPECT_EQ(std::count(convergent.begin(), convergent.end(), type), 0)
            << static_cast<int>(type);
    }
}

TEST(LocalRecordFeedTest, TheCadenceCallEmitsAllSixAndCallsBetweenNeverSpawnMarkersOrStats) {
    Rig rig;
    (void)rig.step();
    for (std::uint64_t i = 1; i < k_roster_rebroadcast_ticks; ++i) {
        std::vector<MessageType> const convergent = convergentTypesOf(rig.step());
        EXPECT_EQ(std::count(convergent.begin(), convergent.end(), MessageType::k_spawn_markers), 0)
            << "call " << i;
        EXPECT_EQ(std::count(convergent.begin(), convergent.end(), MessageType::k_stats), 0)
            << "call " << i;
    }
    EXPECT_EQ(convergentTypesOf(rig.step()), k_convergent_order);
}

TEST(LocalRecordFeedTest, ResetMakesTheNextCallAFirstCall) {
    Rig rig;
    (void)rig.step();
    (void)rig.step();
    rig.feed.reset();

    EXPECT_EQ(convergentTypesOf(rig.step()), k_convergent_order);
    EXPECT_TRUE(convergentTypesOf(rig.step()).empty()) << "and the call after it is not";
}

TEST(LocalRecordFeedTest, ChatLinesPassThroughInOrderBeforeTheConvergentGroup) {
    Rig rig;
    std::vector<ChatLine> const chat = {
        ChatLine{.from_agent = k_ego_agent_id, .scope = ChatScope::k_all, .text = "hello"},
        ChatLine{.from_agent = k_bot_id, .scope = ChatScope::k_team, .text = "team line"}};

    Datagrams const feed = rig.step(chat);

    std::vector<ChatLine> lines;
    std::ptrdiff_t last_chat = -1;
    std::ptrdiff_t first_convergent = static_cast<std::ptrdiff_t>(feed.size());
    for (std::size_t i = 0; i < feed.size(); ++i) {
        MessageType const type = messageType(feed[i]);
        auto const at = static_cast<std::ptrdiff_t>(i);
        if (type == MessageType::k_chat_line) {
            lines.push_back(decodeChatLine(feed[i]));
            last_chat = at;
        }
        if (isConvergent(type)) first_convergent = std::min(first_convergent, at);
    }
    ASSERT_EQ(lines.size(), chat.size());
    for (std::size_t i = 0; i < chat.size(); ++i) {
        EXPECT_EQ(lines[i].from_agent, chat[i].from_agent);
        EXPECT_EQ(lines[i].scope, chat[i].scope);
        EXPECT_EQ(lines[i].text, chat[i].text);
    }
    EXPECT_LT(last_chat, first_convergent);
}

VoiceDelivery const k_said_all{
    k_ego_agent_id,
    VoiceCall{VoiceLineId::k_shazbot, VoiceAudience::k_all, VoicePlacement::k_radio}};
VoiceDelivery const k_said_team{
    k_bot_id, VoiceCall{VoiceLineId::k_quiet, VoiceAudience::k_team, VoicePlacement::k_radio}};

TEST(LocalRecordFeedTest, VoiceEntriesAddOnlyTheirVoiceLinesToTheSameTick) {
    Rig plain;
    Rig voiced;
    std::vector<ChatLine> const chat = {
        ChatLine{.from_agent = k_ego_agent_id, .scope = ChatScope::k_all, .text = "hello"}};
    std::vector<VoiceDelivery> const voice = {k_said_all};
    for (int t = 0; t < 3; ++t) {
        plain.server.tick();
        voiced.server.tick();
        Datagrams const without = plain.feed.afterTick(plain.server, plain.facts, chat, {});
        Datagrams const with = voiced.feed.afterTick(voiced.server, voiced.facts, chat, voice);
        Datagrams stripped;
        for (std::vector<std::byte> const& dg : with) {
            if (messageType(dg) != MessageType::k_voice_line) stripped.push_back(dg);
        }
        EXPECT_EQ(stripped, without) << "tick " << t;
        EXPECT_EQ(firstOf(without, MessageType::k_voice_line), nullptr) << "tick " << t;
    }
}

TEST(LocalRecordFeedTest, VoiceLinesFollowTheLastChatLineAndPrecedeTheConvergentGroup) {
    Rig rig;
    std::vector<ChatLine> const chat = {
        ChatLine{.from_agent = k_ego_agent_id, .scope = ChatScope::k_all, .text = "hello"},
        ChatLine{.from_agent = k_bot_id, .scope = ChatScope::k_team, .text = "team line"}};
    std::vector<VoiceDelivery> const voice = {k_said_all, k_said_team};

    rig.server.tick();
    Datagrams const feed = rig.feed.afterTick(rig.server, rig.facts, chat, voice);

    std::ptrdiff_t last_chat = -1;
    std::ptrdiff_t first_convergent = static_cast<std::ptrdiff_t>(feed.size());
    std::vector<std::ptrdiff_t> voice_at;
    std::vector<VoiceDelivery> decoded;
    for (std::size_t i = 0; i < feed.size(); ++i) {
        MessageType const type = messageType(feed[i]);
        auto const at = static_cast<std::ptrdiff_t>(i);
        if (type == MessageType::k_chat_line) last_chat = at;
        if (type == MessageType::k_voice_line) {
            voice_at.push_back(at);
            decoded.push_back(decodeVoiceLine(feed[i]));
            EXPECT_EQ(feed[i], encodeVoiceLine(voice[decoded.size() - 1]));
        }
        if (isConvergent(type)) first_convergent = std::min(first_convergent, at);
    }
    EXPECT_EQ(decoded, voice);
    ASSERT_EQ(voice_at.size(), 2u);
    ASSERT_GE(last_chat, 0);
    EXPECT_EQ(voice_at[0], last_chat + 1) << "right after the last chat line";
    EXPECT_EQ(voice_at[1], voice_at[0] + 1);
    EXPECT_EQ(first_convergent, voice_at[1] + 1) << "right before the first convergent datagram";
}

TEST(LocalRecordFeedTest, MatchEventsAndLoadoutsPassThroughInOrderBeforeChat) {
    Rig rig;
    (void)rig.step();
    std::uint64_t const added = rig.server.addAgent(makeAgent(-3000.0, 0.0));
    ASSERT_TRUE(rig.server.killAgent(k_bot_id));
    std::vector<ChatLine> const chat = {
        ChatLine{.from_agent = k_ego_agent_id, .scope = ChatScope::k_all, .text = "gg"}};

    // The kill lands on a following tick; feed every tick until the match events appear.
    Datagrams feed;
    std::vector<MatchEventData> events;
    std::vector<AgentLoadoutEntryData> loadouts;
    for (int i = 0; i < 20 && events.empty(); ++i) {
        rig.server.tick();
        loadouts.insert(loadouts.end(), rig.server.loadoutChanges().begin(),
                        rig.server.loadoutChanges().end());
        events = rig.server.matchEvents();
        feed = rig.feed.afterTick(rig.server, rig.facts, chat, {});
        if (!events.empty()) break;
    }
    ASSERT_FALSE(events.empty()) << "test setup: the kill made no match event";

    std::vector<MatchEventData> fed_events;
    std::ptrdiff_t last_event = -1;
    std::ptrdiff_t first_chat = static_cast<std::ptrdiff_t>(feed.size());
    for (std::size_t i = 0; i < feed.size(); ++i) {
        auto const at = static_cast<std::ptrdiff_t>(i);
        if (messageType(feed[i]) == MessageType::k_match_event) {
            fed_events.push_back(decodeMatchEvent(feed[i]));
            last_event = at;
        }
        if (messageType(feed[i]) == MessageType::k_chat_line) {
            first_chat = std::min(first_chat, at);
        }
    }
    ASSERT_EQ(fed_events.size(), events.size());
    for (std::size_t i = 0; i < events.size(); ++i) {
        EXPECT_EQ(fed_events[i].kind, events[i].kind);
        EXPECT_EQ(fed_events[i].subject_agent, events[i].subject_agent);
    }
    EXPECT_LT(last_event, first_chat);

    // The added agent's loadout went out on its own tick (possibly the kill's).
    ASSERT_TRUE(std::any_of(loadouts.begin(), loadouts.end(), [&](AgentLoadoutEntryData const& e) {
        return e.agent_id == added;
    })) << "test setup: the added agent made no loadout change";
}

TEST(LocalRecordFeedTest, LoadoutChangesComeFirstAndDecodeToTheServersRows) {
    Rig rig;
    (void)rig.step();
    std::uint64_t const added = rig.server.addAgent(makeAgent(-3000.0, 0.0));

    Datagrams const feed = rig.step();

    ASSERT_FALSE(rig.server.loadoutChanges().empty()) << "test setup: no loadout change";
    ASSERT_FALSE(feed.empty());
    EXPECT_EQ(messageType(feed.front()), MessageType::k_agent_loadouts);
    std::vector<std::uint64_t> fed_ids;
    for (std::vector<std::byte> const& dg : feed) {
        if (messageType(dg) != MessageType::k_agent_loadouts) continue;
        for (AgentLoadoutEntryData const& row : decodeAgentLoadouts(dg)) {
            fed_ids.push_back(row.agent_id);
        }
    }
    std::vector<std::uint64_t> expected_ids;
    for (AgentLoadoutEntryData const& row : rig.server.loadoutChanges()) {
        expected_ids.push_back(row.agent_id);
    }
    EXPECT_EQ(fed_ids, expected_ids);
    EXPECT_NE(std::find(fed_ids.begin(), fed_ids.end(), added), fed_ids.end());
}

TEST(LocalRecordFeedTest, ATickWithoutLoadoutChangesHasNoLoadoutMessage) {
    Rig rig;
    (void)rig.step();
    Datagrams const feed = rig.step();
    ASSERT_TRUE(rig.server.loadoutChanges().empty()) << "test setup: a loadout changed";
    EXPECT_EQ(firstOf(feed, MessageType::k_agent_loadouts), nullptr);
}

TEST(LocalRecordFeedTest, GameEventsAreTheRecordedDatagramsOfTheTicksEvents) {
    Rig rig;
    std::size_t ticks_with_events = 0;
    for (int t = 0; t < 300; ++t) {
        rig.server.setInput(k_ego_agent_id, egoInput(t));
        Datagrams const feed = rig.step();
        Datagrams fed;
        for (std::vector<std::byte> const& dg : feed) {
            if (messageType(dg) == MessageType::k_game_events) fed.push_back(dg);
        }
        Datagrams const expected = recordedGameEventDatagrams(rig.server.events(), 0);
        EXPECT_EQ(fed, expected) << "tick " << t;
        if (!expected.empty()) ++ticks_with_events;
    }
    EXPECT_GT(ticks_with_events, 0u) << "the firing ego produced no events; the test is vacuous";
}

}  // namespace
}  // namespace unbound
