/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/match_summary.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>

namespace unbound::shell {
namespace {

std::shared_ptr<MatchSummaryTag const> tag(MatchSummaryKind kind, std::int64_t tick_ns,
                                           std::uint32_t round = 0) {
    auto t = std::make_shared<MatchSummaryTag>();
    t->summary.kind = kind;
    t->summary.round_index = round;
    t->summary.tick = tickFromNanos(tick_ns);
    return t;
}

SessionView viewOn(char const* map, MatchPhase phase = MatchPhase::k_intermission) {
    SessionView v;
    v.session.map_name = map;
    v.match.phase = phase;
    return v;
}

// A state that has seen map "m" once with nothing shown.
MatchSummaryScreenState fresh() {
    MatchSummaryScreenState s;
    observeMatchSummaries(s, viewOn("m"));
    return s;
}

// ---- sameSummary ----

TEST(MatchSummaryTest, SameSummaryComparesKindRoundAndTick) {
    auto const a = tag(MatchSummaryKind::k_match, 100, 1);
    EXPECT_TRUE(sameSummary(a.get(), tag(MatchSummaryKind::k_match, 100, 1).get()));
    EXPECT_FALSE(sameSummary(a.get(), tag(MatchSummaryKind::k_map, 100, 1).get()));
    EXPECT_FALSE(sameSummary(a.get(), tag(MatchSummaryKind::k_match, 101, 1).get()));
    EXPECT_FALSE(sameSummary(a.get(), tag(MatchSummaryKind::k_match, 100, 2).get()));
    EXPECT_FALSE(sameSummary(a.get(), nullptr));
    EXPECT_TRUE(sameSummary(nullptr, nullptr));
}

// ---- observeMatchSummaries ----

TEST(MatchSummaryTest, ArrivalOpensPassive) {
    auto s = fresh();
    SessionView v = viewOn("m");
    v.match_summary = tag(MatchSummaryKind::k_match, 100);
    observeMatchSummaries(s, v);
    EXPECT_TRUE(s.open);
    EXPECT_FALSE(s.focused);
    EXPECT_TRUE(sameSummary(s.shown.get(), v.match_summary.get()));
}

TEST(MatchSummaryTest, BothNewInOneFrameShowsTheMapOne) {
    auto s = fresh();
    SessionView v = viewOn("m");
    v.match_summary = tag(MatchSummaryKind::k_match, 100);
    v.map_summary = tag(MatchSummaryKind::k_map, 100);
    observeMatchSummaries(s, v);
    EXPECT_TRUE(sameSummary(s.shown.get(), v.map_summary.get()));
}

TEST(MatchSummaryTest, SameSummaryAgainAfterCloseStaysClosed) {
    auto s = fresh();
    SessionView v = viewOn("m");
    v.match_summary = tag(MatchSummaryKind::k_match, 100);
    observeMatchSummaries(s, v);
    closeMatchSummary(s);
    v.match_summary = tag(MatchSummaryKind::k_match, 100);  // a new object, same summary
    observeMatchSummaries(s, v);
    EXPECT_FALSE(s.open);
}

TEST(MatchSummaryTest, NewerWhileFocusedChangesShownAndKeepsFocus) {
    auto s = fresh();
    SessionView v = viewOn("m");
    v.match_summary = tag(MatchSummaryKind::k_match, 100);
    observeMatchSummaries(s, v);
    toggleMatchSummary(s);
    ASSERT_TRUE(s.focused);
    v.match_summary = tag(MatchSummaryKind::k_match, 200, 1);
    observeMatchSummaries(s, v);
    EXPECT_TRUE(s.open);
    EXPECT_TRUE(s.focused);
    EXPECT_TRUE(sameSummary(s.shown.get(), v.match_summary.get()));
}

MatchSummaryScreenState openFocusedIn(MatchPhase phase) {
    auto s = fresh();
    SessionView v = viewOn("m", phase);
    v.match_summary = tag(MatchSummaryKind::k_match, 100);
    observeMatchSummaries(s, v);
    toggleMatchSummary(s);
    return s;
}

TEST(MatchSummaryTest, WarmupToLiveCloses) {
    auto s = openFocusedIn(MatchPhase::k_warmup);
    observeMatchSummaries(s, viewOn("m", MatchPhase::k_live));
    EXPECT_FALSE(s.open);
    EXPECT_FALSE(s.focused);
    EXPECT_EQ(s.last_phase, MatchPhase::k_live);
}

TEST(MatchSummaryTest, IntermissionToWarmupAndLiveToLiveKeepItOpen) {
    auto s = openFocusedIn(MatchPhase::k_intermission);
    observeMatchSummaries(s, viewOn("m", MatchPhase::k_warmup));
    EXPECT_TRUE(s.open);
    EXPECT_EQ(s.last_phase, MatchPhase::k_warmup);

    auto t = openFocusedIn(MatchPhase::k_live);
    observeMatchSummaries(t, viewOn("m", MatchPhase::k_live));
    EXPECT_TRUE(t.open);
    EXPECT_TRUE(t.focused);
}

TEST(MatchSummaryTest, MapChangeResetsEverything) {
    auto s = openFocusedIn(MatchPhase::k_intermission);
    observeMatchSummaries(s, viewOn("other", MatchPhase::k_intermission));
    EXPECT_FALSE(s.open);
    EXPECT_FALSE(s.focused);
    EXPECT_EQ(s.shown, nullptr);
    EXPECT_EQ(s.latest_match, nullptr);
    EXPECT_EQ(s.latest_map, nullptr);
    EXPECT_FALSE(s.highlight_shown);
    EXPECT_EQ(s.map_name, "other");
}

void expectSkipped(void (*mark)(SessionView&)) {
    auto s = openFocusedIn(MatchPhase::k_warmup);
    auto const before = s;
    SessionView v = viewOn("m", MatchPhase::k_live);    // would close if observed
    v.map_summary = tag(MatchSummaryKind::k_map, 500);  // would replace if observed
    mark(v);
    observeMatchSummaries(s, v);
    EXPECT_TRUE(s.open);
    EXPECT_TRUE(s.focused);
    EXPECT_EQ(s.last_phase, before.last_phase);
    EXPECT_EQ(s.latest_map, before.latest_map);
    EXPECT_EQ(s.shown, before.shown);
}

TEST(MatchSummaryTest, HighlightFrameChangesNothing) {
    expectSkipped([](SessionView& v) { v.highlight.active = true; });
}

TEST(MatchSummaryTest, KillCamFrameChangesNothing) {
    expectSkipped([](SessionView& v) { v.killcam.active = true; });
}

TEST(MatchSummaryTest, LiveSpoolFrameChangesNothing) {
    expectSkipped([](SessionView& v) {
        v.replay_playback.active = true;
        v.replay_playback.live = true;
        v.replay_playback.at_live = false;
    });
}

TEST(MatchSummaryTest, RecordedLivePhaseDuringHighlightDoesNotCloseAfterwards) {
    auto s = openFocusedIn(MatchPhase::k_intermission);
    SessionView h = viewOn("m", MatchPhase::k_live);
    h.highlight.active = true;
    observeMatchSummaries(s, h);
    observeMatchSummaries(s, viewOn("m", MatchPhase::k_intermission));
    EXPECT_TRUE(s.open);
    EXPECT_TRUE(s.focused);
}

TEST(MatchSummaryTest, LivePlaybackAtTheLiveEdgeIsObserved) {
    auto s = fresh();
    SessionView v = viewOn("m");
    v.replay_playback.active = true;
    v.replay_playback.live = true;
    v.replay_playback.at_live = true;
    v.match_summary = tag(MatchSummaryKind::k_match, 100);
    observeMatchSummaries(s, v);
    EXPECT_TRUE(s.open);
    EXPECT_FALSE(s.focused);
}

TEST(MatchSummaryTest, FileReplayViewIsObserved) {
    auto s = fresh();
    SessionView v = viewOn("m");
    v.replay_playback.active = true;
    v.replay_playback.live = false;
    v.match_summary = tag(MatchSummaryKind::k_match, 100);
    observeMatchSummaries(s, v);
    EXPECT_TRUE(s.open);
}

// ---- toggleMatchSummary ----

TEST(MatchSummaryTest, ToggleWalksPassiveFocusedClosedFocused) {
    auto s = fresh();
    SessionView v = viewOn("m");
    v.match_summary = tag(MatchSummaryKind::k_match, 100);
    observeMatchSummaries(s, v);  // open, passive
    auto const shown = s.shown;

    toggleMatchSummary(s);  // passive -> focused
    EXPECT_TRUE(s.open);
    EXPECT_TRUE(s.focused);
    EXPECT_EQ(s.shown, shown);

    toggleMatchSummary(s);  // focused -> closed
    EXPECT_FALSE(s.open);
    EXPECT_FALSE(s.focused);
    EXPECT_EQ(s.shown, shown);

    toggleMatchSummary(s);  // closed -> open and focused
    EXPECT_TRUE(s.open);
    EXPECT_TRUE(s.focused);
    EXPECT_TRUE(sameSummary(s.shown.get(), shown.get()));
}

TEST(MatchSummaryTest, ToggleWithNothingSeenStaysClosed) {
    auto s = fresh();
    toggleMatchSummary(s);
    EXPECT_FALSE(s.open);
    EXPECT_FALSE(s.focused);
}

TEST(MatchSummaryTest, ToggleOpensTheNewerByTickAndMapOnTies) {
    MatchSummaryScreenState s;
    s.latest_match = tag(MatchSummaryKind::k_match, 300);
    s.latest_map = tag(MatchSummaryKind::k_map, 200);
    toggleMatchSummary(s);
    EXPECT_EQ(s.shown, s.latest_match);

    MatchSummaryScreenState t;
    t.latest_match = tag(MatchSummaryKind::k_match, 200);
    t.latest_map = tag(MatchSummaryKind::k_map, 300);
    toggleMatchSummary(t);
    EXPECT_EQ(t.shown, t.latest_map);

    MatchSummaryScreenState u;
    u.latest_match = tag(MatchSummaryKind::k_match, 300);
    u.latest_map = tag(MatchSummaryKind::k_map, 300);
    toggleMatchSummary(u);
    EXPECT_EQ(u.shown, u.latest_map);

    MatchSummaryScreenState w;
    w.latest_match = tag(MatchSummaryKind::k_match, 300);
    toggleMatchSummary(w);
    EXPECT_EQ(w.shown, w.latest_match);
}

// ---- closeMatchSummary ----

TEST(MatchSummaryTest, CloseKeepsEverythingElse) {
    auto s = openFocusedIn(MatchPhase::k_intermission);
    s.highlight_shown = true;
    auto const before = s;
    closeMatchSummary(s);
    EXPECT_FALSE(s.open);
    EXPECT_FALSE(s.focused);
    EXPECT_EQ(s.shown, before.shown);
    EXPECT_EQ(s.latest_match, before.latest_match);
    EXPECT_EQ(s.latest_map, before.latest_map);
    EXPECT_EQ(s.last_phase, before.last_phase);
    EXPECT_EQ(s.map_name, before.map_name);
    EXPECT_TRUE(s.highlight_shown);
}

// ---- matchSummaryDrawn ----

TEST(MatchSummaryTest, DrawnWhenOpenShownAndNoGate) {
    auto const s = openFocusedIn(MatchPhase::k_intermission);
    EXPECT_TRUE(matchSummaryDrawn(s, SummaryDrawGates{}));

    auto closed = s;
    closeMatchSummary(closed);
    EXPECT_FALSE(matchSummaryDrawn(closed, SummaryDrawGates{}));
    auto unshown = s;
    unshown.shown = nullptr;
    EXPECT_FALSE(matchSummaryDrawn(unshown, SummaryDrawGates{}));
}

TEST(MatchSummaryTest, EachGateAloneBlocksDrawing) {
    auto const s = openFocusedIn(MatchPhase::k_intermission);
    for (bool SummaryDrawGates::* gate :
         {&SummaryDrawGates::tab_held, &SummaryDrawGates::settings_open,
          &SummaryDrawGates::loadout_screen_open, &SummaryDrawGates::chat_open,
          &SummaryDrawGates::after_death_view, &SummaryDrawGates::highlight_active}) {
        SummaryDrawGates g;
        g.*gate = true;
        EXPECT_FALSE(matchSummaryDrawn(s, g));
    }
    SummaryDrawGates g;
    g.app_mode = AppMode::k_connecting;
    EXPECT_FALSE(matchSummaryDrawn(s, g));
}

// ---- highlightCameraRequest ----

TEST(MatchSummaryTest, HighlightCameraEntersOnceAndLeavesOnce) {
    MatchSummaryScreenState s;
    SessionView v;
    v.highlight.active = true;
    v.highlight.viewer_id = 7;
    CameraRequest const enter = highlightCameraRequest(s, v);
    EXPECT_EQ(enter.kind, CameraRequest::Kind::k_enter_killcam);
    EXPECT_EQ(enter.killcam_viewer, 7U);
    EXPECT_EQ(highlightCameraRequest(s, v).kind, CameraRequest::Kind::k_none);

    v.highlight.active = false;
    EXPECT_EQ(highlightCameraRequest(s, v).kind, CameraRequest::Kind::k_leave_killcam);
    EXPECT_EQ(highlightCameraRequest(s, v).kind, CameraRequest::Kind::k_none);
}

}  // namespace
}  // namespace unbound::shell
