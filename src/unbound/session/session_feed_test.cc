/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/session_feed.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/spectator_message.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/replay/playback_clock.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/round_sightings.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/session/voice_feed.hpp"
#include "src/unbound/shell/killcam.hpp"
#include "src/unbound/shell/playback_command.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/shell/voice_timers.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/player_name.hpp"
#include "unbound/common/file_kinds.hpp"
#include "unbound/common/playback_speed.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/game/voice_rules.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/match_counts.hpp"
#include "unbound/state/match_stats.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/spectator_list.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// session_feed.hpp: applyViewMessage, the view-only messages of a recorded stream landing in the
// builder and the stream state.
namespace unbound {
namespace {

constexpr std::int64_t k_stamp = 123'456'789;

// -- mapPathForStem ------------------------------------------------------------

TEST(MapPathForStemTest, IsMapFilePathOfTheStem) {
    for (std::string const s : {"ubd_cave", "raindance_t2", "a", "x_1_2"}) {
        EXPECT_EQ(mapPathForStem(s), mapFilePath(s)) << s;
    }
}

TEST(MapPathForStemTest, MapStemOfPathGivesTheStemBack) {
    for (std::string const s : {"ubd_cave", "raindance_t2", "a", "x_1_2", "a.b"}) {
        EXPECT_EQ(mapStemOfPath(mapPathForStem(s)), s) << s;
    }
}

// -- dropZoneEvents ------------------------------------------------------------

// A ring of flag captures stamped 0, 1, ..., each of the flag of the given zone.
std::deque<MatchEventTag> ringOf(std::vector<std::int32_t> const& zones) {
    std::deque<MatchEventTag> ring;
    for (std::int32_t const zone : zones) {
        MatchEventData event;
        event.kind = MatchEventKind::k_flag_captured;
        event.zone_index = zone;
        ring.push_back({event, static_cast<std::int64_t>(ring.size())});
    }
    return ring;
}

// The stamps of what dropZoneEvents leaves of ringOf(zones).
std::vector<std::int64_t> stampsLeftOf(std::vector<std::int32_t> const& zones) {
    std::deque<MatchEventTag> ring = ringOf(zones);
    dropZoneEvents(&ring);
    std::vector<std::int64_t> stamps;
    for (MatchEventTag const& tag : ring) {
        EXPECT_EQ(tag.event.zone_index, k_flag_no_zone);
        stamps.push_back(tag.received_at_ns);
    }
    return stamps;
}

TEST(DropZoneEventsTest, KeepsTheEventsWithoutAZoneInTheirOrder) {
    using Stamps = std::vector<std::int64_t>;
    constexpr std::int32_t k_none = k_flag_no_zone;
    EXPECT_EQ(stampsLeftOf({}), Stamps{});
    EXPECT_EQ(stampsLeftOf({k_none, k_none, k_none}), (Stamps{0, 1, 2}));
    EXPECT_EQ(stampsLeftOf({0, k_none, 3, 0, k_none, k_none, 1}), (Stamps{1, 4, 5}));
    EXPECT_EQ(stampsLeftOf({0, 1, 0}), Stamps{});
}

struct Fixture {
    StreamViewState state;
    SessionViewBuilder view;
    void apply(std::vector<std::byte> const& datagram) {
        applyViewMessage(datagram, k_stamp, &state, &view);
    }
};

TEST(ApplyViewMessageTest, RosterLandsAsNamedTags) {
    Fixture f;
    f.apply(encodeRoster({AgentIdentity{.agent_id = 4, .name = "ada"},
                          AgentIdentity{.agent_id = 9, .name = "bob"}}));
    auto const& roster = *f.view.current().roster;
    ASSERT_EQ(roster.size(), 2u);
    EXPECT_EQ(roster[0].agent_id, 4u);
    EXPECT_EQ(roster[0].name, "ada");
    EXPECT_EQ(roster[1].agent_id, 9u);
    EXPECT_EQ(roster[1].name, "bob");
}

TEST(ApplyViewMessageTest, ASpectatorListReplacesTheOneBefore) {
    Fixture f;
    for (SpectatorList const& list :
         {SpectatorList{.total = 40, .names = {"ada", "bob"}},
          SpectatorList{.total = 1, .names = {"cyd"}}, SpectatorList{}}) {
        f.apply(encodeSpectators(list));
        EXPECT_TRUE(*f.view.current().spectators == list);
    }
}

TEST(ApplyViewMessageTest, AMalformedSpectatorListChangesNothingAndDoesNotThrow) {
    Fixture f;
    SpectatorList const shown{.total = 2, .names = {"ada", "bob"}};
    f.apply(encodeSpectators(shown));
    std::vector<std::byte> const good = encodeSpectators({.total = 2, .names = {"cyd", "dee"}});
    std::vector<std::vector<std::byte>> bad(3, good);
    bad[0].pop_back();         // ends inside the last name
    bad[1].resize(1);          // no counts
    bad[2][1] = std::byte{1};  // fewer people than names
    for (std::vector<std::byte> const& datagram : bad) {
        EXPECT_NO_THROW(f.apply(datagram));
        EXPECT_TRUE(*f.view.current().spectators == shown);
    }
}

TEST(ApplyViewMessageTest, AMatchSummaryLandsInTheFieldOfItsKind) {
    Fixture f;
    MatchSummary map;
    map.kind = MatchSummaryKind::k_map;
    map.round_index = 4;
    f.apply(encodeMatchSummary(map));
    ASSERT_NE(f.view.current().map_summary, nullptr);
    EXPECT_EQ(f.view.current().map_summary->summary.round_index, 4u);
    EXPECT_EQ(f.view.current().map_summary->received_at_ns, k_stamp);
    EXPECT_EQ(f.view.current().match_summary, nullptr);

    MatchSummary match;
    match.kind = MatchSummaryKind::k_match;
    match.round_index = 2;
    f.apply(encodeMatchSummary(match));
    ASSERT_NE(f.view.current().match_summary, nullptr);
    EXPECT_EQ(f.view.current().match_summary->summary.round_index, 2u);
    EXPECT_EQ(f.view.current().map_summary->summary.round_index, 4u) << "the other kind stays";
}

// The whole way of a name from a server that cleans nothing: its datagrams through the decoders to
// the view the render thread reads.
TEST(ApplyViewMessageTest, AStreamOfDirtyNamesIsPublishedClean) {
    std::string const dirty = std::string("a\n\0d\xC3", 5) + "a";
    std::string const invalid{k_invalid_player_name};
    Fixture f;
    f.apply(encodeRoster({AgentIdentity{.agent_id = 4, .name = dirty},
                          AgentIdentity{.agent_id = 5, .name = "\x01"},
                          AgentIdentity{.agent_id = 6, .name = ""}}));
    std::vector<ScoreEntryData> scores(3);
    MatchSummary summary;
    summary.rows.resize(3);
    std::vector<std::string> const sent = {dirty, "\x01", ""};
    for (std::size_t i = 0; i < sent.size(); ++i) {
        scores[i].name = sent[i];
        summary.rows[i].name = sent[i];
    }
    f.apply(encodeStats(scores));
    f.apply(encodeSpectators({.total = 9, .names = sent}));
    for (MatchSummaryKind const kind : {MatchSummaryKind::k_match, MatchSummaryKind::k_map}) {
        summary.kind = kind;
        f.apply(encodeMatchSummary(summary));
    }
    SnapshotBuffer<SessionView> buffer;
    f.view.publish(&buffer);
    SessionView const view = buffer.read();

    auto const names_of = [](auto const& rows) {
        std::vector<std::string> names;
        for (auto const& row : rows) names.push_back(row.name);
        return names;
    };
    std::vector<std::string> const expected = {"ada", invalid, ""};
    EXPECT_EQ(names_of(*view.roster), expected);
    EXPECT_EQ(names_of(*view.stats), expected);
    ASSERT_NE(view.match_summary, nullptr);
    ASSERT_NE(view.map_summary, nullptr);
    EXPECT_EQ(names_of(view.match_summary->summary.rows), expected);
    EXPECT_EQ(names_of(view.map_summary->summary.rows), expected);
    EXPECT_TRUE(*view.spectators ==
                (SpectatorList{.total = 9, .names = {"ada", invalid, invalid}}));
}

TEST(ApplyViewMessageTest, ClearingSummariesEmptiesBothFields) {
    Fixture f;
    MatchSummary s;
    s.kind = MatchSummaryKind::k_map;
    f.apply(encodeMatchSummary(s));
    f.view.clearMatchSummaries();
    EXPECT_EQ(f.view.current().map_summary, nullptr);
    EXPECT_EQ(f.view.current().match_summary, nullptr);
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

TEST(ToPlayerScoreTest, CopiesEachRole) {
    for (std::size_t i = 0; i < k_player_role_count; ++i) {
        ScoreEntryData entry;
        entry.agent_id = 3;
        entry.role = static_cast<PlayerRole>(i);
        EXPECT_EQ(toPlayerScore(entry).role, entry.role) << i;
    }
}

TEST(ToPlayerScoreTest, CopiesTheMatchCounts) {
    ScoreEntryData entry;
    entry.counts = MatchCounts{1, 2, 3, 4, 5, 6, 7};
    EXPECT_TRUE(toPlayerScore(entry).counts == entry.counts);
}

// The recorded form: what a replay and a delayed spectator read their rows from.
TEST(ApplyViewMessageTest, StatsCarryTheirMatchCountsThroughTheWire) {
    Fixture f;
    std::vector<ScoreEntryData> rows(2);
    rows[0].agent_id = 4;
    rows[0].counts = MatchCounts{1, 2, 3, 4, 5, 6, 7};
    rows[1].agent_id = 9;
    rows[1].counts = MatchCounts{70, 60, 50, 40, 30, 20, 10};
    f.apply(encodeStats(rows));
    auto const& stats = *f.view.current().stats;
    ASSERT_EQ(stats.size(), 2u);
    for (std::size_t i = 0; i < rows.size(); ++i) {
        EXPECT_EQ(stats[i].agent_id, rows[i].agent_id);
        EXPECT_TRUE(stats[i].counts == rows[i].counts) << i;
    }
}

TEST(ApplyViewMessageTest, StatsCarryTheirRoleThroughTheWire) {
    Fixture f;
    ScoreEntryData row;
    row.agent_id = 4;
    row.team_id = 1;
    row.role = PlayerRole::k_on_flag;
    f.apply(encodeStats({row}));
    auto const& stats = *f.view.current().stats;
    ASSERT_EQ(stats.size(), 1u);
    EXPECT_EQ(stats[0].role, PlayerRole::k_on_flag);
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

TEST(MakeMatchViewTest, MarksTheModeAnnounced) {
    EXPECT_FALSE(MatchViewState{}.mode_announced);
    MatchStateData match;
    match.mode = ModeKind::k_roam;
    std::deque<MatchEventTag> const events;
    MatchViewState const view = makeMatchView(match, 0, 1, 0, events);
    EXPECT_TRUE(view.mode_announced);
    EXPECT_EQ(view.mode, ModeKind::k_roam);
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

TEST(SessionInfoOfTest, CopiesEveryAnnouncedFieldAndUnclampsAFreeHeading) {
    SessionInfoData info;
    info.constraint = freeHeading();
    info.respawn_delay_s = 2.5;
    info.spawn_reservation_distance_m = 7.0;
    info.map_name = "drop";
    info.slice_view_allowed = false;
    SessionInfo const session = sessionInfoOf(info);
    EXPECT_TRUE(session.unclamped);
    EXPECT_DOUBLE_EQ(session.respawn_delay_s, 2.5);
    EXPECT_DOUBLE_EQ(session.spawn_reservation_distance_m, 7.0);
    EXPECT_EQ(session.map_name, "drop");
    EXPECT_FALSE(session.slice_view_allowed);
    info.slice_view_allowed = true;
    EXPECT_TRUE(sessionInfoOf(info).slice_view_allowed);
}

TEST(SessionInfoOfTest, AClampedConstraintIsNotUnclamped) {
    SessionInfoData info;
    info.constraint = MovementConstraint{};
    ASSERT_TRUE(info.constraint.clamped());
    EXPECT_FALSE(sessionInfoOf(info).unclamped);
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

TEST(PublishChatLineTest, CopiesASetAndAnUnsetSpottedAgent) {
    std::deque<ChatLineTag> ring;
    SessionViewBuilder view;
    ChatLine spot{4, ChatScope::k_team, "Spotted"};
    spot.spotted_agent = 17;
    publishChatLine(spot, k_stamp, &ring, &view);
    publishChatLine(ChatLine{5, ChatScope::k_all, "typed"}, k_stamp + 1, &ring, &view);
    auto const& chat = *view.current().chat;
    ASSERT_EQ(chat.size(), 2u);
    EXPECT_EQ(chat[0].spotted_agent, std::optional<std::uint64_t>{17});
    EXPECT_EQ(chat[0].from_agent, 4u);
    EXPECT_EQ(chat[0].scope, ChatScope::k_team);
    EXPECT_EQ(chat[0].text, "Spotted");
    EXPECT_EQ(chat[0].received_at_ns, k_stamp);
    EXPECT_EQ(chat[1].spotted_agent, std::nullopt);
    ASSERT_EQ(ring.size(), 2u);
    EXPECT_EQ(ring[0].spotted_agent, std::optional<std::uint64_t>{17});
    EXPECT_EQ(ring[1].spotted_agent, std::nullopt);
}

TEST(PublishChatLineTest, ADeliveredVoiceCallRidesOnItsLineAndAPlainLineHasNone) {
    std::deque<ChatLineTag> ring;
    SessionViewBuilder view;
    VoiceCall const call{VoiceLineId::k_grab_route, VoiceAudience::k_team,  VoicePlacement::k_radio,
                         VoiceDirection::k_front,   VoiceDirection::k_back, 4};
    publishChatLine(ChatLine{7, ChatScope::k_team, "Grabbing"}, k_stamp, &ring, &view, call);
    publishChatLine(ChatLine{5, ChatScope::k_all, "typed"}, k_stamp + 1, &ring, &view);
    auto const& chat = *view.current().chat;
    ASSERT_EQ(chat.size(), 2u);
    EXPECT_EQ(chat[0].voice_call, std::optional<VoiceCall>{call});
    EXPECT_EQ(chat[1].voice_call, std::nullopt);
}

TEST(PublishChatLineTest, TheRingKeepsTheNewestBacklogLinesWithTheirSpots) {
    std::deque<ChatLineTag> ring;
    SessionViewBuilder view;
    std::size_t const total = k_max_chat_backlog + 3;
    for (std::size_t i = 0; i < total; ++i) {
        ChatLine line{i, ChatScope::k_team, "l"};
        if (i % 2 == 0) line.spotted_agent = 1000 + i;
        publishChatLine(line, static_cast<std::int64_t>(i), &ring, &view);
    }
    auto const& chat = *view.current().chat;
    ASSERT_EQ(chat.size(), k_max_chat_backlog);
    ASSERT_EQ(ring.size(), k_max_chat_backlog);
    for (std::size_t k = 0; k < chat.size(); ++k) {
        std::uint64_t const i = total - k_max_chat_backlog + k;
        EXPECT_EQ(chat[k].from_agent, i);
        EXPECT_EQ(chat[k].spotted_agent,
                  i % 2 == 0 ? std::optional<std::uint64_t>{1000 + i} : std::nullopt);
    }
}

TEST(ApplyViewMessageTest, ADecodedSpotLineKeepsItsTarget) {
    Fixture f;
    ChatLine spot{4, ChatScope::k_team, "Spotted"};
    spot.spotted_agent = 9;
    f.apply(encodeChatLine(spot));
    auto const& chat = *f.view.current().chat;
    ASSERT_EQ(chat.size(), 1u);
    EXPECT_EQ(chat[0].spotted_agent, std::optional<std::uint64_t>{9});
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

TEST(ApplyViewMessageTest, AShownVoiceLineIsPublishedAsItsChatLineWithItsCall) {
    for (VoiceAudience const audience : {VoiceAudience::k_all, VoiceAudience::k_team}) {
        Fixture f;
        VoiceDelivery const delivery{
            7, VoiceCall{VoiceLineId::k_shazbot, audience, VoicePlacement::k_radio}};
        ASSERT_TRUE(voiceDeliveryShown(delivery));
        f.apply(encodeVoiceLine(delivery));
        ChatLine const expected = voiceChatLine(delivery);
        auto const& chat = *f.view.current().chat;
        ASSERT_EQ(chat.size(), 1u);
        EXPECT_EQ(chat[0].from_agent, 7u);
        EXPECT_EQ(chat[0].scope,
                  audience == VoiceAudience::k_team ? ChatScope::k_team : ChatScope::k_all);
        EXPECT_EQ(chat[0].text, expected.text);
        EXPECT_EQ(chat[0].received_at_ns, k_stamp);
        EXPECT_EQ(chat[0].voice_call, std::optional<VoiceCall>{delivery.call});
        ASSERT_EQ(f.state.chat_ring.size(), 1u);
        EXPECT_EQ(f.state.chat_ring[0].voice_call, std::optional<VoiceCall>{delivery.call});
    }
}

// A replay rebuild stamps a one-shot `now - (p - its time)`; a timed grab call recorded N s
// before the shown position lands N s before `now`. The longest grab call takes the largest step.
class RebuiltVoiceTimerTest : public ::testing::Test {
   protected:
    static constexpr std::int64_t k_s = 1'000'000'000;
    static constexpr std::int64_t k_now = 1000 * k_s;

    static VoiceCall longestGrab() {
        return VoiceCall{VoiceLineId::k_grab_time, VoiceAudience::k_team,  VoicePlacement::k_radio,
                         VoiceDirection::k_none,   VoiceDirection::k_none, k_voice_time_steps};
    }

    // The voice timer state the HUD folds from a view whose call was rebuilt `ago_ns` before now.
    static shell::VoiceTimerState rebuiltAgo(std::int64_t ago_ns) {
        StreamViewState state;
        SessionViewBuilder view;
        VoiceDelivery const delivery{7, longestGrab()};
        EXPECT_TRUE(voiceDeliveryShown(delivery));
        applyViewMessage(encodeVoiceLine(delivery), k_now - ago_ns, &state, &view);
        shell::VoiceTimerState timers;
        shell::foldVoiceTimers(&timers, *view.current().chat);
        return timers;
    }

    static std::size_t offenseRowsAt(shell::VoiceTimerState const& timers, std::int64_t now) {
        return shell::voiceTimerRows(
                   timers, shell::VoiceTimerSide::k_offense, now,
                   [](std::uint64_t) { return std::string("speaker"); },
                   [](std::uint64_t) { return shell::VoiceTimerMark{}; })
            .size();
    }

    static std::int64_t lifeNs() {
        return *voiceGrabCallSeconds(longestGrab()) * k_s + shell::k_voice_timer_blink_ns +
               shell::k_voice_timer_fade_ns;
    }
};

TEST_F(RebuiltVoiceTimerTest, TheWindowCoversTheLongestGrabCallsWholeLife) {
    EXPECT_GE(k_one_shot_window_ns, lifeNs());
}

TEST_F(RebuiltVoiceTimerTest, ACallFiveSecondsBeforeThePositionKeepsItsRow) {
    std::int64_t const ago = 5 * k_s;
    ASSERT_LE(ago, k_one_shot_window_ns);
    EXPECT_EQ(offenseRowsAt(rebuiltAgo(ago), k_now), 1u);
}

TEST_F(RebuiltVoiceTimerTest, ACallThirtyEightSecondsBeforeThePositionKeepsItsRow) {
    std::int64_t const ago = 38 * k_s;
    ASSERT_LE(ago, k_one_shot_window_ns);
    EXPECT_EQ(offenseRowsAt(rebuiltAgo(ago), k_now), 1u);
}

TEST_F(RebuiltVoiceTimerTest, ACallWhoseFadeHasEndedGivesNoRow) {
    for (std::int64_t const ago : {5 * k_s, 38 * k_s}) {
        shell::VoiceTimerState const timers = rebuiltAgo(ago);
        std::int64_t const gone = k_now - ago + lifeNs();
        EXPECT_EQ(offenseRowsAt(timers, gone - 1), 1u) << ago;
        EXPECT_EQ(offenseRowsAt(timers, gone), 0u) << ago;
    }
}

void expectUntouched(Fixture const& f);

TEST(ApplyViewMessageTest, AVoiceLineThatIsNotShownChangesNothing) {
    Fixture f;
    // A role line without its direction: the wire carries it, voiceDeliveryShown rejects it.
    VoiceDelivery const wrong_shape{
        7, VoiceCall{VoiceLineId::k_attack_via, VoiceAudience::k_team, VoicePlacement::k_radio,
                     VoiceDirection::k_none, VoiceDirection::k_none, 0}};
    ASSERT_FALSE(voiceDeliveryShown(wrong_shape));
    EXPECT_NO_THROW(f.apply(encodeVoiceLine(wrong_shape)));
    expectUntouched(f);
}

TEST(ApplyViewMessageTest, ATruncatedVoiceLineChangesNothingAndDoesNotThrow) {
    Fixture f;
    std::vector<std::byte> line = encodeVoiceLine(VoiceDelivery{
        7, VoiceCall{VoiceLineId::k_shazbot, VoiceAudience::k_all, VoicePlacement::k_radio}});
    line.resize(line.size() - 2);
    EXPECT_NO_THROW(f.apply(line));
    expectUntouched(f);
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
    EXPECT_NO_THROW(f.apply(encodeHitConfirm(HitConfirmData{3, false})));
    expectUntouched(f);
}

TEST(ApplyViewMessageTest, GarbageAndTruncatedDatagramsChangeNothingAndDoNotThrow) {
    Fixture f;
    EXPECT_NO_THROW(f.apply({}));
    std::vector<std::byte> roster = encodeRoster({AgentIdentity{.agent_id = 4, .name = "ada"}});
    roster.resize(roster.size() - 2);
    EXPECT_NO_THROW(f.apply(roster));
    std::vector<std::byte> chat = encodeChatLine(ChatLine{4, ChatScope::k_all, "hello"});
    chat.resize(chat.size() - 2);
    EXPECT_NO_THROW(f.apply(chat));
    expectUntouched(f);
}

// --- nextSpoolState -------------------------------------

constexpr std::int64_t k_s = 1'000'000'000;
constexpr std::int64_t k_start = 1 * k_s;
constexpr std::int64_t k_head = 61 * k_s;

NanosecondI64 at(std::int64_t v) { return NanosecondI64{v * ns}; }

std::optional<PlaybackCommand> cmd(PlaybackCommandKind kind, std::int64_t ns_arg = 0) {
    return PlaybackCommand{/*request_id=*/1, kind, ns_arg};
}

// One iteration at a fixed start, watching.
SpoolState step(SpoolState state, std::optional<PlaybackCommand> const& command,
                std::int64_t head = k_head, std::int64_t wall = 0, bool watching = true) {
    return nextSpoolState(std::move(state), command, watching, at(k_start), at(head), at(wall));
}

// Spooled at `position` (behind the head), playing at 100 %.
SpoolState spooledAt(std::int64_t position) {
    SpoolState s = step({}, cmd(PlaybackCommandKind::k_jump_to, position));
    EXPECT_TRUE(s.clock.has_value());
    return s;
}

void setPercent(replay::PlaybackClock* clock, int percent) {
    while (clock->percent() < percent) clock->faster();
    while (clock->percent() > percent) clock->slower();
}

TEST(NextSpoolStateTest, LiveWithoutACommandStaysLive) {
    EXPECT_FALSE(step({}, std::nullopt, k_head, k_s).clock.has_value());
}

TEST(NextSpoolStateTest, NotWatchingIsLiveAndIgnoresCommands) {
    EXPECT_FALSE(step({}, cmd(PlaybackCommandKind::k_toggle_pause), k_head, 0, /*watching=*/false)
                     .clock.has_value());
    SpoolState const spooled = spooledAt(30 * k_s);
    EXPECT_FALSE(step(spooled, std::nullopt, k_head, 0, /*watching=*/false).clock.has_value());
    EXPECT_FALSE(step(spooled, cmd(PlaybackCommandKind::k_jump_by, -k_s), k_head, 0,
                      /*watching=*/false)
                     .clock.has_value());
}

TEST(NextSpoolStateTest, PauseFromLiveSpoolsPausedAtTheHead) {
    SpoolState const s = step({}, cmd(PlaybackCommandKind::k_toggle_pause));
    ASSERT_TRUE(s.clock.has_value());
    EXPECT_QUANTITY_EQ(at(k_head), s.clock->position());
    EXPECT_QUANTITY_EQ(at(k_start), s.clock->start());
    EXPECT_QUANTITY_EQ(at(k_head), s.clock->end());
    EXPECT_TRUE(s.clock->paused());
    EXPECT_EQ(s.clock->percent(), 100);
    EXPECT_GE(s.clock->jumps(), 1u);
}

TEST(NextSpoolStateTest, SlowerFromLiveSpoolsPlayingOneStepBelowFullSpeed) {
    SpoolState const s = step({}, cmd(PlaybackCommandKind::k_slower));
    ASSERT_TRUE(s.clock.has_value());
    EXPECT_QUANTITY_EQ(at(k_head), s.clock->position());
    EXPECT_FALSE(s.clock->paused());
    EXPECT_EQ(s.clock->percent(), 100 - replay::k_speed_step_percent);
}

TEST(NextSpoolStateTest, FasterAndResetFromLiveAreIgnored) {
    EXPECT_FALSE(step({}, cmd(PlaybackCommandKind::k_faster)).clock.has_value());
    EXPECT_FALSE(step({}, cmd(PlaybackCommandKind::k_reset)).clock.has_value());
}

TEST(NextSpoolStateTest, AJumpBackFromLiveSpoolsThereClampedToTheStart) {
    SpoolState const s = step({}, cmd(PlaybackCommandKind::k_jump_by, -10 * k_s));
    ASSERT_TRUE(s.clock.has_value());
    EXPECT_QUANTITY_EQ(at(k_head - (10 * k_s)), s.clock->position());
    EXPECT_FALSE(s.clock->paused());
    EXPECT_EQ(s.clock->percent(), 100);
    EXPECT_GE(s.clock->jumps(), 1u);

    SpoolState const far = step({}, cmd(PlaybackCommandKind::k_jump_by, -1000 * k_s));
    ASSERT_TRUE(far.clock.has_value());
    EXPECT_QUANTITY_EQ(at(k_start), far.clock->position());
}

TEST(NextSpoolStateTest, AForwardOrZeroJumpFromLiveIsIgnored) {
    EXPECT_FALSE(step({}, cmd(PlaybackCommandKind::k_jump_by, 0)).clock.has_value());
    EXPECT_FALSE(step({}, cmd(PlaybackCommandKind::k_jump_by, k_s)).clock.has_value());
}

TEST(NextSpoolStateTest, AJumpToBeforeTheHeadFromLiveSpoolsThereClampedToTheStart) {
    SpoolState const s = step({}, cmd(PlaybackCommandKind::k_jump_to, 20 * k_s));
    ASSERT_TRUE(s.clock.has_value());
    EXPECT_QUANTITY_EQ(at(20 * k_s), s.clock->position());
    EXPECT_FALSE(s.clock->paused());
    EXPECT_EQ(s.clock->percent(), 100);

    SpoolState const early = step({}, cmd(PlaybackCommandKind::k_jump_to, 0));
    ASSERT_TRUE(early.clock.has_value());
    EXPECT_QUANTITY_EQ(at(k_start), early.clock->position());
}

TEST(NextSpoolStateTest, AJumpToTheHeadOrLaterFromLiveIsIgnored) {
    EXPECT_FALSE(step({}, cmd(PlaybackCommandKind::k_jump_to, k_head)).clock.has_value());
    EXPECT_FALSE(step({}, cmd(PlaybackCommandKind::k_jump_to, k_head + k_s)).clock.has_value());
}

TEST(NextSpoolStateTest, SpooledTheEndFollowsAGrowingHead) {
    SpoolState s = spooledAt(30 * k_s);
    s.clock->togglePause();
    s = step(s, std::nullopt, k_head + (5 * k_s), k_s);
    ASSERT_TRUE(s.clock.has_value());
    EXPECT_QUANTITY_EQ(at(k_head + (5 * k_s)), s.clock->end());
    EXPECT_QUANTITY_EQ(at(30 * k_s), s.clock->position()) << "paused: the position holds";
}

TEST(NextSpoolStateTest, AHeadBelowTheClocksEndReturnsToLive) {
    SpoolState const s = spooledAt(30 * k_s);
    EXPECT_FALSE(step(s, std::nullopt, k_head - k_s).clock.has_value());
}

TEST(NextSpoolStateTest, SpooledPlayingAdvancesByTheWallTime) {
    SpoolState const s = step(spooledAt(30 * k_s), std::nullopt, k_head + k_s, 2 * k_s);
    ASSERT_TRUE(s.clock.has_value());
    EXPECT_QUANTITY_EQ(at(32 * k_s), s.clock->position());
}

TEST(NextSpoolStateTest, BelowFullSpeedTheBufferFallsBehindTheGrowingHead) {
    SpoolState s = step({}, cmd(PlaybackCommandKind::k_slower));
    std::int64_t head = k_head;
    for (int i = 0; i < 10; ++i) {
        head += k_s;
        s = step(s, std::nullopt, head, k_s);
        ASSERT_TRUE(s.clock.has_value()) << i;
    }
    EXPECT_LT(s.clock->position(), at(head));
    EXPECT_GT(s.clock->position(), at(k_head));
}

TEST(NextSpoolStateTest, ForwardPlayReachingTheHeadReturnsToLive) {
    SpoolState s = spooledAt(k_head - (2 * k_s));
    setPercent(&*s.clock, 200);
    // The head moves 1 s per iteration, the clock 2 s: 2 s behind, it catches up in two.
    s = step(s, std::nullopt, k_head + k_s, k_s);
    ASSERT_TRUE(s.clock.has_value());
    s = step(s, std::nullopt, k_head + (2 * k_s), k_s);
    EXPECT_FALSE(s.clock.has_value());
}

TEST(NextSpoolStateTest, BackwardPlayReachingTheStartStaysSpooledAndPauses) {
    SpoolState s = spooledAt(k_start + k_s);
    setPercent(&*s.clock, -100);
    s = step(s, std::nullopt, k_head, 5 * k_s);
    ASSERT_TRUE(s.clock.has_value());
    EXPECT_QUANTITY_EQ(at(k_start), s.clock->position());
    EXPECT_TRUE(s.clock->paused());
}

TEST(NextSpoolStateTest, PlayingForwardAtTheHeadIsLiveBeforeTheCommand) {
    // Spooled by `slower` at the head: with the head unmoved, the next iteration is at the head
    // with a positive speed, so it is live and the command acts from live.
    SpoolState const s = step({}, cmd(PlaybackCommandKind::k_slower));
    EXPECT_FALSE(step(s, cmd(PlaybackCommandKind::k_faster)).clock.has_value());
}

TEST(NextSpoolStateTest, UnpausingAtTheHeadWithAPositiveSpeedReturnsToLive) {
    SpoolState const paused = step({}, cmd(PlaybackCommandKind::k_toggle_pause));
    EXPECT_FALSE(step(paused, cmd(PlaybackCommandKind::k_toggle_pause)).clock.has_value());
}

TEST(NextSpoolStateTest, UnpausingBehindTheHeadPlaysSpooled) {
    SpoolState s = spooledAt(30 * k_s);
    s = step(s, cmd(PlaybackCommandKind::k_toggle_pause));
    ASSERT_TRUE(s.clock.has_value());
    EXPECT_TRUE(s.clock->paused());
    s = step(s, cmd(PlaybackCommandKind::k_toggle_pause));
    ASSERT_TRUE(s.clock.has_value());
    EXPECT_FALSE(s.clock->paused());
    EXPECT_QUANTITY_EQ(at(30 * k_s), s.clock->position());
}

TEST(NextSpoolStateTest, UnpausingAtTheStartInReverseMovesToTheHead) {
    SpoolState s = spooledAt(k_start);
    setPercent(&*s.clock, -100);
    s.clock->togglePause();
    s = step(s, cmd(PlaybackCommandKind::k_toggle_pause));
    ASSERT_TRUE(s.clock.has_value());
    EXPECT_QUANTITY_EQ(at(k_head), s.clock->position());
    EXPECT_FALSE(s.clock->paused());
    EXPECT_LT(s.clock->percent(), 0);
}

TEST(NextSpoolStateTest, SpeedKeysWhileSpooledStaySpooled) {
    SpoolState s = spooledAt(30 * k_s);
    s = step(s, cmd(PlaybackCommandKind::k_slower));
    s = step(s, cmd(PlaybackCommandKind::k_faster));
    ASSERT_TRUE(s.clock.has_value()) << "spooled at 100 % is still spooled";
    EXPECT_EQ(s.clock->percent(), 100);
    s = step(s, cmd(PlaybackCommandKind::k_slower));
    ASSERT_TRUE(s.clock.has_value());
    EXPECT_EQ(s.clock->percent(), 100 - replay::k_speed_step_percent);
    s = step(s, cmd(PlaybackCommandKind::k_reset));
    ASSERT_TRUE(s.clock.has_value());
    EXPECT_EQ(s.clock->percent(), 100);
    EXPECT_FALSE(s.clock->paused());
}

TEST(NextSpoolStateTest, AJumpBySpooledMovesTheClockAndLandingOnTheHeadIsLive) {
    SpoolState s = spooledAt(30 * k_s);
    std::uint64_t const jumps = s.clock->jumps();
    s = step(s, cmd(PlaybackCommandKind::k_jump_by, 5 * k_s));
    ASSERT_TRUE(s.clock.has_value());
    EXPECT_QUANTITY_EQ(at(35 * k_s), s.clock->position());
    EXPECT_EQ(s.clock->jumps(), jumps + 1);
    EXPECT_FALSE(step(s, cmd(PlaybackCommandKind::k_jump_by, 1000 * k_s)).clock.has_value());
}

TEST(NextSpoolStateTest, AJumpToSpooledMovesTheClockAndTheHeadOrLaterIsLive) {
    SpoolState s = spooledAt(30 * k_s);
    s = step(s, cmd(PlaybackCommandKind::k_jump_to, 10 * k_s));
    ASSERT_TRUE(s.clock.has_value());
    EXPECT_QUANTITY_EQ(at(10 * k_s), s.clock->position());
    EXPECT_FALSE(step(s, cmd(PlaybackCommandKind::k_jump_to, k_head)).clock.has_value());
    EXPECT_FALSE(step(s, cmd(PlaybackCommandKind::k_jump_to, k_head + k_s)).clock.has_value());
}

std::optional<PlaybackCommand> setSpeed(int percent) {
    PlaybackCommand c{/*request_id=*/1, PlaybackCommandKind::k_set_speed};
    c.percent = percent;
    return c;
}

TEST(NextSpoolStateTest, SetSpeedFromLiveAtFullSpeedOrFasterIsIgnored) {
    for (int const p : {100, 101, 250, replay::k_speed_max_percent, 10'000}) {
        EXPECT_FALSE(step({}, setSpeed(p)).clock.has_value()) << p;
    }
}

TEST(NextSpoolStateTest, SetSpeedFromLiveBelowFullSpeedSpoolsPlayingAtTheHead) {
    for (int const p : {50, 1, 0, -1, -200, -10'000}) {
        SpoolState const s = step({}, setSpeed(p));
        ASSERT_TRUE(s.clock.has_value()) << p;
        EXPECT_QUANTITY_EQ(at(k_head), s.clock->position());
        EXPECT_QUANTITY_EQ(at(k_start), s.clock->start());
        EXPECT_QUANTITY_EQ(at(k_head), s.clock->end());
        EXPECT_FALSE(s.clock->paused()) << p;
        EXPECT_EQ(s.clock->percent(), snappedPlaybackPercent(p)) << p;
    }
}

TEST(NextSpoolStateTest, ANegativeSetSpeedFromLivePlaysBackwardsFromTheHead) {
    SpoolState const s = step({}, setSpeed(-100));
    ASSERT_TRUE(s.clock.has_value());
    SpoolState const later = step(s, std::nullopt, k_head, k_s);
    ASSERT_TRUE(later.clock.has_value());
    EXPECT_LT(later.clock->position(), at(k_head));
}

TEST(NextSpoolStateTest, SetSpeedWhileSpooledSetsTheClockAndStaysSpooledAtAnySpeed) {
    for (int const p : {-300, 50, 100, 300}) {
        SpoolState s = spooledAt(30 * k_s);
        s = step(s, setSpeed(p));
        ASSERT_TRUE(s.clock.has_value()) << p;
        EXPECT_EQ(s.clock->percent(), snappedPlaybackPercent(p)) << p;
        EXPECT_QUANTITY_EQ(at(30 * k_s), s.clock->position());
    }
}

// --- the kill-cam state of nextSpoolState ----------------------------------------

constexpr std::int64_t k_death = k_head;  // the kill enters the buffer at its head

SpoolState killCam(std::int64_t death = k_death, std::int64_t head = k_head) {
    return startKillCam(at(k_start), at(head), at(death), app::k_killcam_lead_cap_ns);
}

TEST(StartKillCamTest, EntersPlayingAtFullSpeedTheLeadBeforeTheDeath) {
    SpoolState const s = killCam();
    ASSERT_TRUE(s.clock.has_value());
    ASSERT_TRUE(s.killcam.has_value());
    EXPECT_QUANTITY_EQ(at(k_death) - app::k_killcam_lead_cap_ns, s.clock->position());
    EXPECT_QUANTITY_EQ(at(k_start), s.clock->start());
    EXPECT_QUANTITY_EQ(at(k_head), s.clock->end());
    EXPECT_FALSE(s.clock->paused());
    EXPECT_EQ(s.clock->percent(), 100);
    EXPECT_QUANTITY_EQ(at(k_death) + NanosecondI64{app::k_killcam_tail_ns * ns}, s.killcam->end);
    EXPECT_FALSE(s.killcam->interacted);
    EXPECT_FALSE(s.killcam_ended);
}

TEST(StartKillCamTest, IsClampedToTheBuffer) {
    SpoolState const early = killCam(/*death=*/k_start + (toNanos(app::k_killcam_lead_cap_ns) / 2));
    ASSERT_TRUE(early.clock.has_value());
    EXPECT_QUANTITY_EQ(at(k_start), early.clock->position());

    SpoolState const late = killCam(/*death=*/k_head + (10 * k_s));
    ASSERT_TRUE(late.clock.has_value());
    EXPECT_QUANTITY_EQ(at(k_head), late.clock->position());
}

TEST(StartKillCamTest, StartsTheGivenLeadBeforeTheDeathAndEndsTheTailAfterIt) {
    NanosecondI64 const lead = app::k_killcam_lead_cap_ns / 4;
    std::int64_t const death = k_head - k_s;
    SpoolState const s = startKillCam(at(k_start), at(k_head), at(death), lead);
    ASSERT_TRUE(s.clock.has_value());
    ASSERT_TRUE(s.killcam.has_value());
    EXPECT_QUANTITY_EQ(at(death) - lead, s.clock->position());
    EXPECT_QUANTITY_EQ(at(death) + NanosecondI64{app::k_killcam_tail_ns * ns}, s.killcam->end);
    EXPECT_FALSE(s.killcam_ended);
}

TEST(StartKillCamTest, ALongerLeadStartsEarlierUntilTheBufferStart) {
    std::int64_t const death = k_start + (toNanos(app::k_killcam_lead_cap_ns) / 2);
    SpoolState const short_lead =
        startKillCam(at(k_start), at(k_head), at(death), app::k_killcam_lead_cap_ns / 8);
    SpoolState const long_lead =
        startKillCam(at(k_start), at(k_head), at(death), app::k_killcam_lead_cap_ns);
    ASSERT_TRUE(short_lead.clock.has_value());
    ASSERT_TRUE(long_lead.clock.has_value());
    EXPECT_QUANTITY_EQ(at(death) - (app::k_killcam_lead_cap_ns / 8), short_lead.clock->position());
    EXPECT_QUANTITY_EQ(at(k_start), long_lead.clock->position());
}

TEST(KillCamSpoolTest, PlaysOnWithoutInteractionUntilItsEnd) {
    SpoolState s = killCam();
    s = step(s, std::nullopt, k_head + k_s, k_s);
    ASSERT_TRUE(s.clock.has_value());
    ASSERT_TRUE(s.killcam.has_value());
    EXPECT_FALSE(s.killcam_ended);
    EXPECT_QUANTITY_EQ(at(k_death) - app::k_killcam_lead_cap_ns + at(k_s), s.clock->position());
}

TEST(KillCamSpoolTest, ReachingItsEndWithoutInteractionIsLiveWithTheEndedSignal) {
    SpoolState s = killCam();
    std::int64_t head = k_head;
    int iterations = 0;
    while (s.clock && iterations < 100) {
        head += k_s / 10;
        s = step(s, std::nullopt, head, k_s / 10);
        ++iterations;
        if (s.clock) {
            EXPECT_FALSE(s.killcam_ended);
            EXPECT_LT(s.clock->position(),
                      at(k_death) + NanosecondI64{app::k_killcam_tail_ns * ns});
        }
    }
    EXPECT_FALSE(s.clock.has_value());
    EXPECT_FALSE(s.killcam.has_value());
    EXPECT_TRUE(s.killcam_ended);
    // The signal is one step's only.
    EXPECT_FALSE(step(s, std::nullopt, head + k_s, k_s).killcam_ended);
}

TEST(KillCamSpoolTest, IgnoresWatching) {
    SpoolState const s = step(killCam(), std::nullopt, k_head, 0, /*watching=*/false);
    EXPECT_TRUE(s.clock.has_value());
    EXPECT_TRUE(s.killcam.has_value());
}

TEST(KillCamSpoolTest, ABufferRestartUnderItIsLiveWithTheEndedSignal) {
    SpoolState const s = step(killCam(), std::nullopt, k_head - k_s);
    EXPECT_FALSE(s.clock.has_value());
    EXPECT_TRUE(s.killcam_ended);
}

TEST(KillCamSpoolTest, InteractedItNeverEndsAndPausesAtTheHead) {
    SpoolState s = interactKillCam(killCam());
    ASSERT_TRUE(s.killcam.has_value());
    EXPECT_TRUE(s.killcam->interacted);
    // Far more wall time than the lead and tail, the head unmoved.
    s = step(s, std::nullopt, k_head, 10 * k_s);
    ASSERT_TRUE(s.clock.has_value()) << "an interacted kill-cam never goes live on its own";
    EXPECT_FALSE(s.killcam_ended);
    EXPECT_QUANTITY_EQ(at(k_head), s.clock->position());
    EXPECT_TRUE(s.clock->paused());
}

TEST(KillCamSpoolTest, APlaybackCommandMarksItInteracted) {
    SpoolState s = step(killCam(), cmd(PlaybackCommandKind::k_slower));
    ASSERT_TRUE(s.killcam.has_value());
    EXPECT_TRUE(s.killcam->interacted);
    s = step(s, std::nullopt, k_head, 10 * k_s);
    EXPECT_TRUE(s.clock.has_value());
    EXPECT_FALSE(s.killcam_ended);
}

TEST(KillCamSpoolTest, CommandsThatWouldGoLiveStayPausedAtTheHead) {
    SpoolState const by = step(killCam(), cmd(PlaybackCommandKind::k_jump_by, 1000 * k_s));
    ASSERT_TRUE(by.clock.has_value());
    EXPECT_QUANTITY_EQ(at(k_head), by.clock->position());
    EXPECT_TRUE(by.clock->paused());

    SpoolState const to = step(killCam(), cmd(PlaybackCommandKind::k_jump_to, k_head + k_s));
    ASSERT_TRUE(to.clock.has_value());
    EXPECT_QUANTITY_EQ(at(k_head), to.clock->position());
    EXPECT_TRUE(to.clock->paused());

    // Paused at the head with a positive speed, a toggle stays too.
    SpoolState const unpause = step(to, cmd(PlaybackCommandKind::k_toggle_pause));
    ASSERT_TRUE(unpause.clock.has_value());
    EXPECT_TRUE(unpause.killcam.has_value());
}

TEST(KillCamSpoolTest, ARewindActsAsFromSpooled) {
    SpoolState const s = step(killCam(), cmd(PlaybackCommandKind::k_jump_by, -k_s));
    ASSERT_TRUE(s.clock.has_value());
    EXPECT_QUANTITY_EQ(at(k_death) - app::k_killcam_lead_cap_ns - at(k_s), s.clock->position());
}

TEST(LeaveKillCamTest, SkipAndReleaseAreLiveWithoutTheEndedSignal) {
    SpoolState const s = leaveKillCam(killCam());
    EXPECT_FALSE(s.clock.has_value());
    EXPECT_FALSE(s.killcam.has_value());
    EXPECT_FALSE(s.killcam_ended);
    SpoolState const interacted = leaveKillCam(interactKillCam(killCam()));
    EXPECT_FALSE(interacted.clock.has_value());
}

TEST(LeaveKillCamTest, OtherStatesAreUnchanged) {
    EXPECT_FALSE(leaveKillCam(SpoolState{}).clock.has_value());
    SpoolState const spooled = spooledAt(30 * k_s);
    SpoolState const left = leaveKillCam(spooled);
    ASSERT_TRUE(left.clock.has_value());
    EXPECT_QUANTITY_EQ(spooled.clock->position(), left.clock->position());
    EXPECT_FALSE(left.killcam.has_value());
}

TEST(InteractKillCamTest, OtherStatesAreUnchanged) {
    EXPECT_FALSE(interactKillCam(SpoolState{}).clock.has_value());
    SpoolState const spooled = interactKillCam(spooledAt(30 * k_s));
    ASSERT_TRUE(spooled.clock.has_value());
    EXPECT_FALSE(spooled.killcam.has_value());
}

TEST(KillCamSpoolTest, OrdinarySpoolingNeverCarriesAKillCam) {
    SpoolState s = spooledAt(30 * k_s);
    EXPECT_FALSE(s.killcam.has_value());
    s = step(s, cmd(PlaybackCommandKind::k_jump_to, k_head));
    EXPECT_FALSE(s.clock.has_value());
    EXPECT_FALSE(s.killcam_ended);
}

// --- the kill-cam's slow motion: startKillCam with a shot and nextSpoolState --------------------

constexpr std::int64_t k_wall_step = k_s / 100;

int curveAt(NanosecondI64 position, NanosecondI64 shot, NanosecondI64 death) {
    return app::killCamSlowMotionPercent(position, shot, death);
}

TEST(StartKillCamTest, WithoutAShotRunsAtTheCurvesSpeedForAShotAtTheDeath) {
    SpoolState const s = killCam();
    ASSERT_TRUE(s.clock.has_value());
    ASSERT_TRUE(s.killcam.has_value());
    EXPECT_EQ(s.clock->percent(), curveAt(s.clock->position(), at(k_death), at(k_death)));
    EXPECT_QUANTITY_EQ(at(k_death), s.killcam->shot_time);
}

TEST(StartKillCamTest, AShotAtTheStartPositionStartsSlow) {
    NanosecondI64 const begin = at(k_death) - app::k_killcam_lead_cap_ns;
    SpoolState const s =
        startKillCam(at(k_start), at(k_head), at(k_death), app::k_killcam_lead_cap_ns, begin);
    ASSERT_TRUE(s.clock.has_value());
    ASSERT_TRUE(s.killcam.has_value());
    EXPECT_QUANTITY_EQ(begin, s.clock->position());
    EXPECT_EQ(s.clock->percent(), app::k_killcam_slow_percent);
    EXPECT_QUANTITY_EQ(begin, s.killcam->shot_time);
    EXPECT_FALSE(s.clock->paused());
}

TEST(StartKillCamTest, AStartInsideTheRampDownStartsBelowFullSpeed) {
    NanosecondI64 const begin = at(k_death) - app::k_killcam_lead_cap_ns;
    NanosecondI64 const shot =
        std::min(begin + (app::k_killcam_slow_ramp_down_ns / 2), at(k_death));
    SpoolState const s =
        startKillCam(at(k_start), at(k_head), at(k_death), app::k_killcam_lead_cap_ns, shot);
    ASSERT_TRUE(s.clock.has_value());
    ASSERT_TRUE(s.killcam.has_value());
    EXPECT_EQ(s.clock->percent(), curveAt(begin, shot, at(k_death)));
    EXPECT_LT(s.clock->percent(), 100);
    EXPECT_QUANTITY_EQ(shot, s.killcam->shot_time);
}

TEST(KillCamSpoolTest, UninteractedItFollowsTheCurveAndEndsOnItsOwn) {
    NanosecondI64 const shot = at(k_death) - (app::k_killcam_lead_cap_ns / 2);
    SpoolState s =
        startKillCam(at(k_start), at(k_head), at(k_death), app::k_killcam_lead_cap_ns, shot);
    std::int64_t const far_head = k_head + (100 * k_s);
    int iterations = 0;
    while (s.clock && iterations < 100'000) {
        s = step(s, std::nullopt, far_head, k_wall_step);
        ++iterations;
        if (s.clock) {
            EXPECT_FALSE(s.killcam_ended);
            EXPECT_EQ(s.clock->percent(), curveAt(s.clock->position(), shot, at(k_death)))
                << iterations;
        }
    }
    EXPECT_FALSE(s.clock.has_value());
    EXPECT_TRUE(s.killcam_ended);
}

TEST(KillCamSpoolTest, AShotAtTheDeathTakesMoreWallTimeThanTheRecordedSpan) {
    SpoolState s = killCam();
    ASSERT_TRUE(s.clock.has_value());
    ASSERT_TRUE(s.killcam.has_value());
    NanosecondI64 const span = s.killcam->end - s.clock->position();
    std::int64_t const far_head = k_head + (100 * k_s);
    std::int64_t wall = 0;
    while (s.clock && wall < 1000 * k_s) {
        s = step(s, std::nullopt, far_head, k_wall_step);
        wall += k_wall_step;
    }
    EXPECT_TRUE(s.killcam_ended);
    EXPECT_GT(at(wall), span);
}

TEST(KillCamSpoolTest, AfterACommandTheCurveNoLongerSetsTheSpeed) {
    NanosecondI64 const shot = at(k_death) - (app::k_killcam_lead_cap_ns / 2);
    SpoolState s =
        startKillCam(at(k_start), at(k_head), at(k_death), app::k_killcam_lead_cap_ns, shot);
    s = step(s, cmd(PlaybackCommandKind::k_slower), k_head + (100 * k_s));
    ASSERT_TRUE(s.clock.has_value());
    int const chosen = s.clock->percent();
    for (int i = 0; i < 400 && s.clock; ++i) {
        s = step(s, std::nullopt, k_head + (100 * k_s), k_wall_step);
        ASSERT_TRUE(s.clock.has_value());
        EXPECT_EQ(s.clock->percent(), chosen) << i;
    }
}

TEST(KillCamSpoolTest, InteractedTheCurveNoLongerSetsTheSpeed) {
    NanosecondI64 const shot = at(k_death) - (app::k_killcam_lead_cap_ns / 2);
    SpoolState s = interactKillCam(
        startKillCam(at(k_start), at(k_head), at(k_death), app::k_killcam_lead_cap_ns, shot));
    ASSERT_TRUE(s.clock.has_value());
    int const kept = s.clock->percent();
    for (int i = 0; i < 400 && s.clock; ++i) {
        s = step(s, std::nullopt, k_head + (100 * k_s), k_wall_step);
        ASSERT_TRUE(s.clock.has_value());
        EXPECT_EQ(s.clock->percent(), kept) << i;
    }
}

TEST(KillCamSpoolTest, PausedBelowTheEndItResumesAtTheCurvesSpeed) {
    // The buffer's head is the death: playing on pauses it there.
    SpoolState s = step(killCam(), std::nullopt, k_head, 10 * k_s);
    ASSERT_TRUE(s.clock.has_value());
    ASSERT_TRUE(s.clock->paused());
    s = step(s, std::nullopt, k_head + k_s, 0);
    ASSERT_TRUE(s.clock.has_value());
    EXPECT_FALSE(s.clock->paused());
    EXPECT_EQ(s.clock->percent(), curveAt(s.clock->position(), at(k_death), at(k_death)));
}

// --- fatalShotTime ---------------------------------------------------------------------------

constexpr std::uint64_t k_killer = 5;
constexpr std::uint64_t k_bystander = 6;
constexpr std::uint64_t k_round = 77;
constexpr weapon::WeaponType k_disc = weapon::WeaponType::k_disc_launcher_s;
constexpr weapon::WeaponType k_other_weapon = weapon::WeaponType::k_disc_launcher_m;
constexpr std::uint8_t k_disc_detail = static_cast<std::uint8_t>(k_disc);
constexpr std::int64_t k_kill_at = 50 * k_s;

NetGameEvent gameEvent(NetEventKind kind, std::uint64_t owner = k_killer,
                       std::uint64_t id = k_round, weapon::WeaponType w = k_disc) {
    NetGameEvent e;
    e.kind = kind;
    e.owner = owner;
    e.projectile_id = id;
    e.weapon = w;
    return e;
}

replay::TimedMessage events(std::int64_t t, std::vector<NetGameEvent> const& list) {
    return replay::TimedMessage{at(t), encodeGameEvents(list)};
}

NanosecondI64 shotOf(std::vector<replay::TimedMessage> const& msgs,
                     std::uint8_t detail = k_disc_detail) {
    return fatalShotTime(msgs, k_killer, detail, at(k_kill_at));
}

std::vector<replay::TimedMessage> aDirectHit() {
    return {events(k_kill_at - (2 * k_s), {gameEvent(NetEventKind::k_fire)}),
            events(k_kill_at, {gameEvent(NetEventKind::k_despawn)})};
}

TEST(FatalShotTimeTest, NonWeaponKillsAreTheDeath) {
    for (std::uint8_t const d :
         {k_kill_detail_melee, k_kill_detail_environment, k_kill_detail_collision,
          static_cast<std::uint8_t>(weapon::WeaponType::k_none)}) {
        EXPECT_QUANTITY_EQ(at(k_kill_at), shotOf(aDirectHit(), d)) << int{d};
    }
}

TEST(FatalShotTimeTest, AMeleeWeaponKillIsTheDeathDespiteTheKillersRounds) {
    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_sword, weapon::WeaponType::k_shock_baton,
          weapon::WeaponType::k_speed_lance}) {
        // The killer's disc rounds (k_round, 1) and, even, rounds tagged with the melee weapon
        // itself (2): none is the fatal round of a swing.
        std::vector<replay::TimedMessage> const msgs = {
            events(k_kill_at - (3 * k_s), {gameEvent(NetEventKind::k_fire, k_killer, 1)}),
            events(k_kill_at - (2 * k_s), {gameEvent(NetEventKind::k_fire),
                                           gameEvent(NetEventKind::k_fire, k_killer, 2, w)}),
            events(k_kill_at - k_s, {gameEvent(NetEventKind::k_explosion, k_killer, 1)}),
            events(k_kill_at, {gameEvent(NetEventKind::k_despawn),
                               gameEvent(NetEventKind::k_despawn, k_killer, 2, w)})};
        EXPECT_QUANTITY_EQ(at(k_kill_at), shotOf(msgs, static_cast<std::uint8_t>(w)))
            << static_cast<int>(w);
    }
}

TEST(FatalShotTimeTest, ADespawnMatchIsItsFiresTime) {
    EXPECT_QUANTITY_EQ(at(k_kill_at - (2 * k_s)), shotOf(aDirectHit()));
}

TEST(FatalShotTimeTest, AnExplosionMatchIsItsFiresTime) {
    std::vector<replay::TimedMessage> const msgs = {
        events(k_kill_at - (3 * k_s), {gameEvent(NetEventKind::k_fire)}),
        events(k_kill_at - k_s, {gameEvent(NetEventKind::k_explosion)})};
    EXPECT_QUANTITY_EQ(at(k_kill_at - (3 * k_s)), shotOf(msgs));
}

TEST(FatalShotTimeTest, TheLaterEndingRoundWinsOverALaterFire) {
    // Round 1 fired first but ended last; round 2 fired later and ended earlier.
    std::vector<replay::TimedMessage> const msgs = {
        events(k_kill_at - (4 * k_s), {gameEvent(NetEventKind::k_fire, k_killer, 1)}),
        events(k_kill_at - (3 * k_s), {gameEvent(NetEventKind::k_fire, k_killer, 2)}),
        events(k_kill_at - (2 * k_s), {gameEvent(NetEventKind::k_despawn, k_killer, 2)}),
        events(k_kill_at - k_s, {gameEvent(NetEventKind::k_despawn, k_killer, 1)})};
    EXPECT_QUANTITY_EQ(at(k_kill_at - (4 * k_s)), shotOf(msgs));
}

TEST(FatalShotTimeTest, AnotherOwnersOrWeaponsEndIsIgnored) {
    std::vector<replay::TimedMessage> msgs = aDirectHit();
    msgs.push_back(events(k_kill_at - k_s, {gameEvent(NetEventKind::k_fire, k_bystander, 99)}));
    msgs.push_back(
        events(k_kill_at - k_s, {gameEvent(NetEventKind::k_fire, k_killer, 98, k_other_weapon)}));
    msgs.push_back(events(k_kill_at, {gameEvent(NetEventKind::k_despawn, k_bystander, 99)}));
    msgs.push_back(
        events(k_kill_at, {gameEvent(NetEventKind::k_despawn, k_killer, 98, k_other_weapon)}));
    EXPECT_QUANTITY_EQ(at(k_kill_at - (2 * k_s)), shotOf(msgs));
}

TEST(FatalShotTimeTest, AFireOfTheSameIdWithAnotherWeaponIsIgnored) {
    std::vector<replay::TimedMessage> msgs = aDirectHit();
    msgs.insert(msgs.begin() + 1, events(k_kill_at - k_s, {gameEvent(NetEventKind::k_fire, k_killer,
                                                                     k_round, k_other_weapon)}));
    EXPECT_QUANTITY_EQ(at(k_kill_at - (2 * k_s)), shotOf(msgs));
}

TEST(FatalShotTimeTest, AnEndOfTheSameIdByAnotherOwnerOrWeaponIsIgnored) {
    std::vector<replay::TimedMessage> msgs = aDirectHit();
    msgs.push_back(events(k_kill_at, {gameEvent(NetEventKind::k_despawn, k_bystander)}));
    msgs.push_back(
        events(k_kill_at, {gameEvent(NetEventKind::k_despawn, k_killer, k_round, k_other_weapon)}));
    EXPECT_QUANTITY_EQ(at(k_kill_at - (2 * k_s)), shotOf(msgs));
}

TEST(FatalShotTimeTest, AFireOfTheSameIdByAnotherOwnerIsIgnored) {
    std::vector<replay::TimedMessage> const msgs = {
        events(k_kill_at - (3 * k_s), {gameEvent(NetEventKind::k_fire)}),
        events(k_kill_at - (2 * k_s), {gameEvent(NetEventKind::k_fire, k_bystander)}),
        events(k_kill_at, {gameEvent(NetEventKind::k_despawn)})};
    EXPECT_QUANTITY_EQ(at(k_kill_at - (3 * k_s)), shotOf(msgs));
}

TEST(FatalShotTimeTest, AnEndPastTheSlackAfterTheDeathIsIgnored) {
    NanosecondI64 const past = at(k_kill_at) + app::k_killcam_round_end_slack_ns + at(1);
    std::vector<replay::TimedMessage> const msgs = {
        events(k_kill_at - (2 * k_s), {gameEvent(NetEventKind::k_fire)}),
        replay::TimedMessage{past, encodeGameEvents({gameEvent(NetEventKind::k_despawn)})}};
    EXPECT_QUANTITY_EQ(at(k_kill_at), shotOf(msgs));
}

TEST(FatalShotTimeTest, AnEndWithinTheSlackAfterTheDeathCounts) {
    for (NanosecondI64 const end :
         {at(k_kill_at) + at(1), at(k_kill_at) + app::k_killcam_round_end_slack_ns}) {
        std::vector<replay::TimedMessage> const msgs = {
            events(k_kill_at - (2 * k_s), {gameEvent(NetEventKind::k_fire)}),
            replay::TimedMessage{end, encodeGameEvents({gameEvent(NetEventKind::k_despawn)})}};
        EXPECT_QUANTITY_EQ(at(k_kill_at - (2 * k_s)), shotOf(msgs));
    }
}

TEST(FatalShotTimeTest, AFireAfterTheDeathNeverCounts) {
    NanosecondI64 const late_fire = at(k_kill_at) + (app::k_killcam_round_end_slack_ns / 2);
    std::vector<replay::TimedMessage> const msgs = {
        replay::TimedMessage{late_fire, encodeGameEvents({gameEvent(NetEventKind::k_fire)})},
        replay::TimedMessage{at(k_kill_at) + app::k_killcam_round_end_slack_ns,
                             encodeGameEvents({gameEvent(NetEventKind::k_despawn)})}};
    EXPECT_QUANTITY_EQ(at(k_kill_at), shotOf(msgs));
}

TEST(FatalShotTimeTest, AFireOnlyAfterTheEndIsTheDeath) {
    std::vector<replay::TimedMessage> const msgs = {
        events(k_kill_at - (2 * k_s), {gameEvent(NetEventKind::k_despawn)}),
        events(k_kill_at - k_s, {gameEvent(NetEventKind::k_fire)})};
    EXPECT_QUANTITY_EQ(at(k_kill_at), shotOf(msgs));
}

TEST(FatalShotTimeTest, NoEndEventIsTheDeath) {
    EXPECT_QUANTITY_EQ(at(k_kill_at), shotOf({}));
    std::vector<replay::TimedMessage> const fire_only = {
        events(k_kill_at - (2 * k_s), {gameEvent(NetEventKind::k_fire)})};
    EXPECT_QUANTITY_EQ(at(k_kill_at), shotOf(fire_only));
}

TEST(FatalShotTimeTest, BouncesAndAttachesAreNotEnds) {
    std::vector<replay::TimedMessage> const msgs = {
        events(k_kill_at - (2 * k_s), {gameEvent(NetEventKind::k_fire)}),
        events(k_kill_at - k_s,
               {gameEvent(NetEventKind::k_bounce), gameEvent(NetEventKind::k_attach)})};
    EXPECT_QUANTITY_EQ(at(k_kill_at), shotOf(msgs));
}

TEST(FatalShotTimeTest, GarbageDatagramsAreSkippedAndTheRestStillCounts) {
    std::vector<std::byte> truncated = encodeGameEvents({gameEvent(NetEventKind::k_despawn)});
    truncated.resize(truncated.size() / 2);
    std::vector<replay::TimedMessage> const msgs = {
        events(k_kill_at - (2 * k_s), {gameEvent(NetEventKind::k_fire)}),
        replay::TimedMessage{at(k_kill_at - k_s), encodeStats({})},
        replay::TimedMessage{at(k_kill_at - k_s), {}},
        replay::TimedMessage{at(k_kill_at - k_s), truncated},
        events(k_kill_at, {gameEvent(NetEventKind::k_despawn)})};
    NanosecondI64 result{};
    EXPECT_NO_THROW(result = shotOf(msgs));
    EXPECT_QUANTITY_EQ(at(k_kill_at - (2 * k_s)), result);
}

TEST(FatalShotTimeTest, NeverAfterTheDeath) {
    std::vector<std::vector<replay::TimedMessage>> const cases = {
        aDirectHit(),
        {},
        {events(k_kill_at + k_s, {gameEvent(NetEventKind::k_fire)}),
         events(k_kill_at + (2 * k_s), {gameEvent(NetEventKind::k_despawn)})},
        {events(k_kill_at, {gameEvent(NetEventKind::k_fire), gameEvent(NetEventKind::k_despawn)})}};
    for (auto const& msgs : cases) {
        EXPECT_LE(shotOf(msgs), at(k_kill_at));
    }
}

// --- SpoolPublisher's first publish ---------------------------

constexpr std::int64_t k_sec = 1'000'000'000;
constexpr std::int64_t k_t0 = k_sec;
constexpr std::uint64_t k_shooter = 1;

replay::Record record(replay::RecordKind kind, std::int64_t t, std::vector<std::byte> payload) {
    return replay::Record{kind, NanosecondI64{t * ns}, std::move(payload)};
}

// World keys at k_t0 and k_t0 + 1 s, and a k_fire by agent 1 every 100 ms at k_t0 + 50 ms + n *
// 100 ms in between: (k_t0, k_t0 + 500 ms] holds exactly five fires.
replay::ReplayReader fireReader() {
    WorldState world;
    world.agents = {makeAgent(0.0, 5000.0, k_shooter)};
    std::vector<replay::Record> records;
    records.push_back(record(replay::RecordKind::k_world_key, k_t0,
                             serializeWorldState(world, SnapshotSections::k_full)));
    for (std::int64_t n = 0; n < 10; ++n) {
        std::int64_t const t = k_t0 + (k_sec / 20) + (n * k_sec / 10);
        NetGameEvent e;
        e.kind = NetEventKind::k_fire;
        e.tick = tickFromNanos(t - k_t0);
        e.owner = k_shooter;
        e.projectile_id = static_cast<std::uint64_t>(n + 1);
        records.push_back(record(replay::RecordKind::k_message, t, encodeGameEvents({e})));
    }
    world.tick = tickFromNanos(k_sec);
    records.push_back(record(replay::RecordKind::k_world_key, k_t0 + k_sec,
                             serializeWorldState(world, SnapshotSections::k_full)));
    replay::ReplayReader reader(replay::Header{});
    reader.append(std::move(records));
    return reader;
}

struct SpoolFixture {
    replay::ReplayReader reader = fireReader();
    replay::PlaybackClock clock{NanosecondI64{k_t0 * ns}, NanosecondI64{(k_t0 + k_sec) * ns}};
    SessionViewBuilder view;
    SoundQueue sounds;
    SoundSceneQueue loops;

    SpoolFixture() { clock.advance(NanosecondI64{(k_sec / 2) * ns}); }

    std::vector<SoundEvent> publish(SpoolPublisher& publisher, bool jumped) {
        publisher.publish(reader, clock, jumped, false, false, "t", 0, &view, &sounds, &loops);
        return sounds.drain();
    }
};

TEST(SpoolPublisherTest, ASeededFirstPublishPlaysTheFiresSinceTheSeed) {
    SpoolFixture f;
    SpoolPublisher publisher(NanosecondI64{k_t0 * ns});
    std::vector<SoundEvent> const played = f.publish(publisher, false);
    ASSERT_EQ(played.size(), 5u);
    for (SoundEvent const& e : played) EXPECT_EQ(e.kind, SoundKind::k_fire);
}

TEST(SpoolPublisherTest, ASeedLaterThanTheStartPlaysOnlyWhatFollowsIt) {
    SpoolFixture f;
    SpoolPublisher publisher(NanosecondI64{(k_t0 + (k_sec / 5)) * ns});
    EXPECT_EQ(f.publish(publisher, false).size(), 3u);
}

TEST(SpoolPublisherTest, ASeededFirstPublishThatJumpedPlaysNothing) {
    SpoolFixture f;
    SpoolPublisher publisher(NanosecondI64{k_t0 * ns});
    EXPECT_TRUE(f.publish(publisher, true).empty());
}

TEST(SpoolPublisherTest, ADefaultConstructedFirstPublishPlaysNothing) {
    SpoolFixture f;
    SpoolPublisher publisher;
    EXPECT_TRUE(f.publish(publisher, false).empty());
}

TEST(SpoolPublisherTest, ResetForgetsTheSeedAsIfDefaultConstructed) {
    SpoolFixture f;
    SpoolPublisher publisher(NanosecondI64{k_t0 * ns});
    publisher.reset();
    EXPECT_TRUE(f.publish(publisher, false).empty());
}

// The list of the shown moment: none before the first record, also after a jump back, and nothing
// left of what the view held before.
TEST(SpoolPublisherTest, TheSpectatorListIsTheOneOfThePosition) {
    SpectatorList const first{.total = 1, .names = {"ada"}};
    SpectatorList const second{.total = 9, .names = {"ada", "bob"}};
    std::vector<std::byte> const world =
        serializeWorldState(WorldState{}, SnapshotSections::k_full);
    std::vector<replay::Record> records;
    records.push_back(record(replay::RecordKind::k_world_key, k_t0, world));
    records.push_back(
        record(replay::RecordKind::k_message, k_t0 + (3 * k_sec / 10), encodeSpectators(first)));
    records.push_back(
        record(replay::RecordKind::k_message, k_t0 + (6 * k_sec / 10), encodeSpectators(second)));
    records.push_back(record(replay::RecordKind::k_world_key, k_t0 + k_sec, world));
    SpoolFixture f;
    f.reader = replay::ReplayReader(replay::Header{});
    f.reader.append(std::move(records));
    f.view.setSpectators({.total = 1, .names = {"live"}});
    SpoolPublisher publisher;
    for (auto const& [tenth, expected] : {std::pair{1, SpectatorList{}}, std::pair{7, second},
                                          std::pair{4, first}, std::pair{1, SpectatorList{}}}) {
        f.clock.jumpTo(NanosecondI64{(k_t0 + (tenth * k_sec / 10)) * ns});
        (void)f.publish(publisher, true);
        EXPECT_TRUE(*f.view.current().spectators == expected) << tenth;
    }
}

// --- SpoolPublisher's replay inputs -------------------------------------------------------------

constexpr std::int64_t k_tick = k_sec / 100;

std::vector<std::byte> inputBytes(bool jump) {
    PlayerInputState in;
    in.controls.jet_held = true;
    in.controls.thrust_z = 1;
    in.intents.jump_pressed = jump;
    return serializeWorldInput(WorldInput{{AgentInput(in)}});
}

// A server, k_high recording: one-agent world keys at k_t0 + n ticks for n in 0..4, inputs at
// ticks 1 (a jump) and 2, and a world delta at tick 5 that does not decode (so the segment of
// tick 4 does not decode either).
// With `tick3`, also an input at tick 3: a valid key (`k_valid`) or a delta that does not decode.
enum class Tick3Input : std::uint8_t { k_none, k_valid, k_corrupt };

replay::ReplayReader inputReader(Tick3Input tick3 = Tick3Input::k_none) {
    std::vector<replay::Record> records;
    for (std::int64_t n = 0; n < 5; ++n) {
        WorldState world;
        world.tick = tickFromNanos(n * k_tick);
        world.agents = {makeAgent(static_cast<double>(n), 5000.0, k_shooter)};
        records.push_back(record(replay::RecordKind::k_world_key, k_t0 + (n * k_tick),
                                 serializeWorldState(world, SnapshotSections::k_full)));
        if (n == 1 || n == 2) {
            records.push_back(
                record(replay::RecordKind::k_input_key, k_t0 + (n * k_tick), inputBytes(n == 1)));
        }
        if (n == 3 && tick3 == Tick3Input::k_valid) {
            records.push_back(
                record(replay::RecordKind::k_input_key, k_t0 + (n * k_tick), inputBytes(false)));
        }
        if (n == 3 && tick3 == Tick3Input::k_corrupt) {
            records.push_back(
                record(replay::RecordKind::k_input_delta, k_t0 + (n * k_tick), {std::byte{1}}));
        }
    }
    records.push_back(
        record(replay::RecordKind::k_world_delta, k_t0 + (5 * k_tick), {std::byte{1}}));
    replay::ReplayReader reader(
        replay::Header{replay::Role::k_server, replay::Fidelity::k_high, "flat", 0});
    reader.append(std::move(records));
    return reader;
}

struct InputSpool {
    replay::ReplayReader reader = inputReader();
    replay::PlaybackClock clock{NanosecondI64{k_t0 * ns},
                                NanosecondI64{(k_t0 + (5 * k_tick)) * ns}};
    SessionViewBuilder view;
    SoundQueue sounds;
    SoundSceneQueue loops;
    SpoolPublisher publisher;

    std::vector<ReplayAgentInput> publishAt(std::int64_t t) {
        clock.jumpTo(NanosecondI64{t * ns});
        publisher.publish(reader, clock, true, false, false, "t", 0, &view, &sounds, &loops);
        return *view.current().replay_inputs;
    }
};

// A non-empty list in the view, so that a publish that sets it empty is observable.
void seedInputs(SessionViewBuilder* view) {
    view->setReplayInputs({ReplayAgentInput{.agent_id = 99, .input = {}}});
}

TEST(SpoolPublisherInputsTest, OnAHighReaderTheyAreTheReadersInputsWithTheEdgeHold) {
    InputSpool f;
    for (std::int64_t t :
         {k_t0 + k_tick, k_t0 + (2 * k_tick), k_t0 + (2 * k_tick) + (k_tick / 2)}) {
        std::vector<ReplayAgentInput> const got = f.publishAt(t);
        std::vector<replay::RecordedAgentInput> const want = f.reader.inputsAt(
            NanosecondI64{t * ns}, NanosecondI64{k_replay_input_edge_hold_ns * ns});
        ASSERT_EQ(got.size(), want.size()) << t;
        for (std::size_t i = 0; i < got.size(); ++i) {
            EXPECT_EQ(got[i].agent_id, want[i].agent_id) << t;
            EXPECT_EQ(serializePlayerInput(got[i].input), serializePlayerInput(want[i].input)) << t;
            EXPECT_EQ(got[i].input.intents.jump_pressed, want[i].input.intents.jump_pressed) << t;
        }
    }
    // The fixture is meant to show something: the agent's inputs right after the jump.
    std::vector<ReplayAgentInput> const after_jump = f.publishAt(k_t0 + (2 * k_tick));
    ASSERT_EQ(after_jump.size(), 1u);
    EXPECT_EQ(after_jump[0].agent_id, k_shooter);
    EXPECT_TRUE(after_jump[0].input.controls.jet_held);
}

TEST(SpoolPublisherInputsTest, OnALowReaderTheyAreEmpty) {
    SpoolFixture f;
    seedInputs(&f.view);
    SpoolPublisher publisher;
    (void)f.publish(publisher, false);
    EXPECT_TRUE(f.view.current().replay_inputs->empty());
}

TEST(SpoolPublisherInputsTest, AWorldThatDoesNotDecodeEmptiesThem) {
    InputSpool f;
    ASSERT_FALSE(f.publishAt(k_t0 + (2 * k_tick)).empty());
    EXPECT_TRUE(f.publishAt(k_t0 + (5 * k_tick)).empty());
}

TEST(SpoolPublisherInputsTest, InputsThatDoNotDecodeAloneAreEmptyAndLeaveTheWorldAsOnSuccess) {
    InputSpool clean;
    clean.reader = inputReader(Tick3Input::k_valid);
    InputSpool broken;
    broken.reader = inputReader(Tick3Input::k_corrupt);
    seedInputs(&broken.view);
    std::int64_t const t = k_t0 + (3 * k_tick);
    ASSERT_FALSE(clean.publishAt(t).empty());
    EXPECT_TRUE(broken.publishAt(t).empty());
    SessionView const& a = clean.view.current();
    SessionView const& b = broken.view.current();
    EXPECT_EQ(a.world_tick, b.world_tick);
    ASSERT_EQ(a.others->size(), b.others->size());
    ASSERT_FALSE(b.others->empty());
    for (std::size_t i = 0; i < a.others->size(); ++i) {
        EXPECT_EQ((*a.others)[i].spawn.agent_id, (*b.others)[i].spawn.agent_id);
    }
}

// --- SessionViewBuilder::resetRoundsAbove -------------------------------------------------------

TEST(SessionViewBuilderResetRoundsAboveTest, AHigherEpochIsExceededByOne) {
    SessionViewBuilder builder;
    std::uint64_t const own = builder.current().round_epoch;
    builder.resetRoundsAbove(own + 7);
    EXPECT_EQ(builder.current().round_epoch, own + 8);
}

TEST(SessionViewBuilderResetRoundsAboveTest, ALowerOrEqualEpochBumpsTheOwnByOne) {
    SessionViewBuilder builder;
    builder.resetRounds();
    builder.resetRounds();
    std::uint64_t const own = builder.current().round_epoch;
    builder.resetRoundsAbove(own - 1);
    EXPECT_EQ(builder.current().round_epoch, own + 1);
    builder.resetRoundsAbove(own + 1);
    EXPECT_EQ(builder.current().round_epoch, own + 2);
}

TEST(SessionViewBuilderResetRoundsAboveTest, ClearsTheEndedRoundsLikeResetRounds) {
    ProjectileState p;
    p.spawn.id = 11;
    p.live.prev_position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    p.live.position = Vec3Point<ExactLength>{100 * mm, 0 * mm, 0 * mm};
    WorldState with_round;
    with_round.projectiles = {p};
    WorldState without_round;
    without_round.tick = tickFromNanos(k_physics_tick_ns);
    SessionViewBuilder builder;
    SnapshotBuffer<SessionView> buffer;
    builder.observeRounds(with_round);
    builder.observeRounds(without_round);
    builder.publish(&buffer);
    ASSERT_FALSE(buffer.read().ended_rounds->empty());
    builder.resetRoundsAbove(0);
    builder.publish(&buffer);
    EXPECT_TRUE(buffer.read().ended_rounds->empty());
}

// --- SessionViewBuilder::setReplayPlayback -------------------------------------------------------

TEST(SessionViewBuilderSetReplayPlaybackTest, SetsTheSpeedFractionFromThePercentWhateverWasPassed) {
    for (int const percent : {-replay::k_speed_max_percent, -150, 5, 100, 400}) {
        SessionViewBuilder builder;
        PlaybackView playback;
        playback.active = true;
        playback.percent = percent;
        playback.position_ns = 7;
        playback.speed_fraction = 0.123;
        builder.setReplayPlayback(playback);
        PlaybackView const& got = builder.current().replay_playback;
        EXPECT_DOUBLE_EQ(got.speed_fraction, playbackFractionOfPercent(percent)) << percent;
        EXPECT_EQ(got.percent, percent);
        EXPECT_EQ(got.position_ns, 7);
        EXPECT_TRUE(got.active);
    }
}

// --- LiveSoundGate ---------------------------------------------------------------------------

SoundEvent gateEvent(SoundKind kind, std::int64_t play_at, std::int64_t epoch) {
    return SoundEvent{.kind = kind,
                      .source_id = 4,
                      .source_position = {1.0, 2.0, 3.0},
                      .intensity = 0.5,
                      .play_at_ns = play_at,
                      .tape_epoch_ns = epoch};
}

TEST(LiveSoundGateTest, SettlingLiveForwardsInOrderWithTheLiveEpoch) {
    LiveSoundGate gate;
    gate.sink()->push(gateEvent(SoundKind::k_fire, 10, 1));
    gate.sink()->push(gateEvent(SoundKind::k_explosion, 20, 2));
    SoundQueue out;
    gate.settle(true, 777, &out);
    std::vector<SoundEvent> const got = out.drain();
    ASSERT_EQ(got.size(), 2u);
    EXPECT_EQ(got[0].kind, SoundKind::k_fire);
    EXPECT_EQ(got[0].play_at_ns, 10);
    EXPECT_EQ(got[1].kind, SoundKind::k_explosion);
    EXPECT_EQ(got[1].play_at_ns, 20);
    for (SoundEvent const& e : got) {
        EXPECT_EQ(e.tape_epoch_ns, 777);
        EXPECT_EQ(e.source_id, std::optional<std::uint64_t>{4});
        EXPECT_DOUBLE_EQ(e.source_position.y, 2.0);
        EXPECT_DOUBLE_EQ(e.intensity, 0.5);
    }
}

TEST(LiveSoundGateTest, SettlingNotLiveDiscardsAndNothingLeaksIntoALaterSettle) {
    LiveSoundGate gate;
    gate.sink()->push(gateEvent(SoundKind::k_fire, 10, 1));
    SoundQueue out;
    gate.settle(false, 777, &out);
    EXPECT_TRUE(out.drain().empty());
    gate.settle(true, 778, &out);
    EXPECT_TRUE(out.drain().empty());

    gate.sink()->push(gateEvent(SoundKind::k_bounce, 30, 1));
    gate.settle(true, 779, &out);
    std::vector<SoundEvent> const got = out.drain();
    ASSERT_EQ(got.size(), 1u);
    EXPECT_EQ(got[0].kind, SoundKind::k_bounce);
    gate.settle(true, 780, &out);
    EXPECT_TRUE(out.drain().empty());
}

// --- deducedBounceDatagrams ------------------------------------------------------------------

BounceEvent deducedBounce(std::uint64_t owner, std::uint64_t id) {
    return BounceEvent{.tick = tickFromNanos(0),
                       .owner = owner,
                       .projectile_id = id,
                       .weapon = weapon::WeaponType::k_grenade_bouncy_explosive};
}

TEST(DeducedBounceDatagramsTest, NothingToRecordIsNoDatagram) {
    EXPECT_TRUE(deducedBounceDatagrams({}, {}, 3).empty());
}

TEST(DeducedBounceDatagramsTest, OwnThenRemoteSplitAtTheMessageCapWithTheGeneration) {
    std::size_t const n = 2 * k_max_game_events_per_message + 1;
    std::vector<BounceEvent> own;
    std::vector<BounceEvent> remote;
    for (std::uint64_t i = 0; i < n; ++i) {
        if (i < k_max_game_events_per_message + 3) {
            own.push_back(deducedBounce(1, i));
        } else {
            remote.push_back(deducedBounce(2, i));
        }
    }
    std::vector<std::vector<std::byte>> const datagrams = deducedBounceDatagrams(own, remote, 9);
    ASSERT_EQ(datagrams.size(), 3u);
    std::vector<NetGameEvent> all;
    for (std::vector<std::byte> const& d : datagrams) {
        EXPECT_EQ(decodeGameEventsMapGeneration(d), 9u);
        std::vector<NetGameEvent> const events = decodeGameEvents(d);
        EXPECT_LE(events.size(), k_max_game_events_per_message);
        for (NetGameEvent const& e : events) EXPECT_EQ(e.kind, NetEventKind::k_bounce);
        all.insert(all.end(), events.begin(), events.end());
    }
    ASSERT_EQ(all.size(), n);
    for (std::size_t i = 0; i < n; ++i) EXPECT_EQ(all[i].projectile_id, i) << i;
}

TEST(DeducedBounceDatagramsTest, OnlyRemoteBouncesStillRecord) {
    std::vector<std::vector<std::byte>> const datagrams =
        deducedBounceDatagrams({}, {deducedBounce(2, 5)}, 1);
    ASSERT_EQ(datagrams.size(), 1u);
    std::vector<NetGameEvent> const events = decodeGameEvents(datagrams[0]);
    ASSERT_EQ(events.size(), 1u);
    EXPECT_EQ(events[0].owner, 2u);
}

// --- recordingTimeOfTick ------------------------------------------------------------------------

constexpr std::int64_t k_grid = k_physics_tick_ns;
constexpr std::int64_t k_rt_start = 3 * k_s;
constexpr std::int64_t k_rt_end = k_rt_start + (600 * k_grid);
constexpr std::int64_t k_tick_base = 50 * k_s;

// World tick k_tick_base + (t - start): one world tick per recorded tick, strictly increasing.
TickPoint linearTick(NanosecondI64 t) {
    return tickFromNanos(k_tick_base + (t.numerical_value_in(ns) - k_rt_start));
}

NanosecondI64 timeOf(TickPoint tick, std::function<TickPoint(NanosecondI64)> const& tick_at) {
    return recordingTimeOfTick(at(k_rt_start), at(k_rt_end), tick, tick_at);
}

TEST(RecordingTimeOfTickTest, AtOrBeforeTheFirstTickGivesStart) {
    EXPECT_QUANTITY_EQ(timeOf(tickFromNanos(k_tick_base), linearTick), at(k_rt_start));
    EXPECT_QUANTITY_EQ(timeOf(tickFromNanos(k_tick_base - (10 * k_grid)), linearTick),
                       at(k_rt_start));
}

TEST(RecordingTimeOfTickTest, BeyondTheLastTickGivesEnd) {
    TickPoint const beyond = tickFromNanos(k_tick_base + (k_rt_end - k_rt_start) + k_grid);
    EXPECT_QUANTITY_EQ(timeOf(beyond, linearTick), at(k_rt_end));
}

TEST(RecordingTimeOfTickTest, AnExactMiddleHitGivesItsTime) {
    std::int64_t const middle = k_rt_start + (217 * k_grid);
    EXPECT_QUANTITY_EQ(timeOf(linearTick(at(middle)), linearTick), at(middle));
}

TEST(RecordingTimeOfTickTest, APlateauGivesTheEarliestTimeReachingIt) {
    std::int64_t const plateau_from = k_rt_start + (300 * k_grid);
    std::int64_t const plateau_to = plateau_from + (7 * k_grid);
    auto const tick_at = [&](NanosecondI64 t) {
        std::int64_t const v = t.numerical_value_in(ns);
        if (v < plateau_from) return linearTick(t);
        if (v <= plateau_to) return linearTick(at(plateau_from));
        return linearTick(at(v - (7 * k_grid)));
    };
    EXPECT_QUANTITY_EQ(timeOf(linearTick(at(plateau_from)), tick_at), at(plateau_from));
}

TEST(RecordingTimeOfTickTest, TheResultIsOnTheGridAndTheEarliestReachingTheTick) {
    // A target between two grid times lands on the later one.
    TickPoint const target = tickFromNanos(k_tick_base + (123 * k_grid) + (k_grid / 2));
    NanosecondI64 const r = timeOf(target, linearTick);
    EXPECT_EQ((r.numerical_value_in(ns) - k_rt_start) % k_grid, 0);
    EXPECT_TRUE(linearTick(r) >= target);
    EXPECT_TRUE(linearTick(r - at(k_grid)) < target);
}

TEST(RecordingTimeOfTickTest, ProbesStayWithinTheStatedBound) {
    std::int64_t const steps = ((k_rt_end - k_rt_start) / k_grid) + 1;
    int bound = 0;
    while ((std::int64_t{1} << bound) < steps) ++bound;  // ceil(log2(steps))
    bound += 1;
    for (std::int64_t const i :
         {std::int64_t{1}, std::int64_t{217}, std::int64_t{599}, std::int64_t{600}}) {
        int calls = 0;
        auto const counting = [&](NanosecondI64 t) {
            ++calls;
            return linearTick(t);
        };
        (void)timeOf(linearTick(at(k_rt_start + (i * k_grid))), counting);
        EXPECT_LE(calls, bound) << i;
    }
}

TEST(MakeMatchViewTest, CopiesTheOvertime) {
    for (OvertimeKind const kind :
         {OvertimeKind::k_none, OvertimeKind::k_sudden_death, OvertimeKind::k_flag_held}) {
        MatchStateData state;
        state.mode = ModeKind::k_ctf;
        state.overtime = kind;
        EXPECT_EQ(makeMatchView(state, 0, 11, 1, {}).overtime, kind);
    }
}

TEST(MakeMatchViewTest, CopiesTheShootoutLines) {
    MatchStateData state;
    state.shootout_lines[1] = {11, 12};
    state.shootout_lines[2] = {21};
    MatchViewState const view = makeMatchView(state, 0, 11, 1, {});
    EXPECT_EQ(view.shootout_lines, state.shootout_lines);
    MatchViewState const empty = makeMatchView(MatchStateData{}, 0, 11, 1, {});
    for (auto const& line : empty.shootout_lines) EXPECT_TRUE(line.empty());
}

// --- SpoolPublisher: rebuilt round flight (ghosts) ---------------------------------------------

constexpr std::uint64_t k_ghost = 501;
constexpr weapon::WeaponType k_ghost_weapon = weapon::WeaponType::k_disc_launcher_m;
constexpr std::int64_t k_ghost_last_tick = 60;

Vec3Point<ExactLength> mmPoint(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3Point<ExactLength>{x * mm, y * mm, z * mm};
}

/// Round k_ghost fired by k_shooter at `fire_tick` from `muzzle`; ends at `end_tick` (when set) at
/// `end_pos`; held by the world records from `held_from` (when set) at `held_pos` plus 1 m per
/// tick along x.
struct GhostScript {
    std::int64_t fire_tick = 7;
    Vec3Point<ExactLength> muzzle = mmPoint(0, 0, 0);
    std::optional<std::int64_t> end_tick;
    Vec3Point<ExactLength> end_pos = mmPoint(0, 0, 0);
    std::optional<std::int64_t> held_from;
    Vec3Point<ExactLength> held_pos = mmPoint(0, 0, 0);
};

ProjectileState ghostHeldAt(GhostScript const& g, std::int64_t tick) {
    ProjectileState p;
    p.spawn.id = k_ghost;
    p.spawn.owner = k_shooter;
    p.spawn.weapon = k_ghost_weapon;
    p.spawn.spawn_timestamp = tickFromNanos(g.fire_tick * k_tick);
    p.spawn.origin = g.muzzle;
    p.live.position = g.held_pos;
    p.live.position.x += (tick - *g.held_from) * 1000 * mm;
    p.live.prev_position = p.live.position;
    return p;
}

/// The world record of tick `n` of `g`'s reader.
WorldState ghostWorld(GhostScript const& g, std::int64_t n) {
    WorldState world;
    world.tick = tickFromNanos(n * k_tick);
    world.agents = {makeAgent(0.0, 5000.0, k_shooter)};
    if (g.held_from && n >= *g.held_from) world.projectiles.push_back(ghostHeldAt(g, n));
    return world;
}

std::vector<std::byte> ghostEvent(NetEventKind kind, std::int64_t tick,
                                  Vec3Point<ExactLength> pos) {
    NetGameEvent e;
    e.kind = kind;
    e.tick = tickFromNanos(tick * k_tick);
    e.owner = k_shooter;
    e.projectile_id = k_ghost;
    e.weapon = k_ghost_weapon;
    e.position = pos;
    return encodeGameEvents({e});
}

/// A k_low-like reader: world keys every 5 ticks over [0, k_ghost_last_tick] and `g`'s events.
replay::ReplayReader ghostReader(GhostScript const& g) {
    std::vector<replay::Record> records;
    for (std::int64_t n = 0; n <= k_ghost_last_tick; ++n) {
        if (n % 5 == 0) {
            records.push_back(
                record(replay::RecordKind::k_world_key, k_t0 + (n * k_tick),
                       serializeWorldState(ghostWorld(g, n), SnapshotSections::k_full)));
        }
        if (n == g.fire_tick) {
            records.push_back(record(replay::RecordKind::k_message, k_t0 + (n * k_tick),
                                     ghostEvent(NetEventKind::k_fire, n, g.muzzle)));
        }
        if (g.end_tick && n == *g.end_tick) {
            records.push_back(record(replay::RecordKind::k_message, k_t0 + (n * k_tick),
                                     ghostEvent(NetEventKind::k_despawn, n, g.end_pos)));
        }
    }
    replay::ReplayReader reader(replay::Header{});
    reader.append(std::move(records));
    return reader;
}

struct GhostSpool {
    explicit GhostSpool(GhostScript const& g) : reader(ghostReader(g)) {}

    replay::ReplayReader reader;
    replay::PlaybackClock clock{NanosecondI64{k_t0 * ns},
                                NanosecondI64{(k_t0 + (k_ghost_last_tick * k_tick)) * ns}};
    SessionViewBuilder view;
    SoundQueue sounds;
    SoundSceneQueue loops;
    SpoolPublisher publisher;

    void publish(bool jumped, replay::RoundSightings const* sightings = nullptr) {
        publisher.publish(reader, clock, jumped, false, false, "t", 0, &view, &sounds, &loops,
                          sightings);
        (void)sounds.drain();
    }
    /// One tick of wall time, then a forward publish.
    void step(replay::RoundSightings const* sightings = nullptr) {
        clock.advance(NanosecondI64{k_tick * ns});
        publish(false, sightings);
    }
    [[nodiscard]] std::vector<ProjectileState> ghosts() const {
        std::vector<ProjectileState> out;
        for (ProjectileState const& p : *view.current().projectiles) {
            if (p.spawn.id == k_ghost) out.push_back(p);
        }
        return out;
    }
    [[nodiscard]] TickPoint tick() const { return view.current().world_tick; }
};

void expectPoint(Vec3Point<ExactLength> const& want, Vec3Point<ExactLength> const& got) {
    EXPECT_QUANTITY_EQ(want.x, got.x);
    EXPECT_QUANTITY_EQ(want.y, got.y);
    EXPECT_QUANTITY_EQ(want.z, got.z);
}

TEST(SpoolPublisherGhostTest, ARoundNoWorldHeldFliesFromTheMuzzleAndEndsWithItsTrail) {
    GhostScript g;
    g.fire_tick = 7;
    g.muzzle = mmPoint(100, 200, 300);
    g.end_tick = 9;
    g.end_pos = mmPoint(4100, 200, 300);
    GhostSpool f(g);
    f.publish(false);
    bool seen_at_fire = false;
    std::optional<EndedRound> ended;
    for (std::int64_t n = 1; n <= 30; ++n) {
        f.step();
        if (f.tick() == tickFromNanos(g.fire_tick * k_tick)) {
            std::vector<ProjectileState> const r = f.ghosts();
            ASSERT_EQ(r.size(), 1u);
            expectPoint(g.muzzle, r[0].live.position);
            seen_at_fire = true;
        }
        SnapshotBuffer<SessionView> buffer;
        f.view.publish(&buffer);
        for (EndedRound const& e : *buffer.read().ended_rounds) {
            if (e.id == k_ghost && !ended) ended = e;
        }
    }
    EXPECT_TRUE(seen_at_fire);
    ASSERT_TRUE(ended.has_value()) << "the round never reached the ended rounds";
    expectPoint(g.muzzle, ended->muzzle);
    expectPoint(g.end_pos, ended->end_position);
}

TEST(SpoolPublisherGhostTest, BeforeItsSightingAHeldRoundIsOneCopyOnTheChord) {
    GhostScript g;
    g.fire_tick = 7;
    g.held_from = 10;
    g.held_pos = mmPoint(3000, 0, 0);
    replay::RoundSightings sightings;
    sightings.observe(ghostWorld(g, 10));
    ASSERT_TRUE(sightings.find(k_ghost).has_value());
    GhostSpool f(g);
    f.publish(false, &sightings);
    int checked = 0;
    for (std::int64_t n = 1; n <= 20; ++n) {
        f.step(&sightings);
        TickPoint const x = f.tick();
        if (x < tickFromNanos(7 * k_tick) || x >= tickFromNanos(10 * k_tick)) continue;
        std::int64_t const flown = (x - tickFromNanos(7 * k_tick)).numerical_value_in(ns) / k_tick;
        std::vector<ProjectileState> const r = f.ghosts();
        ASSERT_EQ(r.size(), 1u) << flown;
        expectPoint(mmPoint(1000 * flown, 0, 0), r[0].live.position);
        ++checked;
    }
    EXPECT_EQ(checked, 3);
}

TEST(SpoolPublisherGhostTest, AJumpedPublishAndTheNextShowARoundFiredBeforeTheJump) {
    GhostScript g;
    g.fire_tick = 10;
    g.end_tick = 40;
    g.end_pos = mmPoint(3000, 0, 0);
    GhostSpool f(g);
    f.clock.jumpTo(NanosecondI64{(k_t0 + (30 * k_tick)) * ns});  // 200 ms after the fire
    f.publish(true);
    ASSERT_EQ(f.tick(), tickFromNanos(30 * k_tick));
    std::vector<ProjectileState> const in_jump = f.ghosts();
    ASSERT_EQ(in_jump.size(), 1u) << "the jumped publish itself back-scans";
    expectPoint(mmPoint(2000, 0, 0), in_jump[0].live.position);
    f.step();
    ASSERT_EQ(f.tick(), tickFromNanos(31 * k_tick));
    std::vector<ProjectileState> const r = f.ghosts();
    ASSERT_EQ(r.size(), 1u);
    expectPoint(mmPoint(2100, 0, 0), r[0].live.position);
}

TEST(SpoolPublisherGhostTest, PlayingBackwardsShowsNoGhost) {
    GhostScript g;
    g.fire_tick = 10;
    g.end_tick = 40;
    g.end_pos = mmPoint(3000, 0, 0);
    GhostSpool f(g);
    setPercent(&f.clock, -100);
    ASSERT_LT(f.clock.percent(), 0);
    f.clock.jumpTo(NanosecondI64{(k_t0 + (45 * k_tick)) * ns});
    f.publish(true);
    EXPECT_TRUE(f.ghosts().empty());
    for (std::int64_t n = 1; n <= 40; ++n) {
        f.step();
        EXPECT_TRUE(f.ghosts().empty()) << n;
    }
}

// --- SpoolPublisher: beam hums across a replay jump ---------------------------------------------

constexpr std::uint64_t k_rail = 601;
constexpr std::int64_t k_rail_last_held = 11;
constexpr std::int64_t k_rail_reader_last_tick = 60;

/// A reader with a world key every tick over [0, k_rail_reader_last_tick]; the worlds of ticks
/// 10..k_rail_last_held hold railgun round k_rail of k_shooter, later worlds no longer do.
replay::ReplayReader railReader() {
    std::vector<replay::Record> records;
    for (std::int64_t n = 0; n <= k_rail_reader_last_tick; ++n) {
        WorldState world;
        world.tick = tickFromNanos(n * k_tick);
        world.agents = {makeAgent(0.0, 5000.0, k_shooter)};
        if (n >= 10 && n <= k_rail_last_held) {
            ProjectileState rail;
            rail.spawn.id = k_rail;
            rail.spawn.owner = k_shooter;
            rail.spawn.weapon = weapon::WeaponType::k_railgun;
            rail.spawn.spawn_timestamp = tickFromNanos(10 * k_tick);
            rail.spawn.origin = mmPoint(0, 0, 0);
            rail.live.prev_position = mmPoint(0, 0, 0);
            rail.live.position = mmPoint(9000, 0, 0);
            world.projectiles.push_back(rail);
        }
        records.push_back(record(replay::RecordKind::k_world_key, k_t0 + (n * k_tick),
                                 serializeWorldState(world, SnapshotSections::k_full)));
    }
    replay::ReplayReader reader(replay::Header{});
    reader.append(std::move(records));
    return reader;
}

/// Publishes like the replay thread does: the publisher, then the view to its buffer.
struct RailSpool {
    replay::ReplayReader reader = railReader();
    replay::PlaybackClock clock{NanosecondI64{k_t0 * ns},
                                NanosecondI64{(k_t0 + (k_rail_reader_last_tick * k_tick)) * ns}};
    SessionViewBuilder view;
    SnapshotBuffer<SessionView> buffer;
    SoundQueue sounds;
    SoundSceneQueue loops;
    SpoolPublisher publisher;

    void publish(bool jumped) {
        publisher.publish(reader, clock, jumped, false, false, "t", 0, &view, &sounds, &loops);
        view.publish(&buffer);
        (void)sounds.drain();
    }
    void step() {
        clock.advance(NanosecondI64{k_tick * ns});
        publish(false);
    }
    void jumpToTick(std::int64_t n, bool jumped) {
        clock.jumpTo(NanosecondI64{(k_t0 + (n * k_tick)) * ns});
        publish(jumped);
    }
    [[nodiscard]] std::size_t hums() const {
        std::vector<LoopSource> const all = loops.read().loops;
        return static_cast<std::size_t>(
            std::count_if(all.begin(), all.end(), [](LoopSource const& l) {
                return l.kind == LoopKind::k_beam_hum && l.source_id == k_rail;
            }));
    }
    /// Forward steps until the scene hums or `max_steps` ran out; true when it hummed.
    bool playUntilHum(int max_steps) {
        for (int i = 0; i < max_steps; ++i) {
            step();
            if (hums() > 0) return true;
        }
        return false;
    }
};

TEST(SpoolPublisherBeamHumTest, ForwardPlayPastARailShotHumsOnce) {
    RailSpool f;
    f.publish(false);
    ASSERT_TRUE(f.playUntilHum(20));
    EXPECT_EQ(f.hums(), 1u);
}

TEST(SpoolPublisherBeamHumTest, AJumpBackBeforeTheShotDoesNotHum) {
    RailSpool f;
    f.publish(false);
    ASSERT_TRUE(f.playUntilHum(20));
    f.jumpToTick(5, true);
    EXPECT_EQ(f.hums(), 0u);
}

TEST(SpoolPublisherBeamHumTest, ANegativeSpeedPublishAfterTheShotDoesNotHum) {
    RailSpool f;
    f.publish(false);
    ASSERT_TRUE(f.playUntilHum(20));
    setPercent(&f.clock, -100);
    ASSERT_LT(f.clock.percent(), 0);
    f.step();
    EXPECT_EQ(f.hums(), 0u);
}

TEST(SpoolPublisherBeamHumTest, AnEarlierWorldTickWithoutAJumpFlagDoesNotHum) {
    RailSpool f;
    f.publish(false);
    ASSERT_TRUE(f.playUntilHum(20));
    TickPoint const before = f.buffer.read().world_tick;
    f.jumpToTick(k_rail_last_held, false);
    ASSERT_LT(f.buffer.read().world_tick, before);
    ASSERT_GT(f.clock.percent(), 0);
    EXPECT_EQ(f.hums(), 0u);
}

TEST(SpoolPublisherBeamHumTest, ForwardJumpBackForwardHumsOnlyAfterTheShotEachTime) {
    RailSpool f;
    f.publish(false);
    ASSERT_TRUE(f.playUntilHum(20));
    EXPECT_EQ(f.hums(), 1u);
    f.jumpToTick(5, true);
    EXPECT_EQ(f.hums(), 0u) << "the jumped publish";
    for (std::int64_t n = 6; n < 10; ++n) {
        f.step();
        ASSERT_LT(f.buffer.read().world_tick, tickFromNanos(10 * k_tick));
        EXPECT_EQ(f.hums(), 0u) << "before the shot, tick " << n;
    }
    ASSERT_TRUE(f.playUntilHum(20)) << "the hum returns after the shot";
    EXPECT_EQ(f.hums(), 1u);
}

}  // namespace
}  // namespace unbound
