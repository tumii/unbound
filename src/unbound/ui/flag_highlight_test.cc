/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/flag_highlight.hpp"

#include <gtest/gtest.h>

#include <vector>

#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/state/flag.hpp"

// flagHighlights' own Doxygen: the three rules (capture an off-stand enemy flag, return an
// off-stand own flag, capture-at-stand while already carrying), the teamless/spectator fallback
// to rule (a) only, and the documented output order.
namespace unbound::ui {
namespace {

constexpr std::uint64_t k_viewer = 7;
constexpr std::uint64_t k_other = 9;
constexpr std::uint8_t k_viewer_team = 1;

std::vector<FlagState> makeFlags() {
    FlagState team1;
    team1.spawn.team_id = 1;
    team1.live.phase = FlagPhase::k_home;
    FlagState team2;
    team2.spawn.team_id = 2;
    team2.live.phase = FlagPhase::k_home;
    return {team1, team2};
}

TEST(FlagHighlightsTest, BothFlagsHomeYieldsNoMarkers) {
    std::vector<FlagState> const flags = makeFlags();
    EXPECT_TRUE(flagHighlights(flags, k_viewer, k_viewer_team).empty());
}

TEST(FlagHighlightsTest, EnemyFlagOffStandGetsACaptureMarkerOnTheFlagItself) {
    std::vector<FlagState> flags = makeFlags();
    flags[1].live.phase = FlagPhase::k_dropped;

    std::vector<FlagHighlight> const highlights = flagHighlights(flags, k_viewer, k_viewer_team);
    ASSERT_EQ(highlights.size(), 1u);
    EXPECT_EQ(highlights[0].flag_index, 1u);
    EXPECT_FALSE(highlights[0].at_stand);
    EXPECT_EQ(highlights[0].word, FlagHighlightWord::k_capture);
}

TEST(FlagHighlightsTest, OwnFlagOffStandGetsAReturnMarkerOnTheFlagItself) {
    std::vector<FlagState> flags = makeFlags();
    flags[0].live.phase = FlagPhase::k_dropped;

    std::vector<FlagHighlight> const highlights = flagHighlights(flags, k_viewer, k_viewer_team);
    ASSERT_EQ(highlights.size(), 1u);
    EXPECT_EQ(highlights[0].flag_index, 0u);
    EXPECT_FALSE(highlights[0].at_stand);
    EXPECT_EQ(highlights[0].word, FlagHighlightWord::k_return);
}

// Rule (c): while the viewer carries the enemy flag, the viewer's own (still home) stand gets a
// capture marker instead -- the enemy flag itself is excluded from rule (a) because the viewer
// is the one holding it.
TEST(FlagHighlightsTest, CarryingTheEnemyFlagMarksOwnHomeStandForCaptureInstead) {
    std::vector<FlagState> flags = makeFlags();
    flags[1].live.phase = FlagPhase::k_carried;
    flags[1].live.holder = k_viewer;

    std::vector<FlagHighlight> const highlights = flagHighlights(flags, k_viewer, k_viewer_team);
    ASSERT_EQ(highlights.size(), 1u);
    EXPECT_EQ(highlights[0].flag_index, 0u);
    EXPECT_TRUE(highlights[0].at_stand);
    EXPECT_EQ(highlights[0].word, FlagHighlightWord::k_capture);
}

TEST(FlagHighlightsTest, EnemyFlagCarriedBySomeoneElseStillGetsACaptureMarker) {
    std::vector<FlagState> flags = makeFlags();
    flags[1].live.phase = FlagPhase::k_carried;
    flags[1].live.holder = k_other;

    std::vector<FlagHighlight> const highlights = flagHighlights(flags, k_viewer, k_viewer_team);
    ASSERT_EQ(highlights.size(), 1u);
    EXPECT_EQ(highlights[0].flag_index, 1u);
    EXPECT_FALSE(highlights[0].at_stand);
    EXPECT_EQ(highlights[0].word, FlagHighlightWord::k_capture);
}

// While carrying the enemy flag AND the viewer's own flag is also off-stand, only the own-flag
// return marker shows -- no stand marker, because rule (c) requires the own flag to BE k_home.
TEST(FlagHighlightsTest, CarryingTheEnemyFlagWhileOwnFlagIsAlsoOffStandSkipsTheStandMarker) {
    std::vector<FlagState> flags = makeFlags();
    flags[0].live.phase = FlagPhase::k_dropped;
    flags[1].live.phase = FlagPhase::k_carried;
    flags[1].live.holder = k_viewer;

    std::vector<FlagHighlight> const highlights = flagHighlights(flags, k_viewer, k_viewer_team);
    ASSERT_EQ(highlights.size(), 1u);
    EXPECT_EQ(highlights[0].flag_index, 0u);
    EXPECT_FALSE(highlights[0].at_stand);
    EXPECT_EQ(highlights[0].word, FlagHighlightWord::k_return);
}

TEST(FlagHighlightsTest, TeamlessViewerGetsACaptureMarkerForEveryOffStandFlagInIndexOrder) {
    std::vector<FlagState> flags = makeFlags();
    flags[0].live.phase = FlagPhase::k_dropped;
    flags[1].live.phase = FlagPhase::k_dropped;

    std::vector<FlagHighlight> const highlights = flagHighlights(flags, k_viewer, 0);
    ASSERT_EQ(highlights.size(), 2u);
    EXPECT_EQ(highlights[0].flag_index, 0u);
    EXPECT_EQ(highlights[0].word, FlagHighlightWord::k_capture);
    EXPECT_EQ(highlights[1].flag_index, 1u);
    EXPECT_EQ(highlights[1].word, FlagHighlightWord::k_capture);
}

TEST(FlagHighlightsTest, SpectatorSentinelViewerBehavesLikeATeamlessViewer) {
    std::vector<FlagState> flags = makeFlags();
    flags[0].live.phase = FlagPhase::k_dropped;
    flags[1].live.phase = FlagPhase::k_dropped;

    std::vector<FlagHighlight> const spectator = flagHighlights(flags, k_viewer, k_spectator_team);
    std::vector<FlagHighlight> const teamless = flagHighlights(flags, k_viewer, 0);
    ASSERT_EQ(spectator.size(), teamless.size());
    for (std::size_t i = 0; i < spectator.size(); ++i) {
        EXPECT_EQ(spectator[i].flag_index, teamless[i].flag_index) << i;
        EXPECT_EQ(spectator[i].at_stand, teamless[i].at_stand) << i;
        EXPECT_EQ(spectator[i].word, teamless[i].word) << i;
    }
}

}  // namespace
}  // namespace unbound::ui
