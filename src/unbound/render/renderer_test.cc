#include "src/unbound/render/renderer.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>

#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/world/game_mode.hpp"
#include "unbound/common/suit/suits.hpp"

namespace unbound {

using namespace mp_units::si::unit_symbols;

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

TEST(ChatLineColorTest, ASpectatorsAllChatLineIsTaggedSpecInYellow) {
    SDL_FColor const c =
        chatLineColor(ChatScope::k_all, /*sender_team=*/k_spectator_team, /*own_team=*/2);
    EXPECT_EQ(c.r, k_chat_spectator_color.r);
    EXPECT_EQ(c.g, k_chat_spectator_color.g);
    EXPECT_EQ(c.b, k_chat_spectator_color.b);
}

TEST(ChatLineColorTest, SpectatorToSpectatorTeamChatIsYellowRegardlessOfViewersTeam) {
    SDL_FColor const c =
        chatLineColor(ChatScope::k_team, k_spectator_team, /*own_team=*/k_spectator_team);
    EXPECT_EQ(c.r, k_chat_spectator_color.r);
    EXPECT_EQ(c.g, k_chat_spectator_color.g);
    EXPECT_EQ(c.b, k_chat_spectator_color.b);
}

TEST(ChatLineColorTest, TeamLineViewedByATeammateUsesThatTeamsPaletteColour) {
    SDL_FColor const c = chatLineColor(ChatScope::k_team, /*sender_team=*/2, /*own_team=*/2);
    std::optional<SDL_FColor> const expected = teamColor(2);
    ASSERT_TRUE(expected.has_value());
    EXPECT_EQ(c.r, expected->r);
    EXPECT_EQ(c.g, expected->g);
    EXPECT_EQ(c.b, expected->b);
}

// The asymmetry this reverses: a spectator (own_team == k_spectator_team) is
// a permitted recipient of every team's chat and reads each line in that
// team's own colour, same as a teammate would -- never a fixed "own team"
// colour, and never a second table beyond teamColor.
TEST(ChatLineColorTest, TeamLineViewedByASpectatorUsesThatTeamsPaletteColourToo) {
    SDL_FColor const c =
        chatLineColor(ChatScope::k_team, /*sender_team=*/1, /*own_team=*/k_spectator_team);
    std::optional<SDL_FColor> const expected = teamColor(1);
    ASSERT_TRUE(expected.has_value());
    EXPECT_EQ(c.r, expected->r);
    EXPECT_EQ(c.g, expected->g);
    EXPECT_EQ(c.b, expected->b);

    SDL_FColor const c2 =
        chatLineColor(ChatScope::k_team, /*sender_team=*/2, /*own_team=*/k_spectator_team);
    std::optional<SDL_FColor> const expected2 = teamColor(2);
    ASSERT_TRUE(expected2.has_value());
    EXPECT_EQ(c2.r, expected2->r);
    EXPECT_EQ(c2.g, expected2->g);
    EXPECT_EQ(c2.b, expected2->b);
    EXPECT_NE(expected->r, expected2->r) << "team 1 and team 2 must read as distinct colours";
}

TEST(ChatLineColorTest, TeamLineFromAnotherTeamFallsBackToNeutralForAPlayer) {
    // Never delivered by the server to an opposing PLAYER in practice (a
    // k_team line never crosses teams for a player) -- the pure function
    // still resolves it rather than being partial.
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

// PLAN-event-feed-polish: k_flag_dropped is a feed line (ui/event_log.hpp), never a centre banner
// -- it joins k_flag_taken/k_flag_returned/k_flag_captured/k_kill/k_player_joined/k_player_left/
// k_team_joined in matchBannerFor's own "Feed lines, not centre banners" group.
TEST(MatchBannerTest, FlagDroppedNeverShowsACentreBanner) {
    MatchEventData event;
    event.kind = MatchEventKind::k_flag_dropped;
    event.subject_agent = 7;
    event.winner_team = 1;
    for (MatchBannerViewer const& viewer : {k_duelist, k_opponent, k_spectator}) {
        EXPECT_EQ(matchBannerFor(event, viewer).kind, MatchBannerKind::k_none);
    }
}

// --- Spawn-zone colours (the map-overview overlay) --------------------------

TEST(SpawnZoneColorTest, ABoundZoneTakesItsOwnTeamsPaletteColour) {
    for (std::uint8_t team = 1; team <= k_max_teams; ++team) {
        SDL_FColor const c = spawnZoneColor(team, /*serves_viewer=*/true);
        SDL_FColor const expected = *teamColor(team);
        EXPECT_EQ(c.r, expected.r) << "team " << int{team};
        EXPECT_EQ(c.g, expected.g) << "team " << int{team};
        EXPECT_EQ(c.b, expected.b) << "team " << int{team};
        EXPECT_EQ(c.a, 1.0f) << "the fill is opaque by intent";
    }
}

TEST(SpawnZoneColorTest, AnUnboundZoneIsNeutralAndNoTeamsColour) {
    // Team 0 serves everyone, so it has no team hue to take: it must not
    // borrow a numbered team's colour and claim that team's ground.
    SDL_FColor const c = spawnZoneColor(/*zone_team=*/0, /*serves_viewer=*/true);
    EXPECT_EQ(c.r, k_spawn_zone_unbound_color.r);
    EXPECT_EQ(c.g, k_spawn_zone_unbound_color.g);
    EXPECT_EQ(c.b, k_spawn_zone_unbound_color.b);
    EXPECT_EQ(c.a, 1.0f);
    for (std::uint8_t team = 1; team <= k_max_teams; ++team) {
        SDL_FColor const other = *teamColor(team);
        EXPECT_FALSE(c.r == other.r && c.g == other.g && c.b == other.b);
    }
}

TEST(SpawnZoneColorTest, AZoneTheViewerCannotUseKeepsItsHueButDims) {
    SDL_FColor const own = spawnZoneColor(/*zone_team=*/1, /*serves_viewer=*/true);
    SDL_FColor const foreign = spawnZoneColor(/*zone_team=*/1, /*serves_viewer=*/false);
    EXPECT_LT(foreign.r, own.r);
    EXPECT_LT(foreign.g, own.g);
    EXPECT_LT(foreign.b, own.b);
    // Same hue, uniformly scaled -- a dimmed red zone is still recognizably
    // team 1's, never a different team's colour.
    EXPECT_NEAR(foreign.r / own.r, k_spawn_zone_foreign_dim, 1e-6);
    EXPECT_NEAR(foreign.g / own.g, k_spawn_zone_foreign_dim, 1e-6);
    EXPECT_NEAR(foreign.b / own.b, k_spawn_zone_foreign_dim, 1e-6);
    EXPECT_EQ(foreign.a, 1.0f);
}

TEST(SpawnZoneColorTest, TheOutlineIsTheFillsOwnColourLiftedTowardWhite) {
    for (std::uint8_t team = 0; team <= k_max_teams; ++team) {
        SDL_FColor const fill = spawnZoneColor(team, /*serves_viewer=*/true);
        SDL_FColor const outline = spawnZoneOutlineColor(team, /*serves_viewer=*/true);
        EXPECT_GE(outline.r, fill.r);
        EXPECT_GE(outline.g, fill.g);
        EXPECT_GE(outline.b, fill.b);
        EXPECT_LE(outline.r, 1.0f);
        EXPECT_LE(outline.g, 1.0f);
        EXPECT_LE(outline.b, 1.0f);
    }
}

TEST(SpawnZoneColorTest, WhichZonesAreYoursFollowsTheServersOwnRule) {
    // The picker highlights exactly what selectSpawn would accept
    // (world/spawn_zone.hpp is the one rule).
    EXPECT_TRUE(zoneTeamServes(/*zone_team=*/0, /*team_id=*/2));
    EXPECT_TRUE(zoneTeamServes(/*zone_team=*/2, /*team_id=*/2));
    EXPECT_FALSE(zoneTeamServes(/*zone_team=*/1, /*team_id=*/2));
}

TEST(MakeBirdsEyeCameraTest, OriginIsShiftedLeftByHalfTheReservedDialogStrip) {
    // The funnel's fixed dialog column (main.cpp) reserves a right-hand strip
    // (ISSUES.md, ship-gating playtest 2026-08-09): the map overview must
    // re-center in what's left, not the full window, so the column never
    // overlaps it.
    GameMap const map = makeSquareTestMap();
    int const window_width = 1600;
    int const window_height = 900;
    BirdsEyeCamera const camera = makeBirdsEyeCamera(map, window_width, window_height);

    double const reserved_px = static_cast<double>(render::k_funnel_dialog_reserved_width_px);
    EXPECT_NEAR(camera.origin_screen_x, (window_width - reserved_px) / 2.0, 1e-6);
    // Only the horizontal axis shifts -- the strip is a right-hand column, not
    // a top/bottom band.
    EXPECT_NEAR(camera.origin_screen_y, window_height / 2.0, 1e-6);
    // The naive (unshifted) center is now right of the map's own origin.
    EXPECT_LT(camera.origin_screen_x, window_width / 2.0);
}

TEST(MakeBirdsEyeCameraTest, ScaleShrinksToFitTheNarrowerUsableWidth) {
    // A tall, narrow window where the WIDTH (not height) is the limiting
    // dimension, so reserving a right-hand strip actually moves the scale.
    GameMap const map = makeSquareTestMap();
    int const window_width = 1200;
    int const window_height = 2000;
    BirdsEyeCamera const shifted = makeBirdsEyeCamera(map, window_width, window_height);

    // Widening the window by exactly the reserved strip cancels the
    // subtraction makeBirdsEyeCamera always applies, leaving the SAME usable
    // width a plain (unreserved) `window_width`-wide window would have gotten
    // -- the baseline the funnel column's fit is shrinking away from.
    double const reserved_px = static_cast<double>(render::k_funnel_dialog_reserved_width_px);
    BirdsEyeCamera const baseline =
        makeBirdsEyeCamera(map, window_width + static_cast<int>(reserved_px), window_height);
    EXPECT_LT(shifted.pixels_per_mm, baseline.pixels_per_mm);
}

// --- applyMapView (2D) / birdsEyeScreenToWorld / birdsEyeOverviewView: north-up -----------------

TEST(ApplyMapViewBirdsEyeTest, IdentityStateReturnsTheFitCameraUnchanged) {
    GameMap const map = makeSquareTestMap();
    BirdsEyeCamera const fit = makeBirdsEyeCamera(map, 1600, 900);
    BirdsEyeCamera const applied = applyMapView(fit, render::MapViewState{});
    EXPECT_DOUBLE_EQ(applied.pixels_per_mm, fit.pixels_per_mm);
    EXPECT_DOUBLE_EQ(applied.origin_screen_x, fit.origin_screen_x);
    EXPECT_DOUBLE_EQ(applied.origin_screen_y, fit.origin_screen_y);
}

TEST(BirdsEyeScreenToWorldTest, WorldOriginMapsToTheCameraOrigin) {
    GameMap const map = makeSquareTestMap();
    BirdsEyeCamera const camera = makeBirdsEyeCamera(map, 1600, 900);
    Vec3d const world = birdsEyeScreenToWorld(camera, static_cast<float>(camera.origin_screen_x),
                                              static_cast<float>(camera.origin_screen_y));
    EXPECT_NEAR(world.x, 0.0, 1e-6);
    EXPECT_NEAR(world.y, 0.0, 1e-6);
}

TEST(BirdsEyeScreenToWorldTest, WorldPlusYMapsToASmallerScreenY) {
    GameMap const map = makeSquareTestMap();
    BirdsEyeCamera const camera = makeBirdsEyeCamera(map, 1600, 900);
    render::OverviewView const view =
        birdsEyeOverviewView(camera, map.width_m * 1000.0, map.depth_m * 1000.0);
    render::OverviewScreenPoint const origin = render::overviewToScreen(view, 0.0, 0.0);
    render::OverviewScreenPoint const north = render::overviewToScreen(view, 0.0, 100000.0);
    EXPECT_LT(north.y, origin.y);
}

TEST(BirdsEyeOverviewViewTest, RectEqualsTheMapExtentsScreenBox) {
    GameMap const map = makeSquareTestMap();
    BirdsEyeCamera const camera = makeBirdsEyeCamera(map, 1600, 900);
    double const map_width_mm = map.width_m * 1000.0;
    double const map_depth_mm = map.depth_m * 1000.0;
    render::OverviewView const view = birdsEyeOverviewView(camera, map_width_mm, map_depth_mm);
    EXPECT_NEAR(view.width, map_width_mm * camera.pixels_per_mm, 1e-6);
    EXPECT_NEAR(view.height, map_depth_mm * camera.pixels_per_mm, 1e-6);
    EXPECT_NEAR(view.left + view.width / 2.0, camera.origin_screen_x, 1e-3);
    EXPECT_NEAR(view.top + view.height / 2.0, camera.origin_screen_y, 1e-3);
}

class BirdsEyeRoundTripTest : public ::testing::TestWithParam<std::pair<double, double>> {};

TEST_P(BirdsEyeRoundTripTest, ScreenToWorldInvertsOverviewToScreenAtZoomOneAndPanned) {
    auto const [zoom, unused] = GetParam();
    (void)unused;
    GameMap const map = makeSquareTestMap();
    BirdsEyeCamera const fit = makeBirdsEyeCamera(map, 1600, 900);
    render::MapViewState view_state;
    view_state.zoom = zoom;
    if (zoom > 1.0) {
        view_state.center_x_mm = 50000.0;
        view_state.center_y_mm = -30000.0;
    }
    BirdsEyeCamera const camera = applyMapView(fit, view_state);
    render::OverviewView const view =
        birdsEyeOverviewView(camera, map.width_m * 1000.0, map.depth_m * 1000.0);

    for (double const x : {-390000.0, 0.0, 390000.0}) {
        for (double const y : {-390000.0, 0.0, 390000.0}) {
            render::OverviewScreenPoint const p = render::overviewToScreen(view, x, y);
            Vec3d const back = birdsEyeScreenToWorld(camera, p.x, p.y);
            EXPECT_NEAR(back.x, x, 1.0) << "zoom=" << zoom << " x=" << x << " y=" << y;
            EXPECT_NEAR(back.y, y, 1.0) << "zoom=" << zoom << " x=" << x << " y=" << y;
        }
    }
}

INSTANTIATE_TEST_SUITE_P(ZoomOneAndZoomThreePanned, BirdsEyeRoundTripTest,
                         ::testing::Values(std::pair{1.0, 0.0}, std::pair{3.0, 0.0}));

// --- weaponAimDirFromWorldPoint ---------------------------------------------

TEST(WeaponAimDirFromWorldPointTest, PointsFromTheCapsuleCenterTowardTheAimPoint) {
    PlayerState state;
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.suit_type = suit::SuitType::k_light;
    Slice const slice{Vec3d{0, 0, 0}, Vec3d{0, 1, 0}};
    double const half_height_mm =
        suit::describe(suit::SuitType::k_light).height.numerical_value_in(mm) / 2.0;
    Vec3d const aim{1000.0, 0.0, half_height_mm};  // level with the capsule center, straight +x

    Vec3<double> const dir = weaponAimDirFromWorldPoint(state, slice, aim);

    EXPECT_NEAR(dir.x, 1.0, 1e-9);
    EXPECT_NEAR(dir.y, 0.0, 1e-9);
    EXPECT_NEAR(dir.z, 0.0, 1e-9);
}

TEST(WeaponAimDirFromWorldPointTest, DirectionIsNormalizedForAnyDistance) {
    PlayerState state;
    state.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    state.suit_type = suit::SuitType::k_light;
    Slice const slice{Vec3d{0, 0, 0}, Vec3d{0, 1, 0}};
    double const half_height_mm =
        suit::describe(suit::SuitType::k_light).height.numerical_value_in(mm) / 2.0;
    Vec3d const aim{3000.0, 4000.0, half_height_mm};  // a 3-4-5 triangle in the horizontal plane

    Vec3<double> const dir = weaponAimDirFromWorldPoint(state, slice, aim);

    EXPECT_NEAR(dir.x, 0.6, 1e-9);
    EXPECT_NEAR(dir.y, 0.8, 1e-9);
    EXPECT_NEAR(dir.z, 0.0, 1e-9);
}

TEST(WeaponAimDirFromWorldPointTest, FallsBackToSliceDirectionWhenAimPointIsTheCapsuleCenter) {
    PlayerState state;
    state.body.position = Vec3Point<ExactLength>{5000 * mm, -2000 * mm, 0 * mm};
    state.suit_type = suit::SuitType::k_heavy;
    Slice const slice{Vec3d{0, 0, 0}, Vec3d{0.6, 0.8, 0.0}};
    double const half_height_mm =
        suit::describe(suit::SuitType::k_heavy).height.numerical_value_in(mm) / 2.0;
    Vec3d const capsule_center{5000.0, -2000.0, half_height_mm};

    Vec3<double> const dir = weaponAimDirFromWorldPoint(state, slice, capsule_center);

    EXPECT_NEAR(dir.x, slice.direction.x, 1e-9);
    EXPECT_NEAR(dir.y, slice.direction.y, 1e-9);
    EXPECT_NEAR(dir.z, slice.direction.z, 1e-9);
}

// The capsule center is the position lifted by HALF THE SUIT'S OWN height, so a taller suit's
// center sits higher above the same stored position -- an aim point level with a light suit's
// center reads as level, but as slightly downward for a heavy suit at the same position.
TEST(WeaponAimDirFromWorldPointTest, SuitHeightSetsHowFarTheCapsuleCenterSitsAboveThePosition) {
    Vec3Point<ExactLength> const position{0 * mm, 0 * mm, 0 * mm};
    Slice const slice{Vec3d{0, 0, 0}, Vec3d{0, 1, 0}};
    double const light_half_mm =
        suit::describe(suit::SuitType::k_light).height.numerical_value_in(mm) / 2.0;
    Vec3d const aim{1000.0, 0.0, light_half_mm};  // level with the LIGHT suit's capsule center only

    PlayerState light_state;
    light_state.body.position = position;
    light_state.suit_type = suit::SuitType::k_light;
    Vec3<double> const light_dir = weaponAimDirFromWorldPoint(light_state, slice, aim);
    EXPECT_NEAR(light_dir.z, 0.0, 1e-9);

    PlayerState heavy_state;
    heavy_state.body.position = position;
    heavy_state.suit_type = suit::SuitType::k_heavy;
    Vec3<double> const heavy_dir = weaponAimDirFromWorldPoint(heavy_state, slice, aim);
    EXPECT_LT(heavy_dir.z, 0.0) << "the heavy suit's taller capsule center should aim below level "
                                   "at the light suit's own level aim point";
}

// sliceProjectileDrawRadiusMm (PLAN-tutorial-course-zones): max(radius, floor_px / scale).
TEST(SliceProjectileDrawRadiusTest, ARadiusAboveTheFloorIsReturnedUnchanged) {
    double const pixels_per_mm = 0.05;
    double const floor_mm = k_min_slice_projectile_radius_px / pixels_per_mm;
    EXPECT_DOUBLE_EQ(sliceProjectileDrawRadiusMm(floor_mm * 3.0, pixels_per_mm), floor_mm * 3.0);
}

TEST(SliceProjectileDrawRadiusTest, ARadiusBelowTheFloorIsRaisedToTheFloorForThatScale) {
    for (double const pixels_per_mm : {0.01, 0.05, 0.4}) {
        double const floor_mm = k_min_slice_projectile_radius_px / pixels_per_mm;
        EXPECT_DOUBLE_EQ(sliceProjectileDrawRadiusMm(floor_mm / 4.0, pixels_per_mm), floor_mm);
        EXPECT_DOUBLE_EQ(sliceProjectileDrawRadiusMm(0.0, pixels_per_mm), floor_mm);
    }
}

TEST(SliceProjectileDrawRadiusTest, ARadiusExactlyAtTheFloorIsTheFloor) {
    double const pixels_per_mm = 0.25;
    double const floor_mm = k_min_slice_projectile_radius_px / pixels_per_mm;
    EXPECT_DOUBLE_EQ(sliceProjectileDrawRadiusMm(floor_mm, pixels_per_mm), floor_mm);
}

}  // namespace unbound
