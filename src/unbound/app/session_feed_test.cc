#include "src/unbound/app/session_feed.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/unbound/app/session_view.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/match_event.hpp"

// session_feed.hpp: applyViewMessage, the view-only messages of a recorded stream landing in the
// builder and the stream state (PLAN-replay-playback).
namespace unbound {
namespace {

constexpr std::int64_t k_stamp = 123'456'789;

struct Fixture {
    StreamViewState state;
    SessionViewBuilder view;
    void apply(std::vector<std::byte> const& datagram) {
        applyViewMessage(datagram, k_stamp, &state, &view);
    }
};

TEST(ApplyViewMessageTest, RosterLandsAsNamedTags) {
    Fixture f;
    f.apply(encodeRoster(
        {RosterEntryData{4, PlayerInfoData{"ada"}}, RosterEntryData{9, PlayerInfoData{"bob"}}}));
    auto const& roster = *f.view.current().roster;
    ASSERT_EQ(roster.size(), 2u);
    EXPECT_EQ(roster[0].agent_id, 4u);
    EXPECT_EQ(roster[0].name, "ada");
    EXPECT_EQ(roster[1].agent_id, 9u);
    EXPECT_EQ(roster[1].name, "bob");
}

TEST(ApplyViewMessageTest, StatsLandAsScoreRows) {
    Fixture f;
    ScoreEntryData row;
    row.agent_id = 4;
    row.kills = 7;
    row.deaths = 2;
    row.team_id = 1;
    f.apply(encodeStats({row}));
    auto const& stats = *f.view.current().stats;
    ASSERT_EQ(stats.size(), 1u);
    EXPECT_EQ(stats[0].agent_id, 4u);
    EXPECT_EQ(stats[0].kills, 7);
    EXPECT_EQ(stats[0].deaths, 2);
    EXPECT_EQ(stats[0].team_id, 1);
}

TEST(ApplyViewMessageTest, SpawnMarkersLandInMillimetresWithAUnitDirection) {
    Fixture f;
    SpawnMarkerEntryData entry;
    entry.agent_id = 4;
    entry.team_id = 2;
    entry.marker.x_mm = 1500;
    entry.marker.y_mm = -300;
    entry.marker.dir_x_milli = 0;
    entry.marker.dir_y_milli = 1000;
    f.apply(encodeSpawnMarkers({entry}));
    auto const& markers = *f.view.current().spawn_markers;
    ASSERT_EQ(markers.size(), 1u);
    EXPECT_EQ(markers[0].agent_id, 4u);
    EXPECT_EQ(markers[0].team_id, 2);
    EXPECT_DOUBLE_EQ(markers[0].origin.x, 1500.0);
    EXPECT_DOUBLE_EQ(markers[0].origin.y, -300.0);
    EXPECT_DOUBLE_EQ(markers[0].direction.x, 0.0);
    EXPECT_DOUBLE_EQ(markers[0].direction.y, 1.0);
}

TEST(ApplyViewMessageTest, MatchStateIsKeptAndSetsTheTeamCountButNotTheSession) {
    Fixture f;
    SessionInfoData info;
    info.map_name = "cave";
    f.apply(encodeSessionInfo(info));
    MatchStateData match;
    match.mode = ModeKind::k_roam;
    match.team_count = 2;
    match.round_index = 3;
    f.apply(encodeMatchState(match));
    ASSERT_TRUE(f.state.match_state.has_value());
    EXPECT_EQ(f.state.match_state->round_index, 3u);
    EXPECT_EQ(f.view.current().team_count, 2);
    EXPECT_EQ(f.view.current().session.map_name, "cave");
}

TEST(ApplyViewMessageTest, SessionInfoSetsTheSessionAndKeepsTheTeamCount) {
    Fixture f;
    MatchStateData match;
    match.team_count = 2;
    f.apply(encodeMatchState(match));
    SessionInfoData info;
    info.constraint = freeHeading();
    info.respawn_delay_s = 3.5;
    info.spawn_reservation_distance_m = 8.0;
    info.map_name = "cave";
    info.slice_view_allowed = false;
    f.apply(encodeSessionInfo(info));
    SessionInfo const& session = f.view.current().session;
    EXPECT_TRUE(session.unclamped);
    EXPECT_DOUBLE_EQ(session.respawn_delay_s, 3.5);
    EXPECT_DOUBLE_EQ(session.spawn_reservation_distance_m, 8.0);
    EXPECT_EQ(session.map_name, "cave");
    EXPECT_FALSE(session.slice_view_allowed);
    EXPECT_EQ(f.view.current().team_count, 2);
}

TEST(ApplyViewMessageTest, AChatLineIsPublishedWithTheStamp) {
    Fixture f;
    f.apply(encodeChatLine(ChatLine{4, ChatScope::k_all, "hello"}));
    auto const& chat = *f.view.current().chat;
    ASSERT_EQ(chat.size(), 1u);
    EXPECT_EQ(chat[0].from_agent, 4u);
    EXPECT_EQ(chat[0].text, "hello");
    EXPECT_EQ(chat[0].received_at_ns, k_stamp);
    ASSERT_EQ(f.state.chat_ring.size(), 1u);
    EXPECT_EQ(f.state.chat_ring[0].received_at_ns, k_stamp);
}

TEST(ApplyViewMessageTest, AMatchEventGoesToTheRingWithTheStamp) {
    Fixture f;
    MatchEventData event;
    event.kind = MatchEventKind::k_round_end;
    event.round_index = 5;
    f.apply(encodeMatchEvent(event));
    ASSERT_EQ(f.state.match_event_ring.size(), 1u);
    EXPECT_EQ(f.state.match_event_ring[0].event.kind, MatchEventKind::k_round_end);
    EXPECT_EQ(f.state.match_event_ring[0].event.round_index, 5u);
    EXPECT_EQ(f.state.match_event_ring[0].received_at_ns, k_stamp);
}

void expectUntouched(Fixture const& f) {
    SessionView const& v = f.view.current();
    EXPECT_TRUE(v.roster->empty());
    EXPECT_TRUE(v.stats->empty());
    EXPECT_TRUE(v.spawn_markers->empty());
    EXPECT_TRUE(v.chat->empty());
    EXPECT_EQ(v.session.map_name, SessionInfo{}.map_name);
    EXPECT_EQ(v.team_count, 0);
    EXPECT_TRUE(f.state.chat_ring.empty());
    EXPECT_TRUE(f.state.match_event_ring.empty());
    EXPECT_FALSE(f.state.match_state.has_value());
}

TEST(ApplyViewMessageTest, OtherTypesChangeNothing) {
    Fixture f;
    EXPECT_NO_THROW(f.apply(encodePing(42)));
    EXPECT_NO_THROW(f.apply(encodeHitConfirm(3)));
    expectUntouched(f);
}

TEST(ApplyViewMessageTest, GarbageAndTruncatedDatagramsChangeNothingAndDoNotThrow) {
    Fixture f;
    EXPECT_NO_THROW(f.apply({}));
    EXPECT_NO_THROW(f.apply({std::byte{0xFE}, std::byte{1}}));
    std::vector<std::byte> roster = encodeRoster({RosterEntryData{4, PlayerInfoData{"ada"}}});
    roster.resize(roster.size() - 2);
    EXPECT_NO_THROW(f.apply(roster));
    std::vector<std::byte> chat = encodeChatLine(ChatLine{4, ChatScope::k_all, "hello"});
    chat.resize(chat.size() - 2);
    EXPECT_NO_THROW(f.apply(chat));
    expectUntouched(f);
}

}  // namespace
}  // namespace unbound
