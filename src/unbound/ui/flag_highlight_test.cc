/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/flag_highlight.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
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

// Rule (n): the neutral (team 0) flag, for each viewer class the Doxygen names.
constexpr std::uint8_t k_viewer_classes[] = {0, 1, k_spectator_team};

FlagState neutralFlag(FlagPhase phase) {
    FlagState flag;
    flag.spawn.team_id = 0;
    flag.live.phase = phase;
    return flag;
}

void expectSingleCaptureOnFlag(std::vector<FlagHighlight> const& highlights, std::size_t index) {
    ASSERT_EQ(highlights.size(), 1u);
    EXPECT_EQ(highlights[0].flag_index, index);
    EXPECT_FALSE(highlights[0].at_stand);
    EXPECT_EQ(highlights[0].word, FlagHighlightWord::k_capture);
}

TEST(FlagHighlightsTest, NeutralFlagHomeDroppedOrFlyingGetsACaptureMarkerForEveryViewer) {
    for (FlagPhase const phase : {FlagPhase::k_home, FlagPhase::k_dropped, FlagPhase::k_flying}) {
        for (std::uint8_t const team : k_viewer_classes) {
            SCOPED_TRACE(::testing::Message() << "phase " << static_cast<int>(phase) << " team "
                                              << static_cast<int>(team));
            expectSingleCaptureOnFlag(flagHighlights({neutralFlag(phase)}, k_viewer, team), 0);
        }
    }
}

TEST(FlagHighlightsTest, NeutralFlagCarriedBySomeoneElseGetsACaptureMarkerForEveryViewer) {
    FlagState flag = neutralFlag(FlagPhase::k_carried);
    flag.live.holder = k_other;
    for (std::uint8_t const team : k_viewer_classes) {
        SCOPED_TRACE(static_cast<int>(team));
        expectSingleCaptureOnFlag(flagHighlights({flag}, k_viewer, team), 0);
    }
}

TEST(FlagHighlightsTest, NeutralFlagCarriedByTheViewerGetsNoMarker) {
    FlagState flag = neutralFlag(FlagPhase::k_carried);
    flag.live.holder = k_viewer;
    EXPECT_TRUE(flagHighlights({flag}, k_viewer, 0).empty());
    EXPECT_TRUE(flagHighlights({flag}, k_viewer, 1).empty());
}

// A bodiless spectator is passed as agent 0, which is also the listen host: the host carrying the
// neutral flag must still be marked for the spectator.
TEST(FlagHighlightsTest, SpectatorSharingTheCarriersIdStillSeesTheNeutralFlagMarker) {
    FlagState flag = neutralFlag(FlagPhase::k_carried);
    flag.live.holder = 0;
    expectSingleCaptureOnFlag(flagHighlights({flag}, 0, k_spectator_team), 0);
}

TEST(FlagHighlightsTest, AllFlagsHomeMarksOnlyTheNeutralFlagForANumberedViewer) {
    std::vector<FlagState> flags = makeFlags();
    flags.push_back(neutralFlag(FlagPhase::k_home));
    expectSingleCaptureOnFlag(flagHighlights(flags, k_viewer, k_viewer_team), 2);
}

TEST(FlagHighlightsTest, CarryingTheEnemyFlagKeepsTheNeutralMarkerInIndexOrderBeforeTheStand) {
    std::vector<FlagState> flags = makeFlags();
    flags.push_back(neutralFlag(FlagPhase::k_home));
    flags[1].live.phase = FlagPhase::k_carried;
    flags[1].live.holder = k_viewer;

    std::vector<FlagHighlight> const highlights = flagHighlights(flags, k_viewer, k_viewer_team);
    ASSERT_EQ(highlights.size(), 2u);
    EXPECT_EQ(highlights[0].flag_index, 2u);
    EXPECT_FALSE(highlights[0].at_stand);
    EXPECT_EQ(highlights[0].word, FlagHighlightWord::k_capture);
    EXPECT_EQ(highlights[1].flag_index, 0u);
    EXPECT_TRUE(highlights[1].at_stand);
    EXPECT_EQ(highlights[1].word, FlagHighlightWord::k_capture);
}

TEST(FlagHighlightsTest, TwoNeutralFlagsAtHomeAreMarkedInIndexOrder) {
    std::vector<FlagState> const flags = {neutralFlag(FlagPhase::k_home),
                                          neutralFlag(FlagPhase::k_home)};
    std::vector<FlagHighlight> const highlights = flagHighlights(flags, k_viewer, k_viewer_team);
    ASSERT_EQ(highlights.size(), 2u);
    EXPECT_EQ(highlights[0].flag_index, 0u);
    EXPECT_EQ(highlights[1].flag_index, 1u);
    EXPECT_EQ(highlights[0].word, FlagHighlightWord::k_capture);
    EXPECT_EQ(highlights[1].word, FlagHighlightWord::k_capture);
}

// Rule (z): a zone flag its team owns is the viewer's own flag without a stand marker; every other
// zone flag follows rule (n).
constexpr FlagPhase k_all_phases[] = {FlagPhase::k_home, FlagPhase::k_dropped, FlagPhase::k_flying,
                                      FlagPhase::k_carried};

FlagState zoneFlag(std::uint8_t owner, FlagPhase phase, std::uint64_t holder = k_other) {
    FlagState flag = neutralFlag(phase);
    flag.spawn.zone_index = 0;
    flag.live.owner_team = owner;
    flag.live.holder = holder;
    return flag;
}

