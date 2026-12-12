/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/renderer.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>

#include "src/unbound/render/map_view.hpp"
#include "src/unbound/render/rubber_patch_visual.hpp"
#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/world/structure_footprint.hpp"
#include "src/unbound/world/structure_section.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/kinematics/rubber_patch.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/structure/structure_primitive.hpp"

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

constexpr SDL_FColor k_team1_effect{0.2f, 0.7f, 0.6f, 1.0f};
constexpr SDL_FColor k_team2_effect{0.9f, 0.75f, 0.3f, 1.0f};

// The exact arc extent bounds a dense sampling of the curve and is reached by it to within the
// sampling's own chord error, for sweeps of either sign, wrapping past 2 pi, and negative starts.
TEST(ArcSliceExtentTest, MatchesADenseSamplingOfTheCurve) {
    for (double const radius : {3'000.0, 750.0}) {
        for (double const start : {-1.5707963267948966, 0.0, 0.3, 2.9, -4.0, 6.1}) {
            for (double const sweep : {3.141592653589793, 0.4, -1.2, 1.5707963267948966, 6.5}) {
                ArcSliceExtent const e = arcSliceExtent(radius, start, sweep);
                double x_min = 1e18, x_max = -1e18, z_min = 1e18, z_max = -1e18;
                constexpr int k_samples = 20'000;
                for (int i = 0; i <= k_samples; ++i) {
                    double const a = start + sweep * i / k_samples;
                    x_min = std::min(x_min, radius * std::sin(a));
                    x_max = std::max(x_max, radius * std::sin(a));
                    z_min = std::min(z_min, -radius * std::cos(a));
                    z_max = std::max(z_max, -radius * std::cos(a));
                }
                double const tol = 1e-6 * radius;
                EXPECT_NEAR(e.x_min_mm, x_min, tol) << start << " " << sweep;
                EXPECT_NEAR(e.x_max_mm, x_max, tol) << start << " " << sweep;
                EXPECT_NEAR(e.z_min_mm, z_min, tol) << start << " " << sweep;
                EXPECT_NEAR(e.z_max_mm, z_max, tol) << start << " " << sweep;
                EXPECT_LE(e.x_min_mm, x_min + 1e-9);
                EXPECT_GE(e.x_max_mm, x_max - 1e-9);
                EXPECT_LE(e.z_min_mm, z_min + 1e-9);
                EXPECT_GE(e.z_max_mm, z_max - 1e-9);
            }
        }
    }
}

TEST(CameraSliceWindowTest, SpansTheWindowsPixelColumns) {
    Camera camera;
    camera.pixels_per_mm = 0.05;
    camera.origin_screen_x = 300.0;
    SliceWindowMm const w = cameraSliceWindow(camera, 1'000);
    EXPECT_DOUBLE_EQ(w.s_min_mm, -6'000.0);
    EXPECT_DOUBLE_EQ(w.s_max_mm, 14'000.0);
}

double planDistance(StructurePrimitive const& s, double x, double y) {
    return std::hypot(x - s.center_x_mm, y - s.center_y_mm);
}

// Every point a structure's exact cut can produce, on slices from many directions and offsets,
// lies within its slice reach of its centre in plan, and so do the footprint corners the
// untilted box and bend silhouettes are drawn from.
TEST(StructureSliceReachTest, HoldsEveryDrawnPointOfTheStructure) {
    std::vector<StructurePrimitive> shapes;
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_x_mm = 1'000.0;
    box.center_y_mm = -2'000.0;
    box.center_z_mm = 500.0;
    box.half_x_mm = 2'000.0;
    box.half_y_mm = 700.0;
    box.half_z_mm = 900.0;
    box.yaw_rad = 0.6;
    shapes.push_back(box);
    StructurePrimitive tilted = box;
    tilted.pitch_rad = 0.4;
    tilted.roll_rad = -0.3;
    shapes.push_back(tilted);
    StructurePrimitive tapered = box;
    tapered.top_inset_neg_x_mm = -600.0;
    tapered.top_inset_pos_y_mm = 300.0;
    shapes.push_back(tapered);
    StructurePrimitive wedge = tilted;
    wedge.kind = StructureKind::k_wedge;
    shapes.push_back(wedge);
    StructurePrimitive capsule = box;
    capsule.kind = StructureKind::k_capsule;
    capsule.radius_mm = 400.0;
    capsule.half_z_mm = 1'500.0;
    capsule.pitch_rad = 1.1;
    shapes.push_back(capsule);
    StructurePrimitive bend = box;
    bend.kind = StructureKind::k_bend;
    bend.radius_mm = 900.0;
    bend.bend_radius_mm = 2'500.0;
    bend.bend_rad = 2.0;
    bend.thickness_mm = 200.0;
    bend.arc_concave = true;
    shapes.push_back(bend);

    for (StructurePrimitive const& s : shapes) {
        double const reach = structureSliceReachMm(s);
        bool const drawn_from_footprint = (&s == &shapes[0]) || s.kind == StructureKind::k_bend;
        for (FootprintPoint const& c : structureFootprint(s).corners) {
            if (!drawn_from_footprint) break;
            EXPECT_LE(planDistance(s, c.x_mm, c.y_mm), reach) << static_cast<int>(s.kind);
        }
        for (int d = 0; d < 24; ++d) {
            double const heading = d * 0.2618;
            for (double offset = -4'000.0; offset <= 4'000.0; offset += 250.0) {
                Slice slice;
                slice.direction = Vec3d{std::cos(heading), std::sin(heading), 0.0};
                slice.origin = Vec3d{s.center_x_mm - offset * slice.direction.y,
                                     s.center_y_mm + offset * slice.direction.x, 0.0};
                for (auto const& [ps, pz] : structureSlicePoints(slice, s)) {
                    double const x = slice.origin.x + slice.direction.x * ps;
                    double const y = slice.origin.y + slice.direction.y * ps;
                    EXPECT_LE(planDistance(s, x, y), reach) << static_cast<int>(s.kind);
                }
            }
        }
    }
}

// The untilted shapes drawn from a silhouette rather than an exact cut: an untilted wedge's
// footprint corners, an arc's silhouette box (its arcSliceExtent x range, offset along its yaw,
// by its length across), and the chord ends a frustum or sphere draws on slices at any distance
// inside its radius all lie within the slice reach of the centre in plan.
TEST(StructureSliceReachTest, HoldsTheSilhouettesOfUntiltedShapes) {
    StructurePrimitive base;
    base.center_x_mm = -3'000.0;
    base.center_y_mm = 1'500.0;
    base.center_z_mm = 800.0;
    base.yaw_rad = -0.9;

    StructurePrimitive wedge = base;
    wedge.kind = StructureKind::k_wedge;
    wedge.half_x_mm = 1'800.0;
    wedge.half_y_mm = 600.0;
    wedge.half_z_mm = 700.0;
    double const wedge_reach = structureSliceReachMm(wedge);
    for (FootprintPoint const& c : structureFootprint(wedge).corners)
        EXPECT_LE(planDistance(wedge, c.x_mm, c.y_mm), wedge_reach);

    // Sweeps whose x range is lopsided, so the silhouette box sits off the arc's centre.
    for (auto const& [sweep_start, sweep] :
         {std::pair{0.3, 1.2}, std::pair{-2.5, 0.9}, std::pair{1.0, 4.0}, std::pair{-0.4, -1.9}}) {
        StructurePrimitive arc = base;
        arc.kind = StructureKind::k_arc;
        arc.radius_mm = 2'200.0;
        arc.length_mm = 3'000.0;
        arc.sweep_start_rad = sweep_start;
        arc.sweep_rad = sweep;
        arc.slope = 0.2;
        double const reach = structureSliceReachMm(arc);
        ArcSliceExtent const e = arcSliceExtent(arc.radius_mm, sweep_start, sweep);
        double const ex = std::cos(arc.yaw_rad), ey = std::sin(arc.yaw_rad);
        double const off_x = 0.5 * (e.x_min_mm + e.x_max_mm);
        double const hx = 0.5 * (e.x_max_mm - e.x_min_mm), hl = 0.5 * arc.length_mm;
        for (double const sx : {-1.0, 1.0}) {
            for (double const sl : {-1.0, 1.0}) {
                double const local_x = off_x + sx * hx, local_y = sl * hl;
                double const x = arc.center_x_mm + ex * local_x - ey * local_y;
                double const y = arc.center_y_mm + ey * local_x + ex * local_y;
                EXPECT_LE(planDistance(arc, x, y), reach) << sweep_start << " " << sweep;
            }
        }
    }

    StructurePrimitive frustum = base;
    frustum.kind = StructureKind::k_frustum;
    frustum.radius_mm = 900.0;
    frustum.top_radius_mm = 1'400.0;
    frustum.half_z_mm = 1'000.0;
    StructurePrimitive sphere = base;
    sphere.kind = StructureKind::k_sphere;
    sphere.radius_mm = 1'100.0;
    for (StructurePrimitive const& round : {frustum, sphere}) {
        double const reach = structureSliceReachMm(round);
        double const r_max = std::max(round.radius_mm, round.top_radius_mm);
        for (int k = 0; k < 16; ++k) {
            double const heading = k * 0.39;
            Vec3d const dir{std::cos(heading), std::sin(heading), 0.0};
            for (double d = 0.0; d < r_max; d += 0.1 * r_max) {
                for (double const r : {round.radius_mm, round.top_radius_mm}) {
                    if (d >= r) continue;
                    double const half = std::sqrt(r * r - d * d);
                    for (double const side : {-1.0, 1.0}) {
                        double const x = round.center_x_mm - d * dir.y + side * half * dir.x;
                        double const y = round.center_y_mm + d * dir.x + side * half * dir.y;
                        EXPECT_LE(planDistance(round, x, y), reach) << static_cast<int>(round.kind);
                    }
                }
            }
        }
    }
}

TEST(ChatLineColorTest, AllChatIsAlwaysNeutralWhite) {
    SDL_FColor const c =
        chatLineColor(ChatScope::k_all, /*sender_team=*/1, /*own_team=*/2, k_team1_effect);
    EXPECT_EQ(c.r, k_chat_all_color.r);
    EXPECT_EQ(c.g, k_chat_all_color.g);
    EXPECT_EQ(c.b, k_chat_all_color.b);
}

TEST(ChatLineColorTest, ASpectatorsAllChatLineIsTaggedSpecInYellow) {
    SDL_FColor const c = chatLineColor(ChatScope::k_all, /*sender_team=*/k_spectator_team,
                                       /*own_team=*/2, std::nullopt);
    EXPECT_EQ(c.r, k_chat_spectator_color.r);
    EXPECT_EQ(c.g, k_chat_spectator_color.g);
    EXPECT_EQ(c.b, k_chat_spectator_color.b);
}

TEST(ChatLineColorTest, SpectatorToSpectatorTeamChatIsYellowRegardlessOfViewersTeam) {
    SDL_FColor const c = chatLineColor(ChatScope::k_team, k_spectator_team,
                                       /*own_team=*/k_spectator_team, std::nullopt);
    EXPECT_EQ(c.r, k_chat_spectator_color.r);
    EXPECT_EQ(c.g, k_chat_spectator_color.g);
    EXPECT_EQ(c.b, k_chat_spectator_color.b);
}

TEST(ChatLineColorTest, TeamLineViewedByATeammateUsesTheSenderTeamsEffectColour) {
    SDL_FColor const c =
        chatLineColor(ChatScope::k_team, /*sender_team=*/2, /*own_team=*/2, k_team2_effect);
    EXPECT_EQ(c.r, k_team2_effect.r);
    EXPECT_EQ(c.g, k_team2_effect.g);
    EXPECT_EQ(c.b, k_team2_effect.b);
}

// A spectator (own_team == k_spectator_team) is a permitted recipient of every team's chat and
// reads each line in that team's own colour, same as a teammate would.
TEST(ChatLineColorTest, TeamLineViewedByASpectatorUsesTheSenderTeamsEffectColourToo) {
    SDL_FColor const c = chatLineColor(ChatScope::k_team, /*sender_team=*/1,
                                       /*own_team=*/k_spectator_team, k_team1_effect);
    EXPECT_EQ(c.r, k_team1_effect.r);
    EXPECT_EQ(c.g, k_team1_effect.g);
    EXPECT_EQ(c.b, k_team1_effect.b);

    SDL_FColor const c2 = chatLineColor(ChatScope::k_team, /*sender_team=*/2,
                                        /*own_team=*/k_spectator_team, k_team2_effect);
    EXPECT_EQ(c2.r, k_team2_effect.r);
    EXPECT_EQ(c2.g, k_team2_effect.g);
    EXPECT_EQ(c2.b, k_team2_effect.b);
}

TEST(ChatLineColorTest, TeamLineFromAnotherTeamFallsBackToNeutralForAPlayer) {
    // Never delivered by the server to an opposing PLAYER in practice (a
    // k_team line never crosses teams for a player) -- the pure function
    // still resolves it rather than being partial.
    SDL_FColor const c =
        chatLineColor(ChatScope::k_team, /*sender_team=*/1, /*own_team=*/2, k_team1_effect);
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

// The same "OVERTIME" alert for every viewer, whichever kind is entered.
TEST(MatchBannerTest, OvertimeReadsOvertimeInTheAlertColourForEveryViewer) {
    constexpr MatchBannerViewer k_teamless{3, 0};
    for (OvertimeKind const kind : {OvertimeKind::k_sudden_death, OvertimeKind::k_flag_held}) {
        MatchEventData event;
        event.kind = MatchEventKind::k_overtime;
        event.detail = static_cast<std::uint8_t>(kind);
        for (MatchBannerViewer const& viewer : {k_duelist, k_opponent, k_spectator, k_teamless}) {
            MatchBanner const banner = matchBannerFor(event, viewer);
            EXPECT_EQ(banner.kind, MatchBannerKind::k_overtime);
            EXPECT_STREQ(banner.text, "OVERTIME");
            EXPECT_EQ(banner.color.r, k_banner_alert_color.r);
            EXPECT_EQ(banner.color.g, k_banner_alert_color.g);
            EXPECT_EQ(banner.color.b, k_banner_alert_color.b);
            EXPECT_EQ(banner.color.a, k_banner_alert_color.a);
        }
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

TEST(MatchBannerTest, ADrawnContinuousMatchReadsMatchDrawForEveryViewer) {
    MatchEventData event;
    event.kind = MatchEventKind::k_match_end;
    event.subject_agent = 0;
    event.winner_team = 0;
    constexpr MatchBannerViewer k_teamless{3, 0};
    for (MatchBannerViewer const& viewer : {k_duelist, k_opponent, k_spectator, k_teamless}) {
        MatchBanner const banner = matchBannerFor(event, viewer);
        EXPECT_EQ(banner.kind, MatchBannerKind::k_match_draw);
        EXPECT_STREQ(banner.text, "MATCH DRAW");
        EXPECT_EQ(banner.color.r, k_banner_neutral_color.r);
        EXPECT_EQ(banner.color.g, k_banner_neutral_color.g);
        EXPECT_EQ(banner.color.b, k_banner_neutral_color.b);
    }
}

TEST(MatchBannerTest, AContinuousMatchWonByATeamReadsWonLostOver) {
    MatchEventData event;
    event.kind = MatchEventKind::k_match_end;
    event.subject_agent = 0;
    event.winner_team = 1;
    EXPECT_EQ(matchBannerFor(event, k_duelist).kind, MatchBannerKind::k_match_won);
    EXPECT_EQ(matchBannerFor(event, k_opponent).kind, MatchBannerKind::k_match_lost);
    EXPECT_EQ(matchBannerFor(event, k_spectator).kind, MatchBannerKind::k_match_over);
}

TEST(MatchBannerTest, ATeamlessMatchWonByATopScorerReadsWonForItAndOverForTheRest) {
    MatchEventData event;
    event.kind = MatchEventKind::k_match_end;
    event.subject_agent = 3;
    event.winner_team = 0;
    event.detail = k_verdict_detail_winner;
    constexpr MatchBannerViewer k_winner{3, 0};
    constexpr MatchBannerViewer k_other{4, 0};
    EXPECT_EQ(matchBannerFor(event, k_winner).kind, MatchBannerKind::k_match_won);
    EXPECT_EQ(matchBannerFor(event, k_other).kind, MatchBannerKind::k_match_over);
    EXPECT_EQ(matchBannerFor(event, k_spectator).kind, MatchBannerKind::k_match_over);
}

TEST(MatchBannerTest, ATeamlessMatchWithASharedTopScoreIsADraw) {
    MatchEventData event;
    event.kind = MatchEventKind::k_match_end;  // subject 0, winner_team 0
    EXPECT_EQ(matchBannerFor(event, MatchBannerViewer{4, 0}).kind, MatchBannerKind::k_match_draw);
}

TEST(MatchBannerTest, ARoundBasedMatchEndWithASubjectKeepsWonForTheSubject) {
    MatchEventData event;
    event.kind = MatchEventKind::k_match_end;
    event.subject_agent = 7;
    event.winner_team = 0;  // the subject alone decides it
    event.detail = k_verdict_detail_winner;
    EXPECT_EQ(matchBannerFor(event, k_duelist).kind, MatchBannerKind::k_match_won);
    EXPECT_EQ(matchBannerFor(event, k_opponent).kind, MatchBannerKind::k_match_lost);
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

// k_flag_dropped is a feed line (ui/event_log.hpp), never a centre banner -- it joins
// k_flag_taken/k_flag_returned/k_flag_captured/k_kill/k_player_joined/k_player_left/ k_team_joined
// in matchBannerFor's own "Feed lines, not centre banners" group.
TEST(MatchBannerTest, FlagDroppedNeverShowsACentreBanner) {
    MatchEventData event;
    event.kind = MatchEventKind::k_flag_dropped;
    event.subject_agent = 7;
    event.winner_team = 1;
    for (MatchBannerViewer const& viewer : {k_duelist, k_opponent, k_spectator}) {
        EXPECT_EQ(matchBannerFor(event, viewer).kind, MatchBannerKind::k_none);
    }
}

// k_flag_denial is a feed line too, never a centre banner, for the denier, the denied and anyone
// else.
TEST(MatchBannerTest, FlagDenialNeverShowsACentreBanner) {
    constexpr MatchBannerViewer k_teamless{3, 0};
    for (std::uint8_t const detail : {std::uint8_t{0}, std::uint8_t{1}}) {
        MatchEventData event;
        event.kind = MatchEventKind::k_flag_denial;
        event.subject_agent = 7;
        event.other_agent = 8;
        event.winner_team = 2;
        event.detail = detail;
        event.value = 120;
        for (MatchBannerViewer const& viewer : {k_duelist, k_opponent, k_spectator, k_teamless}) {
            EXPECT_EQ(matchBannerFor(event, viewer).kind, MatchBannerKind::k_none)
                << int{detail} << " viewer " << viewer.agent_id;
        }
    }
}

TEST(MatchBannerTest, AMapEndReadsWonForItsWinnerAndOverForEveryoneElse) {
    MatchEventData event;
    event.kind = MatchEventKind::k_map_end;
    event.subject_agent = 7;
    event.detail = k_verdict_detail_winner;
    event.winner_team = 1;
    event.value = 3;
    MatchBanner const won = matchBannerFor(event, k_duelist);
    EXPECT_EQ(won.kind, MatchBannerKind::k_map_won);
    EXPECT_STREQ(won.text, "MAP WON");
    for (MatchBannerViewer const& viewer : {k_opponent, k_spectator}) {
        MatchBanner const over = matchBannerFor(event, viewer);
        EXPECT_EQ(over.kind, MatchBannerKind::k_map_over);
        EXPECT_STREQ(over.text, "MAP OVER");
    }
}

TEST(MatchBannerTest, AMapEndWithoutAWinnerIsOverForEverybody) {
    MatchEventData event;
    event.kind = MatchEventKind::k_map_end;
    for (MatchBannerViewer const viewer :
         {k_duelist, k_spectator, MatchBannerViewer{0, k_spectator_team}}) {
        EXPECT_EQ(matchBannerFor(event, viewer).kind, MatchBannerKind::k_map_over);
    }
}

TEST(MatchBannerTest, AMarkedMatchEndForAgentZeroReadsWonForTheEgo) {
    MatchEventData event;
    event.kind = MatchEventKind::k_match_end;
    event.subject_agent = 0;
    event.detail = k_verdict_detail_winner;
    MatchBanner const won = matchBannerFor(event, MatchBannerViewer{0, 0});
    EXPECT_EQ(won.kind, MatchBannerKind::k_match_won);
    EXPECT_STREQ(won.text, "MATCH WON");
    EXPECT_EQ(matchBannerFor(event, MatchBannerViewer{0, 1}).kind, MatchBannerKind::k_match_won)
        << "the subject wins on a numbered team too";
}

TEST(MatchBannerTest, AMarkedMatchEndReadsLostForAnotherTeamViewerAndOverForTheRest) {
    for (std::uint64_t const subject : {std::uint64_t{0}, std::uint64_t{7}}) {
        MatchEventData event;
        event.kind = MatchEventKind::k_match_end;
        event.subject_agent = subject;
        event.detail = k_verdict_detail_winner;
        std::uint64_t const other = subject == 0 ? 7 : 0;
        EXPECT_EQ(matchBannerFor(event, MatchBannerViewer{subject, 0}).kind,
                  MatchBannerKind::k_match_won)
            << subject;
        EXPECT_EQ(matchBannerFor(event, MatchBannerViewer{other, 2}).kind,
                  MatchBannerKind::k_match_lost)
            << subject;
        EXPECT_EQ(matchBannerFor(event, MatchBannerViewer{other, 0}).kind,
                  MatchBannerKind::k_match_over)
            << subject;
        EXPECT_EQ(matchBannerFor(event, MatchBannerViewer{other, k_spectator_team}).kind,
                  MatchBannerKind::k_match_over)
            << subject;
    }
}

TEST(MatchBannerTest, AnUnmarkedMatchEndWithSubjectZeroIsADrawEvenForTheEgo) {
    MatchEventData event;
    event.kind = MatchEventKind::k_match_end;
    event.subject_agent = 0;
    event.detail = 0;
    MatchBanner const draw = matchBannerFor(event, MatchBannerViewer{0, 0});
    EXPECT_EQ(draw.kind, MatchBannerKind::k_match_draw);
    EXPECT_STREQ(draw.text, "MATCH DRAW");
}

TEST(MatchBannerTest, AMarkedMapEndForAgentZeroReadsMapWonForTheEgoOnly) {
    for (std::uint64_t const subject : {std::uint64_t{0}, std::uint64_t{7}}) {
        MatchEventData event;
        event.kind = MatchEventKind::k_map_end;
        event.subject_agent = subject;
        event.detail = k_verdict_detail_winner;
        std::uint64_t const other = subject == 0 ? 7 : 0;
        MatchBanner const won = matchBannerFor(event, MatchBannerViewer{subject, 1});
        EXPECT_EQ(won.kind, MatchBannerKind::k_map_won) << subject;
        EXPECT_STREQ(won.text, "MAP WON");
        for (MatchBannerViewer const viewer :
             {MatchBannerViewer{other, 2}, MatchBannerViewer{other, 0},
              MatchBannerViewer{other, k_spectator_team}}) {
            EXPECT_EQ(matchBannerFor(event, viewer).kind, MatchBannerKind::k_map_over) << subject;
        }
    }
}

TEST(MatchBannerTest, AnUnmarkedMapEndWithSubjectZeroIsMapOverForTheEgo) {
    MatchEventData event;
    event.kind = MatchEventKind::k_map_end;
    event.subject_agent = 0;
    event.detail = 0;
    MatchBanner const over = matchBannerFor(event, MatchBannerViewer{0, 1});
    EXPECT_EQ(over.kind, MatchBannerKind::k_map_over);
    EXPECT_STREQ(over.text, "MAP OVER");
}

TEST(MatchBannerTest, ACountdownShowsItsValueInTheNeutralColourToEveryViewer) {
    constexpr MatchBannerViewer k_teamless{3, 0};
    struct Case {
        std::int32_t value;
        char const* text;
    };
    for (Case const c : {Case{3, "3"}, Case{2, "2"}, Case{1, "1"}, Case{0, "GO"}}) {
        MatchEventData event;
        event.kind = MatchEventKind::k_countdown;
        event.value = c.value;
        for (MatchBannerViewer const& viewer : {k_duelist, k_opponent, k_spectator, k_teamless}) {
            MatchBanner const banner = matchBannerFor(event, viewer);
            EXPECT_EQ(banner.kind, MatchBannerKind::k_countdown) << c.value;
            EXPECT_STREQ(banner.text, c.text);
            EXPECT_FALSE(banner.shows_round);
            EXPECT_EQ(banner.color.r, k_banner_neutral_color.r);
            EXPECT_EQ(banner.color.g, k_banner_neutral_color.g);
            EXPECT_EQ(banner.color.b, k_banner_neutral_color.b);
            EXPECT_EQ(banner.color.a, k_banner_neutral_color.a);
        }
    }
}

TEST(MatchBannerTest, ACountdownOutsideThreeToZeroShowsNoBanner) {
    constexpr MatchBannerViewer k_teamless{3, 0};
    for (std::int32_t const value : {4, -1}) {
        MatchEventData event;
        event.kind = MatchEventKind::k_countdown;
        event.value = value;
        for (MatchBannerViewer const& viewer : {k_duelist, k_opponent, k_spectator, k_teamless}) {
            EXPECT_EQ(matchBannerFor(event, viewer).kind, MatchBannerKind::k_none) << value;
        }
    }
}

// --- Spawn-zone colours (the map-overview overlay) --------------------------

constexpr SDL_FColor k_zone_effect{0.2f, 0.7f, 0.6f, 1.0f};

TEST(SpawnZoneColorTest, AServingZoneIsItsEffectColourOpaque) {
    SDL_FColor const c = spawnZoneColor(k_zone_effect, /*serves_viewer=*/true);
    EXPECT_EQ(c.r, k_zone_effect.r);
    EXPECT_EQ(c.g, k_zone_effect.g);
    EXPECT_EQ(c.b, k_zone_effect.b);
    EXPECT_EQ(c.a, 1.0f) << "the outline base is opaque";
}

TEST(SpawnZoneColorTest, AZoneTheViewerCannotUseKeepsItsHueButDims) {
    SDL_FColor const own = spawnZoneColor(k_zone_effect, /*serves_viewer=*/true);
    SDL_FColor const foreign = spawnZoneColor(k_zone_effect, /*serves_viewer=*/false);
    EXPECT_LT(foreign.r, own.r);
    EXPECT_LT(foreign.g, own.g);
    EXPECT_LT(foreign.b, own.b);
    EXPECT_NEAR(foreign.r / own.r, k_spawn_zone_foreign_dim, 1e-6);
    EXPECT_NEAR(foreign.g / own.g, k_spawn_zone_foreign_dim, 1e-6);
    EXPECT_NEAR(foreign.b / own.b, k_spawn_zone_foreign_dim, 1e-6);
    EXPECT_EQ(foreign.a, 1.0f);
}

TEST(SpawnZoneColorTest, TheOutlineIsItsBaseColourLiftedTowardWhite) {
    for (bool const serves : {true, false}) {
        SDL_FColor const base = spawnZoneColor(k_zone_effect, serves);
        SDL_FColor const outline = spawnZoneOutlineColor(k_zone_effect, serves);
        EXPECT_GE(outline.r, base.r);
        EXPECT_GE(outline.g, base.g);
        EXPECT_GE(outline.b, base.b);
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

// --- spawnZoneTint: the multiplicative fill --------------------------------

// The equivalence classes the tint must handle: a saturated hue (one channel 0),
// a near-grey effect, and white.
constexpr SDL_FColor k_saturated_effect{0.0f, 0.8f, 1.0f, 1.0f};
constexpr SDL_FColor k_near_grey_effect{0.48f, 0.5f, 0.52f, 1.0f};
constexpr SDL_FColor k_white_effect{1.0f, 1.0f, 1.0f, 1.0f};

TEST(SpawnZoneTintTest, AServingZoneTintsInItsEffectsOwnRgbWithAlphaOne) {
    for (SDL_FColor const effect :
         {k_zone_effect, k_saturated_effect, k_near_grey_effect, k_white_effect}) {
        SDL_FColor const t = spawnZoneTint(effect, /*serves_viewer=*/true);
        EXPECT_EQ(t.r, effect.r);
        EXPECT_EQ(t.g, effect.g);
        EXPECT_EQ(t.b, effect.b);
        EXPECT_EQ(t.a, 1.0f);
    }
}

TEST(SpawnZoneTintTest, AServingZonesAlphaIsOneEvenForATranslucentEffect) {
    SDL_FColor const effect{0.3f, 0.6f, 0.9f, 0.25f};
    EXPECT_EQ(spawnZoneTint(effect, true).a, 1.0f);
    EXPECT_EQ(spawnZoneTint(effect, false).a, 1.0f);
}

TEST(SpawnZoneTintTest, AForeignZonesChannelsLieBetweenTheEffectAndWhite) {
    for (SDL_FColor const effect :
         {k_zone_effect, k_saturated_effect, k_near_grey_effect, k_white_effect}) {
        SDL_FColor const t = spawnZoneTint(effect, /*serves_viewer=*/false);
        EXPECT_GE(t.r, effect.r);
        EXPECT_GE(t.g, effect.g);
        EXPECT_GE(t.b, effect.b);
        EXPECT_LE(t.r, 1.0f);
        EXPECT_LE(t.g, 1.0f);
        EXPECT_LE(t.b, 1.0f);
        EXPECT_EQ(t.a, 1.0f);
    }
}

TEST(SpawnZoneTintTest, AForeignChannelAtZeroBecomesStrictlyBetweenZeroAndOne) {
    SDL_FColor const t = spawnZoneTint(k_saturated_effect, /*serves_viewer=*/false);
    EXPECT_GT(t.r, 0.0f);
    EXPECT_LT(t.r, 1.0f);
}

TEST(SpawnZoneTintTest, AWhiteEffectTintsWhiteEitherWay) {
    for (bool const serves : {true, false}) {
        SDL_FColor const t = spawnZoneTint(k_white_effect, serves);
        EXPECT_EQ(t.r, 1.0f);
        EXPECT_EQ(t.g, 1.0f);
        EXPECT_EQ(t.b, 1.0f);
        EXPECT_EQ(t.a, 1.0f);
    }
}

TEST(SpawnZoneTintTest, AForeignTintFollowsTheDocumentedWashTowardWhite) {
    // Documented rule: each channel 1 - (1 - c) * k_spawn_zone_foreign_tint.
    for (SDL_FColor const effect : {k_zone_effect, k_saturated_effect, k_near_grey_effect}) {
        SDL_FColor const t = spawnZoneTint(effect, /*serves_viewer=*/false);
        EXPECT_NEAR(t.r, 1.0f - (1.0f - effect.r) * k_spawn_zone_foreign_tint, 1e-6);
        EXPECT_NEAR(t.g, 1.0f - (1.0f - effect.g) * k_spawn_zone_foreign_tint, 1e-6);
        EXPECT_NEAR(t.b, 1.0f - (1.0f - effect.b) * k_spawn_zone_foreign_tint, 1e-6);
    }
}

static_assert(spawnZoneTint(SDL_FColor{0.5f, 0.5f, 0.5f, 1.0f}, true).r == 0.5f,
              "spawnZoneTint is documented constexpr");

TEST(MakeBirdsEyeCameraTest, OriginIsShiftedLeftByHalfTheReservedDialogStrip) {
    // The funnel's fixed dialog column (main.cpp) reserves a right-hand strip:
    // the map overview must
    // re-center in what's left, not the full window, so the column never
    // overlaps it.
    GameMap const map = makeSquareTestMap();
    int const window_width = 1600;
    int const window_height = 900;
    BirdsEyeCamera const camera = makeBirdsEyeCamera(map, window_width, window_height, 1.0F);

    double const reserved_px = static_cast<double>(render::k_funnel_dialog_reserved_width_px);
    EXPECT_NEAR(camera.origin_screen_x, (window_width - reserved_px) / 2.0, 1e-6);
    // Only the horizontal axis shifts -- the strip is a right-hand column, not
    // a top/bottom band.
    EXPECT_NEAR(camera.origin_screen_y, window_height / 2.0, 1e-6);
    // The naive (unshifted) center is now right of the map's own origin.
    EXPECT_LT(camera.origin_screen_x, window_width / 2.0);
}

TEST(MakeBirdsEyeCameraTest, WithNoColumnReservedTheMapIsCentredInTheWholeWindow) {
    GameMap const map = makeSquareTestMap();
    int const window_width = 1200;
    int const window_height = 2000;
    for (float const ui_scale : {1.0F, 2.0F}) {
        BirdsEyeCamera const camera =
            makeBirdsEyeCamera(map, window_width, window_height, ui_scale, false);
        EXPECT_NEAR(camera.origin_screen_x, window_width / 2.0, 1e-6) << ui_scale;
        EXPECT_NEAR(camera.origin_screen_y, window_height / 2.0, 1e-6) << ui_scale;
        render::OverviewView const view =
            birdsEyeOverviewView(camera, map.width_m * 1000.0, map.depth_m * 1000.0);
        EXPECT_GE(view.left, -1e-6) << ui_scale;
        EXPECT_LE(view.left + view.width, window_width + 1e-6) << ui_scale;
        EXPECT_GT(camera.pixels_per_mm,
                  makeBirdsEyeCamera(map, window_width, window_height, ui_scale).pixels_per_mm)
            << ui_scale;
    }
}

TEST(MakeBirdsEyeCameraTest, ScaleShrinksToFitTheNarrowerUsableWidth) {
    // A tall, narrow window where the WIDTH (not height) is the limiting
    // dimension, so reserving a right-hand strip actually moves the scale.
    GameMap const map = makeSquareTestMap();
    int const window_width = 1200;
    int const window_height = 2000;
    BirdsEyeCamera const shifted = makeBirdsEyeCamera(map, window_width, window_height, 1.0F);

    // Widening the window by exactly the reserved strip cancels the
    // subtraction makeBirdsEyeCamera always applies, leaving the SAME usable
    // width a plain (unreserved) `window_width`-wide window would have gotten
    // -- the baseline the funnel column's fit is shrinking away from.
    double const reserved_px = static_cast<double>(render::k_funnel_dialog_reserved_width_px);
    BirdsEyeCamera const baseline =
        makeBirdsEyeCamera(map, window_width + static_cast<int>(reserved_px), window_height, 1.0F);
    EXPECT_LT(shifted.pixels_per_mm, baseline.pixels_per_mm);
}

TEST(MakeBirdsEyeCameraTest, TheWholeMapStaysInsideTheUiScaledUsableWidth) {
    GameMap const map = makeSquareTestMap();
    int const window_width = 1800;
    int const window_height = 3000;
    double const map_width_mm = map.width_m * 1000.0;
    double const map_depth_mm = map.depth_m * 1000.0;
    for (float const ui_scale : {1.0F, 1.5F, 2.0F}) {
        BirdsEyeCamera const camera =
            makeBirdsEyeCamera(map, window_width, window_height, ui_scale);
        double const usable_px =
            window_width -
            static_cast<double>(render::k_funnel_dialog_reserved_width_px) * ui_scale;
        render::OverviewView const view = birdsEyeOverviewView(camera, map_width_mm, map_depth_mm);
        EXPECT_GE(view.left, -1e-6) << ui_scale;
        EXPECT_LE(view.left + view.width, usable_px + 1e-6) << ui_scale;
        EXPECT_NEAR(camera.origin_screen_x, usable_px / 2.0, 1e-6) << ui_scale;
    }
}

// --- applyMapView (2D) / birdsEyeScreenToWorld / birdsEyeOverviewView: north-up -----------------

TEST(ApplyMapViewBirdsEyeTest, IdentityStateReturnsTheFitCameraUnchanged) {
    GameMap const map = makeSquareTestMap();
    BirdsEyeCamera const fit = makeBirdsEyeCamera(map, 1600, 900, 1.0F);
    BirdsEyeCamera const applied = applyMapView(fit, render::MapViewState{});
    EXPECT_DOUBLE_EQ(applied.pixels_per_mm, fit.pixels_per_mm);
    EXPECT_DOUBLE_EQ(applied.origin_screen_x, fit.origin_screen_x);
    EXPECT_DOUBLE_EQ(applied.origin_screen_y, fit.origin_screen_y);
}

TEST(BirdsEyeScreenToWorldTest, WorldOriginMapsToTheCameraOrigin) {
    GameMap const map = makeSquareTestMap();
    BirdsEyeCamera const camera = makeBirdsEyeCamera(map, 1600, 900, 1.0F);
    Vec3d const world = birdsEyeScreenToWorld(camera, static_cast<float>(camera.origin_screen_x),
                                              static_cast<float>(camera.origin_screen_y));
    EXPECT_NEAR(world.x, 0.0, 1e-6);
    EXPECT_NEAR(world.y, 0.0, 1e-6);
}

TEST(BirdsEyeScreenToWorldTest, WorldPlusYMapsToASmallerScreenY) {
    GameMap const map = makeSquareTestMap();
    BirdsEyeCamera const camera = makeBirdsEyeCamera(map, 1600, 900, 1.0F);
    render::OverviewView const view =
        birdsEyeOverviewView(camera, map.width_m * 1000.0, map.depth_m * 1000.0);
    render::OverviewScreenPoint const origin = render::overviewToScreen(view, 0.0, 0.0);
    render::OverviewScreenPoint const north = render::overviewToScreen(view, 0.0, 100000.0);
    EXPECT_LT(north.y, origin.y);
}

TEST(BirdsEyeOverviewViewTest, RectEqualsTheMapExtentsScreenBox) {
    GameMap const map = makeSquareTestMap();
    BirdsEyeCamera const camera = makeBirdsEyeCamera(map, 1600, 900, 1.0F);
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
    BirdsEyeCamera const fit = makeBirdsEyeCamera(map, 1600, 900, 1.0F);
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

// The rubber slice circle shares the 2D renderer's horizontal coordinate.
TEST(RubberPatchSliceCircleTest, AlongIsTheSliceCoordinateOfTheCentre) {
    Slice const slice{Vec3d{-700.0, 1200.0, 0.0}, Vec3d{0.6, 0.8, 0.0}};
    RubberPatch patch;
    patch.source_weapon = weapon::WeaponType::k_grenade_impact_rubber;
    // On the plane: origin + 2500 mm along the direction.
    patch.center = Vec3Point<ExactLength>{800 * mm, 3200 * mm, 450 * mm};
    std::optional<render::RubberSliceCircle> const c = render::rubberPatchSliceCircle(patch, slice);
    ASSERT_TRUE(c.has_value());
    EXPECT_NEAR(c->along_mm, sliceCoordinate(slice, 800.0, 3200.0), 1e-9);
    EXPECT_NEAR(c->radius_mm, rubberPatchRadius(patch).numerical_value_in(mm), 1e-9);
}

TEST(ApplyZoomTest, AnAwayNotchZoomsInATowardNotchZoomsOutAndTheBoundsHold) {
    double const min_ppm = k_max_pixels_per_mm / 100.0;
    Camera c;
    c.pixels_per_mm = k_max_pixels_per_mm / 4.0;
    double const start = c.pixels_per_mm;
    applyZoom(&c, 1.0, min_ppm);
    double const in = c.pixels_per_mm;
    EXPECT_GT(in, start);
    applyZoom(&c, -1.0, min_ppm);
    EXPECT_LT(c.pixels_per_mm, in);
    for (int i = 0; i < 200; ++i) applyZoom(&c, 1.0, min_ppm);
    EXPECT_EQ(c.pixels_per_mm, k_max_pixels_per_mm);
    for (int i = 0; i < 200; ++i) applyZoom(&c, -1.0, min_ppm);
    EXPECT_EQ(c.pixels_per_mm, min_ppm);
}

}  // namespace unbound
