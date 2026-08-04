#include "src/fpsz/render/renderer.hpp"

#include <gtest/gtest.h>

#include <cmath>

#include "src/fpsz/render/visuals.hpp"
#include "src/fpsz/world/game_mode.hpp"

namespace fpsz {
namespace {

GameMap makeSquareTestMap() {
    GameMap map;
    map.width_m = 800.0;
    map.depth_m = 800.0;
    map.cell_size_m = 4.0;
    return map;  // SliceVisibleRange only reads width_m/depth_m, no grid needed
}

}  // namespace

TEST(SliceVisibleRangeTest, AxisAlignedThroughCenterMatchesHalfWidth) {
    GameMap const map = makeSquareTestMap();
    Slice const slice{Vec3d{0, 0, 0}, Vec3d{1, 0, 0}};

    double s_min = 0.0, s_max = 0.0;
    sliceVisibleRange(slice, map, &s_min, &s_max);

    EXPECT_NEAR(s_min, -400000.0, 1e-6);
    EXPECT_NEAR(s_max, 400000.0, 1e-6);
}

TEST(SliceVisibleRangeTest, DiagonalThroughCenterExitsAtCorner) {
    GameMap const map = makeSquareTestMap();
    double const inv_sqrt2 = 1.0 / std::sqrt(2.0);
    Slice const slice{Vec3d{0, 0, 0}, Vec3d{inv_sqrt2, inv_sqrt2, 0}};

    double s_min = 0.0, s_max = 0.0;
    sliceVisibleRange(slice, map, &s_min, &s_max);

    // A 45-degree line through the center of a square exits exactly at
    // the corner: distance = half_width * sqrt(2).
    double const expected = 400000.0 * std::sqrt(2.0);
    EXPECT_NEAR(s_max, expected, 1e-3);
    EXPECT_NEAR(s_min, -expected, 1e-3);
}

TEST(SliceVisibleRangeTest, OffCenterOriginGivesAsymmetricRange) {
    GameMap const map = makeSquareTestMap();
    // Origin 300m right of center, heading further right (+x): the line
    // hits the right edge almost immediately, but extends a long way
    // back through the left edge.
    Slice const slice{Vec3d{300000, 0, 0}, Vec3d{1, 0, 0}};

    double s_min = 0.0, s_max = 0.0;
    sliceVisibleRange(slice, map, &s_min, &s_max);

    EXPECT_NEAR(s_max, 100000.0, 1e-6);   // 400000 - 300000
    EXPECT_NEAR(s_min, -700000.0, 1e-6);  // -400000 - 300000
}

TEST(SliceVisibleRangeTest, DirectionWithZeroComponentIgnoresThatAxis) {
    GameMap const map = makeSquareTestMap();
    // Pure +y direction: x never changes, so only the depth (y) bound
    // should constrain the range, regardless of where the origin sits
    // in x (as long as it's within the map).
    Slice const slice{Vec3d{123456, 0, 0}, Vec3d{0, 1, 0}};

    double s_min = 0.0, s_max = 0.0;
    sliceVisibleRange(slice, map, &s_min, &s_max);

    EXPECT_NEAR(s_min, -400000.0, 1e-6);
    EXPECT_NEAR(s_max, 400000.0, 1e-6);
}

TEST(SliceCoordinateTest, MatchesProjectionOntoDirection) {
    Slice const slice{Vec3d{1000, 2000, 0}, Vec3d{0, 1, 0}};
    EXPECT_NEAR(sliceCoordinate(slice, 1000, 2000), 0.0, 1e-9);
    EXPECT_NEAR(sliceCoordinate(slice, 1000, 5000), 3000.0, 1e-9);
    // x-displacement is perpendicular to the slice direction, so it
    // shouldn't contribute to the slice coordinate at all.
    EXPECT_NEAR(sliceCoordinate(slice, 9999, 2000), 0.0, 1e-9);
}

TEST(ChatLineColorTest, AllChatIsAlwaysNeutralWhite) {
    SDL_FColor const c = chatLineColor(ChatScope::k_all, /*sender_team=*/1, /*own_team=*/2);
    EXPECT_EQ(c.r, k_chat_all_color.r);
    EXPECT_EQ(c.g, k_chat_all_color.g);
    EXPECT_EQ(c.b, k_chat_all_color.b);
}

TEST(ChatLineColorTest, SpectatorSenderIsYellowRegardlessOfViewersTeam) {
    SDL_FColor const c =
        chatLineColor(ChatScope::k_team, k_spectator_team, /*own_team=*/k_spectator_team);
    EXPECT_EQ(c.r, k_chat_spectator_color.r);
    EXPECT_EQ(c.g, k_chat_spectator_color.g);
    EXPECT_EQ(c.b, k_chat_spectator_color.b);
}

TEST(ChatLineColorTest, OwnTeamLineIsBrightGreen) {
    SDL_FColor const c = chatLineColor(ChatScope::k_team, /*sender_team=*/2, /*own_team=*/2);
    EXPECT_EQ(c.r, k_chat_own_team_color.r);
    EXPECT_EQ(c.g, k_chat_own_team_color.g);
    EXPECT_EQ(c.b, k_chat_own_team_color.b);
}

TEST(ChatLineColorTest, TeamLineFromAnotherTeamFallsBackToNeutral) {
    // Never delivered by the server in practice (a k_team line never leaves
    // the sender's team) -- the pure function still resolves it rather than
    // being partial.
    SDL_FColor const c = chatLineColor(ChatScope::k_team, /*sender_team=*/1, /*own_team=*/2);
    EXPECT_EQ(c.r, k_chat_all_color.r);
    EXPECT_EQ(c.g, k_chat_all_color.g);
    EXPECT_EQ(c.b, k_chat_all_color.b);
}

// --- Match banners --------------------------------------------------------
// Duelist 7 on team 1; its opponent is 8 on team 2.
constexpr MatchBannerViewer k_duelist{7, 1};
constexpr MatchBannerViewer k_opponent{8, 2};
constexpr MatchBannerViewer k_spectator{9, k_spectator_team};

TEST(MatchBannerTest, RoundStartNamesTheRoundForEveryone) {
    MatchEventData event;
    event.kind = MatchEventKind::k_round_start;
    event.round_index = 4;
    for (MatchBannerViewer const& viewer : {k_duelist, k_opponent, k_spectator}) {
        MatchBanner const banner = matchBannerFor(event, viewer);
        EXPECT_EQ(banner.kind, MatchBannerKind::k_round_start);
        EXPECT_TRUE(banner.shows_round);
    }
}

TEST(MatchBannerTest, ARoundEndReadsOppositeToTheTwoDuelists) {
    MatchEventData event;
    event.kind = MatchEventKind::k_round_end;
    event.subject_agent = 7;
    event.winner_team = 1;
    EXPECT_EQ(matchBannerFor(event, k_duelist).kind, MatchBannerKind::k_round_won);
    EXPECT_EQ(matchBannerFor(event, k_opponent).kind, MatchBannerKind::k_round_lost);
    EXPECT_EQ(matchBannerFor(event, k_spectator).kind, MatchBannerKind::k_round_over)
        << "a spectator has no side to win or lose on";
}

TEST(MatchBannerTest, ATimedOutRoundIsADrawForEverybody) {
    MatchEventData event;
    event.kind = MatchEventKind::k_round_end;
    event.subject_agent = 0;  // nobody survived it
    event.winner_team = 0;
    for (MatchBannerViewer const& viewer : {k_duelist, k_opponent, k_spectator}) {
        EXPECT_EQ(matchBannerFor(event, viewer).kind, MatchBannerKind::k_round_draw);
    }
}

TEST(MatchBannerTest, MatchEndFollowsTheWinningTeam) {
    MatchEventData event;
    event.kind = MatchEventKind::k_match_end;
    event.subject_agent = 8;
    event.winner_team = 2;
    EXPECT_EQ(matchBannerFor(event, k_opponent).kind, MatchBannerKind::k_match_won);
    EXPECT_EQ(matchBannerFor(event, k_duelist).kind, MatchBannerKind::k_match_lost);
    EXPECT_EQ(matchBannerFor(event, k_spectator).kind, MatchBannerKind::k_match_over);
}

TEST(MatchBannerTest, APromotionConcernsNobodyButThePromotedPlayer) {
    MatchEventData event;
    event.kind = MatchEventKind::k_up_next;
    event.subject_agent = 9;
    event.winner_team = 2;
    EXPECT_EQ(matchBannerFor(event, k_spectator).kind, MatchBannerKind::k_up_next);
    EXPECT_EQ(matchBannerFor(event, k_duelist).kind, MatchBannerKind::k_none);
}

TEST(MatchBannerTest, AnEliminationReadsFromBothEnds) {
    MatchEventData event;
    event.kind = MatchEventKind::k_elimination;
    event.subject_agent = 7;
    event.other_agent = 8;  // the killer
    EXPECT_EQ(matchBannerFor(event, k_duelist).kind, MatchBannerKind::k_eliminated);
    EXPECT_EQ(matchBannerFor(event, k_opponent).kind, MatchBannerKind::k_opponent_down);
    EXPECT_EQ(matchBannerFor(event, k_spectator).kind, MatchBannerKind::k_none);
}

TEST(MatchBannerTest, ASuicideOnlyShowsTheVictimsSide) {
    MatchEventData event;
    event.kind = MatchEventKind::k_elimination;
    event.subject_agent = 7;
    event.other_agent = 7;  // killer == victim
    EXPECT_EQ(matchBannerFor(event, k_duelist).kind, MatchBannerKind::k_eliminated)
        << "a suicide must never also read as your own opponent going down";
}

}  // namespace fpsz