TEST(FlagHighlightsTest, TheOwnersZoneFlagHasNoMarkerAtHomeAndAReturnMarkerWhileAway) {
    EXPECT_TRUE(
        flagHighlights({zoneFlag(k_viewer_team, FlagPhase::k_home)}, k_viewer, k_viewer_team)
            .empty());
    for (FlagPhase const phase :
         {FlagPhase::k_dropped, FlagPhase::k_flying, FlagPhase::k_carried}) {
        for (std::uint64_t const holder : {k_other, k_viewer}) {
            SCOPED_TRACE(::testing::Message()
                         << "phase " << static_cast<int>(phase) << " holder " << holder);
            std::vector<FlagHighlight> const highlights =
                flagHighlights({zoneFlag(k_viewer_team, phase, holder)}, k_viewer, k_viewer_team);
            ASSERT_EQ(highlights.size(), 1u);
            EXPECT_EQ(highlights[0].flag_index, 0u);
            EXPECT_FALSE(highlights[0].at_stand);
            EXPECT_EQ(highlights[0].word, FlagHighlightWord::k_return);
        }
    }
}

TEST(FlagHighlightsTest, ANeutralOrEnemyZoneFlagGetsACaptureMarkerInEveryPhase) {
    for (std::uint8_t const owner : {std::uint8_t{0}, std::uint8_t{2}}) {
        for (FlagPhase const phase : k_all_phases) {
            SCOPED_TRACE(::testing::Message()
                         << "owner " << int{owner} << " phase " << static_cast<int>(phase));
            expectSingleCaptureOnFlag(
                flagHighlights({zoneFlag(owner, phase)}, k_viewer, k_viewer_team), 0);
        }
    }
}

TEST(FlagHighlightsTest, ATeamlessOrSpectatingViewerGetsACaptureMarkerForEveryZoneFlag) {
    for (std::uint8_t const viewer_team : {std::uint8_t{0}, k_spectator_team}) {
        for (std::uint8_t const owner : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}}) {
            for (FlagPhase const phase : k_all_phases) {
                SCOPED_TRACE(::testing::Message()
                             << "viewer team " << int{viewer_team} << " owner " << int{owner}
                             << " phase " << static_cast<int>(phase));
                expectSingleCaptureOnFlag(
                    flagHighlights({zoneFlag(owner, phase)}, k_viewer, viewer_team), 0);
            }
        }
    }
}

TEST(FlagHighlightsTest, ItsCarrierGetsNoMarkerForANeutralOrEnemyZoneFlag) {
    for (std::uint8_t const owner : {std::uint8_t{0}, std::uint8_t{2}}) {
        std::vector<FlagState> const flags = {zoneFlag(owner, FlagPhase::k_carried, k_viewer)};
        for (std::uint8_t const team : {std::uint8_t{0}, k_viewer_team}) {
            EXPECT_TRUE(flagHighlights(flags, k_viewer, team).empty())
                << "owner " << int{owner} << " viewer team " << int{team};
        }
        SCOPED_TRACE(int{owner});
        expectSingleCaptureOnFlag(flagHighlights(flags, k_viewer, k_spectator_team), 0);
    }
}

// Rule (c) with a zone flag in hand marks the team flag's stand; an owned zone flag at home is no
// stand to capture at.
TEST(FlagHighlightsTest, CarryingAZoneFlagMarksTheOwnTeamFlagsStandButNoZoneFlagsStand) {
    for (std::uint8_t const owner : {std::uint8_t{0}, std::uint8_t{2}}) {
        SCOPED_TRACE(int{owner});
        std::vector<FlagState> flags = makeFlags();
        flags.push_back(zoneFlag(k_viewer_team, FlagPhase::k_home));
        flags.push_back(zoneFlag(owner, FlagPhase::k_carried, k_viewer));
        std::vector<FlagHighlight> const highlights =
            flagHighlights(flags, k_viewer, k_viewer_team);
        ASSERT_EQ(highlights.size(), 1u);
        EXPECT_EQ(highlights[0].flag_index, 0u);
        EXPECT_TRUE(highlights[0].at_stand);
        EXPECT_EQ(highlights[0].word, FlagHighlightWord::k_capture);
    }
}

TEST(FlagHighlightsTest, ZoneFlagMarkersKeepTheIndexOrderAmongTheOtherFlags) {
    std::vector<FlagState> flags = {zoneFlag(k_viewer_team, FlagPhase::k_dropped)};
    for (FlagState const& f : makeFlags()) flags.push_back(f);
    flags[2].live.phase = FlagPhase::k_dropped;
    flags.push_back(zoneFlag(2, FlagPhase::k_home));

    std::vector<FlagHighlight> const highlights = flagHighlights(flags, k_viewer, k_viewer_team);
    ASSERT_EQ(highlights.size(), 3u);
    EXPECT_EQ(highlights[0].flag_index, 0u);
    EXPECT_EQ(highlights[0].word, FlagHighlightWord::k_return);
    EXPECT_EQ(highlights[1].flag_index, 2u);
    EXPECT_EQ(highlights[1].word, FlagHighlightWord::k_capture);
    EXPECT_EQ(highlights[2].flag_index, 3u);
    EXPECT_EQ(highlights[2].word, FlagHighlightWord::k_capture);
}

}  // namespace
}  // namespace unbound::ui
