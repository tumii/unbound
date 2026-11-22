#include "src/unbound/render/minimap_layout.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/overview/overview.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/suit.hpp"

// The pure fit/projection/symbol-size math behind the `minimap` HUD element: fitOverviewView's
// whole-map-vs-range modes, overviewToScreen's affine mapping, overviewSymbolScale's clamp and
// overviewAgentRadiusPx's readable-floor-vs-true-scale max().
namespace unbound::render {
namespace {

// The centred rectangle field of a map of `w` x `d` mm (the map extent).
PlayBoundsMm mapField(double w, double d) {
    return PlayBoundsMm{-w / 2.0, w / 2.0, -d / 2.0, d / 2.0};
}

// -- fitOverviewView ----------------------------------------------------------

TEST(FitOverviewViewTest, WholeMapFitPicksTheLimitingAxisAndCentresOnTheOriginIgnoringCenterArgs) {
    HudRect rect{0.0f, 0.0f, 300.0f, 100.0f};  // wide rect
    OverviewView const wide = fitOverviewView(rect, mapField(1000.0, 2000.0), /*range_m=*/0.0,
                                              /*center_x_mm=*/555.0, /*center_y_mm=*/-777.0);
    // w/map_width = 0.3, h/map_depth = 0.05 -> height is the limiting axis.
    EXPECT_DOUBLE_EQ(wide.pixels_per_mm, 100.0 / 2000.0);
    EXPECT_DOUBLE_EQ(wide.center_x_mm, 0.0);
    EXPECT_DOUBLE_EQ(wide.center_y_mm, 0.0);

    HudRect const tall{0.0f, 0.0f, 100.0f, 300.0f};  // tall rect, same map
    OverviewView const from_tall = fitOverviewView(tall, mapField(1000.0, 2000.0), 0.0, 0.0, 0.0);
    // w/map_width = 0.1, h/map_depth = 0.15 -> width is the limiting axis this time.
    EXPECT_DOUBLE_EQ(from_tall.pixels_per_mm, 100.0 / 1000.0);
}

TEST(FitOverviewViewTest, RangeModeUsesRectWidthOverRangeAndKeepsTheGivenCentreUnclamped) {
    HudRect const rect{10.0f, 20.0f, 200.0f, 200.0f};
    OverviewView const view =
        fitOverviewView(rect, mapField(500.0, 500.0), /*range_m=*/100.0,
                        /*center_x_mm=*/999'999.0, /*center_y_mm=*/-999'999.0);
    EXPECT_DOUBLE_EQ(view.pixels_per_mm, 200.0 / (100.0 * 1000.0));
    // Unclamped: a centre far outside the (tiny) map is kept exactly.
    EXPECT_DOUBLE_EQ(view.center_x_mm, 999'999.0);
    EXPECT_DOUBLE_EQ(view.center_y_mm, -999'999.0);
}

// -- overviewToScreen -----------------------------------------------------------

TEST(OverviewToScreenTest, CentreMapsToTheRectCentreAndYIsFlipped) {
    OverviewView view;
    view.left = 100.0f;
    view.top = 50.0f;
    view.width = 200.0f;
    view.height = 100.0f;
    view.pixels_per_mm = 0.01;
    view.center_x_mm = 500.0;
    view.center_y_mm = -300.0;

    OverviewScreenPoint const at_centre = overviewToScreen(view, 500.0, -300.0);
    EXPECT_FLOAT_EQ(at_centre.x, 200.0f);  // left + width/2
    EXPECT_FLOAT_EQ(at_centre.y, 100.0f);  // top + height/2

    // +x world -> +x screen.
    OverviewScreenPoint const dx = overviewToScreen(view, 1500.0, -300.0);
    EXPECT_FLOAT_EQ(dx.x, 210.0f);  // (1500-500)*0.01 = 10
    EXPECT_FLOAT_EQ(dx.y, 100.0f);

    // +y world -> screen UP (flipped, the north-up map convention: screen y itself still grows
    // downward, so "up" is a SMALLER y).
    OverviewScreenPoint const dy = overviewToScreen(view, 500.0, 700.0);
    EXPECT_FLOAT_EQ(dy.x, 200.0f);
    EXPECT_FLOAT_EQ(dy.y, 90.0f);  // 100 - (700-(-300))*0.01 = 100 - 10
}

// The north-up convention pinned directly: each of the four world cardinal directions maps to the
// screen direction a north-up map reader expects -- world +x (east) right, world -x (west) left,
// world +y (north) up (a SMALLER screen y), world -y (south) down (a LARGER screen y).
TEST(OverviewToScreenTest, FourCardinalWorldDirectionsMapToTheirNorthUpScreenDirections) {
    OverviewView view;
    view.left = 0.0f;
    view.top = 0.0f;
    view.width = 200.0f;
    view.height = 200.0f;
    view.pixels_per_mm = 1.0;
    view.center_x_mm = 0.0;
    view.center_y_mm = 0.0;

    OverviewScreenPoint const centre = overviewToScreen(view, 0.0, 0.0);
    OverviewScreenPoint const east = overviewToScreen(view, 100.0, 0.0);
    OverviewScreenPoint const west = overviewToScreen(view, -100.0, 0.0);
    OverviewScreenPoint const north = overviewToScreen(view, 0.0, 100.0);
    OverviewScreenPoint const south = overviewToScreen(view, 0.0, -100.0);

    EXPECT_GT(east.x, centre.x);
    EXPECT_FLOAT_EQ(east.y, centre.y);
    EXPECT_LT(west.x, centre.x);
    EXPECT_FLOAT_EQ(west.y, centre.y);
    EXPECT_FLOAT_EQ(north.x, centre.x);
    EXPECT_LT(north.y, centre.y);  // north is UP: a smaller screen y
    EXPECT_FLOAT_EQ(south.x, centre.x);
    EXPECT_GT(south.y, centre.y);  // south is DOWN: a larger screen y
}

// -- overviewSymbolScale ----------------------------------------------------------

TEST(OverviewSymbolScaleTest, ReferenceSizeGivesScaleOneBelowAndAboveClampToTheDocumentedBounds) {
    OverviewView reference;
    reference.width = k_overview_reference_px;
    reference.height = k_overview_reference_px;
    EXPECT_FLOAT_EQ(overviewSymbolScale(reference), 1.0f);

    OverviewView small;
    small.width = k_overview_reference_px / 2.0f;
    small.height = k_overview_reference_px / 2.0f;
    EXPECT_FLOAT_EQ(overviewSymbolScale(small), k_overview_symbol_scale_min);

    OverviewView large;
    large.width = k_overview_reference_px * 5.0f;
    large.height = k_overview_reference_px * 5.0f;
    EXPECT_FLOAT_EQ(overviewSymbolScale(large), k_overview_symbol_scale_max);
}

// -- overviewAgentRadiusPx ---------------------------------------------------------

namespace {
OverviewView makeViewAtScale(double pixels_per_mm) {
    OverviewView view;
    view.pixels_per_mm = pixels_per_mm;
    return view;
}
}  // namespace

TEST(OverviewAgentRadiusPxTest, WholeMapScaleIsTinySoTheReadableFloorWins) {
    // pixels_per_mm == 0 is the degenerate whole-map-with-no-extent case: the true-scale term is
    // exactly zero for every suit, so the result is exactly the floor.
    OverviewView const view = makeViewAtScale(0.0);
    float const font_size_px = 20.0f;
    float const floor_px = k_overview_em_per_font * font_size_px * 0.5f;
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        EXPECT_FLOAT_EQ(overviewAgentRadiusPx(suit, view, font_size_px), floor_px)
            << "suit " << static_cast<int>(suit);
    }
}

TEST(OverviewAgentRadiusPxTest, ZoomedInScaleGivesTheCapsulesTrueScreenRadius) {
    // At 0.05 px/mm every suit's true-scale term clears the 20 px font's 5 px floor, so the result
    // is exactly suit::describe(suit).radius * pixels_per_mm -- read from suit.hpp's own table (the
    // "one source of truth" for a suit's radius) rather than a duplicated mm literal per suit.
    double const pixels_per_mm = 0.05;
    OverviewView const view = makeViewAtScale(pixels_per_mm);
    float const font_size_px = 20.0f;
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        float const expected =
            static_cast<float>(toMillimetersF64(suit::describe(suit).radius) * pixels_per_mm);
        EXPECT_FLOAT_EQ(overviewAgentRadiusPx(suit, view, font_size_px), expected)
            << "suit " << static_cast<int>(suit);
    }
}

TEST(OverviewAgentRadiusPxTest, OrdersLightBelowMediumBelowHeavyWhenZoomedIn) {
    OverviewView const view = makeViewAtScale(0.05);
    float const light = overviewAgentRadiusPx(suit::SuitType::k_light, view, 20.0f);
    float const medium = overviewAgentRadiusPx(suit::SuitType::k_medium, view, 20.0f);
    float const heavy = overviewAgentRadiusPx(suit::SuitType::k_heavy, view, 20.0f);
    EXPECT_LT(light, medium);
    EXPECT_LT(medium, heavy);
}

TEST(OverviewAgentRadiusPxTest,
     AtTheBoundaryTrueScaleEqualsTheFloorTheResultIsThatSharedValueForEverySuit) {
    // font_size_px = 12 -> floor = 3 px; for each suit, pixels_per_mm is chosen so that suit's own
    // true-scale term lands on exactly the floor too -- the crossover the max() straddles.
    float const font_size_px = 12.0f;
    float const floor_px = k_overview_em_per_font * font_size_px * 0.5f;
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        double const suit_radius_mm = toMillimetersF64(suit::describe(suit).radius);
        OverviewView const view = makeViewAtScale(floor_px / suit_radius_mm);
        EXPECT_FLOAT_EQ(overviewAgentRadiusPx(suit, view, font_size_px), floor_px)
            << "suit " << static_cast<int>(suit);
    }
}

TEST(OverviewAgentRadiusPxTest, JustPastTheBoundaryTrueScaleOvertakesTheFloor) {
    // One tick past each suit's own crossover scale, the true-scale term is the (slightly) larger
    // one, so max() picks it over the floor -- the "as range shrinks... the disc reads at the
    // capsule's actual footprint" half of the documented behaviour, checked at the boundary rather
    // than deep in the zoomed-in class already covered by
    // ZoomedInScaleGivesTheCapsulesTrueScreenRadius.
    float const font_size_px = 12.0f;
    float const floor_px = k_overview_em_per_font * font_size_px * 0.5f;
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        double const suit_radius_mm = toMillimetersF64(suit::describe(suit).radius);
        double const crossover_pixels_per_mm = floor_px / suit_radius_mm;
        OverviewView const view = makeViewAtScale(crossover_pixels_per_mm * 1.1);
        EXPECT_GT(overviewAgentRadiusPx(suit, view, font_size_px), floor_px)
            << "suit " << static_cast<int>(suit);
    }
}

TEST(OverviewAgentRadiusPxTest, FloorScalesLinearlyWithFontSize) {
    OverviewView const view = makeViewAtScale(0.0);  // true-scale term is zero, isolating the floor
    float const at_ten = overviewAgentRadiusPx(suit::SuitType::k_light, view, 10.0f);
    float const at_twenty = overviewAgentRadiusPx(suit::SuitType::k_light, view, 20.0f);
    EXPECT_FLOAT_EQ(at_twenty, at_ten * 2.0f);
}

// -- minimapHeadingDirection --------------------------------------------------------

namespace {
OverviewAgent makeOverviewAgent(std::int16_t heading_milli_x = 0,
                                std::int16_t heading_milli_y = 0) {
    OverviewAgent agent;
    agent.heading_milli_x = heading_milli_x;
    agent.heading_milli_y = heading_milli_y;
    return agent;
}
}  // namespace

TEST(MinimapHeadingDirectionTest, YawOverrideReturnsWorldSpaceCosSinOfTheYaw) {
    OverviewAgent const agent = makeOverviewAgent();  // velocity irrelevant when yaw is set
    double const yaw = 1.0;                           // an arbitrary yaw, radians, in (0, pi/2)

    std::pair<double, double> const direction = minimapHeadingDirection(agent, yaw);

    EXPECT_NEAR(direction.first, std::cos(yaw), 1e-9);
    EXPECT_NEAR(direction.second, std::sin(yaw), 1e-9);
}

TEST(MinimapHeadingDirectionTest, YawZeroPointsAlongWorldPlusX) {
    OverviewAgent const agent = makeOverviewAgent();
    std::pair<double, double> const direction = minimapHeadingDirection(agent, 0.0);
    EXPECT_NEAR(direction.first, 1.0, 1e-9);
    EXPECT_NEAR(direction.second, 0.0, 1e-9);
}

TEST(MinimapHeadingDirectionTest, VelocityPathPassesHeadingMilliUnitsThroughUnreflected) {
    // 707/-707 milli-units approximates a unit vector at -45 degrees; the doc's "unreflected"
    // promise means neither component's sign is flipped on the way out.
    OverviewAgent const agent =
        makeOverviewAgent(/*heading_milli_x=*/707, /*heading_milli_y=*/-707);

    std::pair<double, double> const direction = minimapHeadingDirection(agent, std::nullopt);

    EXPECT_NEAR(direction.first, 0.707, 1e-9);
    EXPECT_NEAR(direction.second, -0.707, 1e-9);
}

TEST(MinimapHeadingDirectionTest, YawPathAndVelocityPathAgreeForTheSameWorldDirection) {
    double const yaw = 0.3;  // radians
    std::int16_t const heading_milli_x =
        static_cast<std::int16_t>(std::lround(1000.0 * std::cos(yaw)));
    std::int16_t const heading_milli_y =
        static_cast<std::int16_t>(std::lround(1000.0 * std::sin(yaw)));
    OverviewAgent const agent = makeOverviewAgent(heading_milli_x, heading_milli_y);

    std::pair<double, double> const from_yaw = minimapHeadingDirection(agent, yaw);
    std::pair<double, double> const from_velocity = minimapHeadingDirection(agent, std::nullopt);

    // Milli-quantization can round each component by up to 0.5/1000; a loose tolerance that still
    // catches a wrong axis or a flipped sign.
    EXPECT_NEAR(from_yaw.first, from_velocity.first, 0.002);
    EXPECT_NEAR(from_yaw.second, from_velocity.second, 0.002);
}

// A left turn (yaw increasing from world +x toward world +y) must sweep the heading tick
// COUNTER-CLOCKWISE as drawn, once its world-space direction is carried through the same
// overviewToScreen mapping the viewer's other symbols use (see minimapHeadingDirection's own
// \detail). Checked as the "visual" angle atan2(-(dy_screen), dx_screen) -- positive means
// counter-clockwise from due right, the ordinary way a human reads a turn on screen -- strictly
// increasing across a swept quarter turn.
TEST(MinimapHeadingDirectionTest, LeftTurnSweepsCounterClockwiseOnceMappedToScreen) {
    OverviewView view;
    view.left = 0.0f;
    view.top = 0.0f;
    view.width = 200.0f;
    view.height = 200.0f;
    view.pixels_per_mm = 1.0;
    view.center_x_mm = 0.0;
    view.center_y_mm = 0.0;
    OverviewScreenPoint const centre = overviewToScreen(view, 0.0, 0.0);

    OverviewAgent const agent = makeOverviewAgent();
    std::vector<double> const yaws = {0.0, 0.4, 0.9,
                                      1.4};  // a swept left turn, all within (0, pi/2)
    double last_visual_angle = -1e9;
    for (double const yaw : yaws) {
        std::pair<double, double> const dir = minimapHeadingDirection(agent, yaw);
        // Scaled to an explicit world offset so overviewToScreen has a real distance to map.
        OverviewScreenPoint const p = overviewToScreen(view, dir.first * 100.0, dir.second * 100.0);
        double const visual_angle =
            std::atan2(-(static_cast<double>(p.y) - centre.y), static_cast<double>(p.x) - centre.x);
        EXPECT_GT(visual_angle, last_visual_angle) << "yaw=" << yaw;
        last_visual_angle = visual_angle;
    }
}

// -- minimapViewerHeadingYaw -------------------------------------------------------

TEST(MinimapViewerHeadingYawTest, OwnHeadingWinsOverAFollowedViewYaw) {
    std::optional<double> const yaw =
        minimapViewerHeadingYaw(0.7, std::optional<std::uint16_t>(16384));
    ASSERT_TRUE(yaw.has_value());
    EXPECT_DOUBLE_EQ(*yaw, 0.7);
}

TEST(MinimapViewerHeadingYawTest, OnlyOwnHeadingReturnsIt) {
    std::optional<double> const yaw = minimapViewerHeadingYaw(-1.2, std::nullopt);
    ASSERT_TRUE(yaw.has_value());
    EXPECT_DOUBLE_EQ(*yaw, -1.2);
}

TEST(MinimapViewerHeadingYawTest, OnlyFollowedViewYawReturnsItsWorldYaw) {
    std::uint16_t const quantum = 12345;
    std::optional<double> const yaw = minimapViewerHeadingYaw(std::nullopt, quantum);
    ASSERT_TRUE(yaw.has_value());
    EXPECT_DOUBLE_EQ(*yaw, yawFromQuantum(quantum));
}

TEST(MinimapViewerHeadingYawTest, NeitherSetLeavesTheVelocityHeading) {
    EXPECT_FALSE(minimapViewerHeadingYaw(std::nullopt, std::nullopt).has_value());
}

TEST(MinimapViewerHeadingYawTest, FollowedQuantumBoundariesMapToZeroQuarterTurnAndJustBelowFull) {
    std::optional<double> const zero = minimapViewerHeadingYaw(std::nullopt, std::uint16_t{0});
    std::optional<double> const quarter =
        minimapViewerHeadingYaw(std::nullopt, std::uint16_t{16384});
    std::optional<double> const top = minimapViewerHeadingYaw(std::nullopt, std::uint16_t{65535});
    ASSERT_TRUE(zero.has_value());
    ASSERT_TRUE(quarter.has_value());
    ASSERT_TRUE(top.has_value());
    EXPECT_DOUBLE_EQ(*zero, 0.0);
    EXPECT_NEAR(*quarter, std::numbers::pi / 2.0, 1e-9);
    EXPECT_LT(*top, 2.0 * std::numbers::pi);
    EXPECT_GT(*top, 2.0 * std::numbers::pi - 1e-3);  // within one quantum (2 pi / 65536)
}

TEST(MinimapViewerHeadingYawTest, FollowedQuarterTurnTicksTowardWorldPlusY) {
    OverviewAgent const agent = makeOverviewAgent(/*heading_milli_x=*/1000);  // velocity along +x
    std::pair<double, double> const direction =
        minimapHeadingDirection(agent, minimapViewerHeadingYaw(std::nullopt, std::uint16_t{16384}));
    EXPECT_NEAR(direction.first, 0.0, 1e-9);
    EXPECT_NEAR(direction.second, 1.0, 1e-9);
}

// -- overviewSuitGlyph -----------------------------------------------------------

TEST(OverviewSuitGlyphTest, LightIsADotWithNoSegmentsAtRadiusPxUngrown) {
    OverviewSuitGlyph const glyph = overviewSuitGlyph(suit::SuitType::k_light, 10.0f, 1.0f);
    EXPECT_TRUE(glyph.has_dot);
    EXPECT_EQ(glyph.segment_count, 0);
    EXPECT_FLOAT_EQ(glyph.dot_radius_px, k_overview_glyph_extent * 10.0f * 0.5f);
    EXPECT_FLOAT_EQ(glyph.disc_radius_px, 10.0f);
    EXPECT_FALSE(glyph.disc_grown);
}

TEST(OverviewSuitGlyphTest, LightDotScalesWithRadiusPxAboveItsOwnFloor) {
    // Above the light suit's own min-dot-radius floor (see the next test): the untouched formula,
    // unaffected by the floor -- this radius_px (8) is already comfortably above the ~6.67 px
    // crossover so this is really the same case as the *Ungrown* test above, pinned at a
    // second radius_px to show the formula holds generally, not only at exactly 10.
    OverviewSuitGlyph const glyph = overviewSuitGlyph(suit::SuitType::k_light, 8.0f, 1.0f);
    EXPECT_TRUE(glyph.has_dot);
    EXPECT_FLOAT_EQ(glyph.dot_radius_px, k_overview_glyph_extent * 8.0f * 0.5f);
    EXPECT_FLOAT_EQ(glyph.disc_radius_px, 8.0f);
    EXPECT_FALSE(glyph.disc_grown);
}

// Below k_overview_light_dot_min_px's own crossover radius (~6.67 px -- k_overview_light_dot_min_px
// / (k_overview_glyph_extent / 2)), a light dot sized by the naive `k_overview_glyph_extent *
// radius_px / 2` formula alone would render under 2 px radius, too small to fill solid -- the disc
// (and so the dot inside it) grows to hold a dot of exactly k_overview_light_dot_min_px instead,
// the same "grow the disc rather than shrink the glyph" pattern medium/heavy already use for their
// own legibility floors.

TEST(OverviewSuitGlyphTest, LightBelowItsOwnFloorGrowsTheDiscToKeepTheDotAtLeastTheMinimum) {
    OverviewSuitGlyph const glyph = overviewSuitGlyph(suit::SuitType::k_light, 2.625f, 0.75f);
    EXPECT_TRUE(glyph.has_dot);
    EXPECT_TRUE(glyph.disc_grown);
    EXPECT_FLOAT_EQ(glyph.dot_radius_px, k_overview_light_dot_min_px);
    float const expected_disc_r = k_overview_light_dot_min_px / (k_overview_glyph_extent * 0.5f);
    EXPECT_FLOAT_EQ(glyph.disc_radius_px, expected_disc_r);
    EXPECT_GT(glyph.disc_radius_px, 2.625f);
}

TEST(OverviewSuitGlyphTest, LightAtExactlyItsOwnCrossoverIsNotGrown) {
    // The boundary itself: radius_px already gives exactly k_overview_light_dot_min_px, so the
    // disc must NOT grow past it (disc_grown uses a strict `>`, matching medium/heavy's own
    // convention) -- this is the continuity point either side of which the two tests above and
    // below sit, so appearance does not jump crossing it.
    float const crossover_r = k_overview_light_dot_min_px / (k_overview_glyph_extent * 0.5f);
    OverviewSuitGlyph const glyph = overviewSuitGlyph(suit::SuitType::k_light, crossover_r, 1.0f);
    EXPECT_FALSE(glyph.disc_grown);
    EXPECT_FLOAT_EQ(glyph.dot_radius_px, k_overview_light_dot_min_px);
    EXPECT_FLOAT_EQ(glyph.disc_radius_px, crossover_r);
}

TEST(OverviewSuitGlyphTest, LightDotScalesWithRadiusPxAtALargeRadius) {
    OverviewSuitGlyph const glyph = overviewSuitGlyph(suit::SuitType::k_light, 50.0f, 1.0f);
    EXPECT_TRUE(glyph.has_dot);
    EXPECT_FLOAT_EQ(glyph.dot_radius_px, k_overview_glyph_extent * 50.0f * 0.5f);
    EXPECT_FLOAT_EQ(glyph.disc_radius_px, 50.0f);
    EXPECT_FALSE(glyph.disc_grown);
}

TEST(OverviewSuitGlyphTest, MediumIsOneVerticalSegmentAtScaledThickness) {
    OverviewSuitGlyph const glyph = overviewSuitGlyph(suit::SuitType::k_medium, 10.0f, 2.0f);
    EXPECT_FALSE(glyph.has_dot);
    ASSERT_EQ(glyph.segment_count, 1);
    EXPECT_FLOAT_EQ(glyph.segments[0].from.x, 0.0f);
    EXPECT_FLOAT_EQ(glyph.segments[0].to.x, 0.0f);
    EXPECT_FLOAT_EQ(glyph.segments[0].from.y, -glyph.segments[0].to.y);
    EXPECT_FLOAT_EQ(glyph.segments[0].thickness_px, k_overview_glyph_line_px * 2.0f);
}

TEST(OverviewSuitGlyphTest, HeavyIsTwoHorizontalSegmentsAtScaledThickness) {
    OverviewSuitGlyph const glyph = overviewSuitGlyph(suit::SuitType::k_heavy, 10.0f, 2.0f);
    EXPECT_FALSE(glyph.has_dot);
    ASSERT_EQ(glyph.segment_count, 2);
    for (int i = 0; i < 2; ++i) {
        EXPECT_FLOAT_EQ(glyph.segments[i].from.y, glyph.segments[i].to.y);
        EXPECT_FLOAT_EQ(glyph.segments[i].from.x, -glyph.segments[i].to.x);
        EXPECT_FLOAT_EQ(glyph.segments[i].thickness_px, k_overview_heavy_bar_px * 2.0f);
    }
    EXPECT_FLOAT_EQ(glyph.segments[0].from.y, -glyph.segments[1].from.y);
}

TEST(OverviewSuitGlyphTest, ScaleDoublesThicknessesNotExtents) {
    OverviewSuitGlyph const at_one = overviewSuitGlyph(suit::SuitType::k_heavy, 10.0f, 1.0f);
    OverviewSuitGlyph const at_two = overviewSuitGlyph(suit::SuitType::k_heavy, 10.0f, 2.0f);
    EXPECT_FLOAT_EQ(at_two.segments[0].thickness_px, at_one.segments[0].thickness_px * 2.0f);
    EXPECT_FLOAT_EQ(at_two.segments[0].from.x, at_one.segments[0].from.x);
}

// At a radius/scale below the shipped minimap's own floor, medium/heavy bars must still clear their
// documented screen-space minimums, growing the disc rather than shrinking below them. Light has
// its own floor to the same effect -- see the
// LightBelowItsOwnFloorGrowsTheDiscToKeepTheDotAtLeastTheMinimum test above.

TEST(OverviewSuitGlyphTest, HeavyAtTheSmallestShippedSizeKeepsBothBarsAtLeastTwoPxThickAndApart) {
    OverviewSuitGlyph const glyph = overviewSuitGlyph(suit::SuitType::k_heavy, 4.125f, 0.75f);
    EXPECT_TRUE(glyph.disc_grown);
    for (OverviewGlyphSegment const& segment : glyph.segments) {
        EXPECT_GE(segment.thickness_px, k_overview_glyph_min_bar_thickness_px);
    }
    float const gap =
        (glyph.segments[1].from.y - glyph.segments[0].from.y) - glyph.segments[0].thickness_px;
    EXPECT_GE(gap, k_overview_glyph_min_bar_gap_px);
}

TEST(OverviewSuitGlyphTest, ADiscLargeEnoughAlreadyIsNotGrown) {
    OverviewSuitGlyph const glyph = overviewSuitGlyph(suit::SuitType::k_heavy, 20.0f, 1.0f);
    EXPECT_FALSE(glyph.disc_grown);
    EXPECT_FLOAT_EQ(glyph.disc_radius_px, 20.0f);
}

// -- overviewGlyphRingPx -----------------------------------------------------------

TEST(OverviewGlyphRingPxTest, UngrownDiscScalesTheRingNormally) {
    OverviewSuitGlyph const glyph = overviewSuitGlyph(suit::SuitType::k_heavy, 20.0f, 1.0f);
    ASSERT_FALSE(glyph.disc_grown);
    EXPECT_FLOAT_EQ(overviewGlyphRingPx(glyph, k_overview_team_ring_px, 2.0f),
                    k_overview_team_ring_px * 2.0f);
}

TEST(OverviewGlyphRingPxTest, GrownDiscClampsTheRingToTheMinimum) {
    OverviewSuitGlyph const glyph = overviewSuitGlyph(suit::SuitType::k_heavy, 4.125f, 0.75f);
    ASSERT_TRUE(glyph.disc_grown);
    EXPECT_FLOAT_EQ(overviewGlyphRingPx(glyph, k_overview_team_ring_px, 0.75f),
                    k_overview_glyph_min_ring_px);
}

// The light suit's own grown-disc case (its dot floored, see
// OverviewSuitGlyphTest.LightBelowItsOwnFloorGrowsTheDiscToKeepTheDotAtLeastTheMinimum) must thin
// its ring exactly the same way medium/heavy already do, so the ring drawn at the shipped 180 px
// minimap's readable-em floor does not overdraw the larger dot.
TEST(OverviewGlyphRingPxTest, LightGrownDiscClampsTheRingToTheMinimum) {
    OverviewSuitGlyph const glyph = overviewSuitGlyph(suit::SuitType::k_light, 3.25f, 1.0f);
    ASSERT_TRUE(glyph.disc_grown);
    EXPECT_FLOAT_EQ(overviewGlyphRingPx(glyph, k_overview_team_ring_px, 1.0f),
                    k_overview_glyph_min_ring_px);
}

// -- overviewFlagSymbol -----------------------------------------------------------

TEST(OverviewFlagSymbolTest, PoleTopIsHeightAboveBase) {
    OverviewScreenPoint const base{5.0f, 20.0f};
    OverviewFlagSymbol const symbol = overviewFlagSymbol(base, 12.0f);
    EXPECT_FLOAT_EQ(symbol.pole_top.x, base.x);
    EXPECT_FLOAT_EQ(symbol.pole_top.y, base.y - 12.0f);
}

TEST(OverviewFlagSymbolTest, PennantFirstPointIsThePoleTop) {
    OverviewScreenPoint const base{0.0f, 0.0f};
    OverviewFlagSymbol const symbol = overviewFlagSymbol(base, 12.0f);
    EXPECT_FLOAT_EQ(symbol.pennant[0].x, symbol.pole_top.x);
    EXPECT_FLOAT_EQ(symbol.pennant[0].y, symbol.pole_top.y);
}

TEST(OverviewFlagSymbolTest, TipIsRightOfAndBelowTheTop) {
    OverviewScreenPoint const base{0.0f, 0.0f};
    OverviewFlagSymbol const symbol = overviewFlagSymbol(base, 12.0f);
    EXPECT_GT(symbol.pennant[1].x, symbol.pole_top.x);
    EXPECT_GT(symbol.pennant[1].y, symbol.pole_top.y);
}

TEST(OverviewFlagSymbolTest, AttachPointIsOnThePoleAtHalfHeight) {
    OverviewScreenPoint const base{0.0f, 0.0f};
    OverviewFlagSymbol const symbol = overviewFlagSymbol(base, 12.0f);
    EXPECT_FLOAT_EQ(symbol.pennant[2].x, symbol.pole_top.x);
    EXPECT_FLOAT_EQ(symbol.pennant[2].y, symbol.pole_top.y + 6.0f);
}

// -- minimapFovRays -------------------------------------------------------------

struct FovCase {
    double heading_x;
    double heading_y;
    double fov_deg;
};

std::vector<FovCase> fovCases() {
    double const d = 1.0 / std::sqrt(2.0);
    std::vector<FovCase> cases;
    for (auto const& [hx, hy] : std::vector<std::pair<double, double>>{{1, 0}, {0, 1}, {d, d}}) {
        for (double fov : {60.0, 90.0, 110.0}) cases.push_back({hx, hy, fov});
    }
    return cases;
}

double length(OverviewScreenPoint p) { return std::hypot(p.x, p.y); }

// A ray's direction back in world terms (screen y down -> world y up).
std::pair<double, double> worldDirection(MinimapFovRay const& ray) {
    double const dx = ray.to.x - ray.from.x;
    double const dy = -(ray.to.y - ray.from.y);
    double const len = std::hypot(dx, dy);
    return {dx / len, dy / len};
}

constexpr double k_pi = 3.14159265358979323846;

TEST(MinimapFovRaysTest, RaysSpanInnerToOuterRadius) {
    for (FovCase const& c : fovCases()) {
        auto const rays = minimapFovRays(c.heading_x, c.heading_y, c.fov_deg, 5.0f, 20.0f);
        for (MinimapFovRay const& ray : rays) {
            EXPECT_NEAR(length(ray.from), 5.0, 1e-3);
            EXPECT_NEAR(length(ray.to), 20.0, 1e-3);
        }
    }
}

TEST(MinimapFovRaysTest, AngleBetweenRaysIsTheFov) {
    for (FovCase const& c : fovCases()) {
        auto const rays = minimapFovRays(c.heading_x, c.heading_y, c.fov_deg, 5.0f, 20.0f);
        auto const [ax, ay] = worldDirection(rays[0]);
        auto const [bx, by] = worldDirection(rays[1]);
        double const angle_deg = std::acos(ax * bx + ay * by) * 180.0 / k_pi;
        EXPECT_NEAR(angle_deg, c.fov_deg, 1e-3);
    }
}

TEST(MinimapFovRaysTest, BisectorUnflippedIsTheHeading) {
    for (FovCase const& c : fovCases()) {
        auto const rays = minimapFovRays(c.heading_x, c.heading_y, c.fov_deg, 5.0f, 20.0f);
        auto const [ax, ay] = worldDirection(rays[0]);
        auto const [bx, by] = worldDirection(rays[1]);
        double const len = std::hypot(ax + bx, ay + by);
        EXPECT_NEAR((ax + bx) / len, c.heading_x, 1e-5);
        EXPECT_NEAR((ay + by) / len, c.heading_y, 1e-5);
    }
}

TEST(MinimapFovRaysTest, FirstRayIsTheLeftEdgeCounterClockwiseOfTheHeading) {
    for (FovCase const& c : fovCases()) {
        auto const rays = minimapFovRays(c.heading_x, c.heading_y, c.fov_deg, 5.0f, 20.0f);
        auto const [ax, ay] = worldDirection(rays[0]);
        auto const [bx, by] = worldDirection(rays[1]);
        EXPECT_GT(c.heading_x * ay - c.heading_y * ax, 0.0);
        EXPECT_LT(c.heading_x * by - c.heading_y * bx, 0.0);
    }
}

TEST(MinimapFovRaysTest, ZeroInnerRadiusStartsBothRaysAtTheCentre) {
    auto const rays = minimapFovRays(0.0, 1.0, 90.0, 0.0f, 20.0f);
    for (MinimapFovRay const& ray : rays) {
        EXPECT_NEAR(length(ray.from), 0.0, 1e-6);
        EXPECT_NEAR(length(ray.to), 20.0, 1e-3);
    }
}

// -- minimapFovAlpha ---------------------------------------------------------------------------

TEST(MinimapFovAlphaTest, AtTheEgoRayIsOpaqueAndFillIsItsNearAlpha) {
    FovAlpha const a = minimapFovAlpha(0.0);
    EXPECT_FLOAT_EQ(a.ray, 1.0f);
    EXPECT_FLOAT_EQ(a.fill, k_fov_fill_near_alpha);
}

TEST(MinimapFovAlphaTest, AtTheOuterEndRayIsItsFarAlphaAndFillIsZero) {
    FovAlpha const a = minimapFovAlpha(1.0);
    EXPECT_FLOAT_EQ(a.ray, k_fov_ray_far_alpha);
    EXPECT_FLOAT_EQ(a.fill, 0.0f);
}

TEST(MinimapFovAlphaTest, OutOfRangeFractionsClampToTheEnds) {
    for (double below : {-0.001, -1.0, -100.0}) {
        EXPECT_FLOAT_EQ(minimapFovAlpha(below).ray, minimapFovAlpha(0.0).ray) << below;
        EXPECT_FLOAT_EQ(minimapFovAlpha(below).fill, minimapFovAlpha(0.0).fill) << below;
    }
    for (double above : {1.001, 2.0, 100.0}) {
        EXPECT_FLOAT_EQ(minimapFovAlpha(above).ray, minimapFovAlpha(1.0).ray) << above;
        EXPECT_FLOAT_EQ(minimapFovAlpha(above).fill, minimapFovAlpha(1.0).fill) << above;
    }
}

TEST(MinimapFovAlphaTest, BothFadeOutwardAndTheRayStaysAtLeastThreeTimesTheFill) {
    FovAlpha previous = minimapFovAlpha(0.0);
    for (int i = 0; i <= 100; ++i) {
        double const f = i / 100.0;
        FovAlpha const a = minimapFovAlpha(f);
        EXPECT_LE(a.ray, previous.ray) << f;
        EXPECT_LE(a.fill, previous.fill) << f;
        EXPECT_GE(a.ray, 3.0f * a.fill) << f;
        previous = a;
    }
}

// -- minimapDrawRect -----------------------------------------------------------

constexpr float k_mm_vw = 1280.0f;
constexpr float k_mm_vh = 720.0f;

// A minimap element of `w` x `h` placed at `pivot` (anchored at the same screen reference).
HudElement minimapAt(HudAnchor pivot, float w, float h, float range_m = 0.0f) {
    HudElement e;
    e.type = HudElementType::k_minimap;
    e.anchor = pivot;
    e.pivot = pivot;
    e.offset_x =
        pivot == HudAnchor::k_bottom_right ? -8.0f : (pivot == HudAnchor::k_center ? 0.0f : 8.0f);
    e.offset_y = e.offset_x;
    e.width = w;
    e.height = h;
    e.range_m = range_m;
    return e;
}

constexpr std::array<HudAnchor, 3> k_pivots{HudAnchor::k_top_left, HudAnchor::k_center,
                                            HudAnchor::k_bottom_right};

float pivotFraction(HudAnchor p) {
    return p == HudAnchor::k_top_left ? 0.0f : (p == HudAnchor::k_center ? 0.5f : 1.0f);
}

enum class Bound { k_width, k_height };

void expectFitted(HudElement const& e, double map_w, double map_d, Bound bound) {
    HudRect const r = resolveHudRect(e, k_mm_vw, k_mm_vh, 0, 0);
    HudRect const d = minimapDrawRect(e, k_mm_vw, k_mm_vh, mapField(map_w, map_d));
    float const f = pivotFraction(e.pivot);
    EXPECT_NEAR(d.w / d.h, map_w / map_d, 1e-4 * map_w / map_d);
    if (bound == Bound::k_width) {
        EXPECT_EQ(d.w, r.w);
        EXPECT_LE(d.h, r.h + 1e-3f);
    } else {
        EXPECT_EQ(d.h, r.h);
        EXPECT_LE(d.w, r.w + 1e-3f);
    }
    EXPECT_GE(d.x, r.x - 1e-3f);
    EXPECT_GE(d.y, r.y - 1e-3f);
    EXPECT_LE(d.x + d.w, r.x + r.w + 1e-3f);
    EXPECT_LE(d.y + d.h, r.y + r.h + 1e-3f);
    EXPECT_NEAR(d.x + f * d.w, r.x + f * r.w, 1e-3f);
    EXPECT_NEAR(d.y + f * d.h, r.y + f * r.h, 1e-3f);
}

void expectEqualsR(HudElement const& e, double map_w, double map_d, float tol) {
    HudRect const r = resolveHudRect(e, k_mm_vw, k_mm_vh, 0, 0);
    HudRect const d = minimapDrawRect(e, k_mm_vw, k_mm_vh, mapField(map_w, map_d));
    EXPECT_NEAR(d.x, r.x, tol);
    EXPECT_NEAR(d.y, r.y, tol);
    EXPECT_NEAR(d.w, r.w, tol);
    EXPECT_NEAR(d.h, r.h, tol);
}

TEST(MinimapDrawRectTest, AWideMapIsWidthBoundAtEveryPivot) {
    for (HudAnchor const p : k_pivots) {
        SCOPED_TRACE(static_cast<int>(p));
        expectFitted(minimapAt(p, 180, 180), 400'000.0, 100'000.0, Bound::k_width);
    }
}

TEST(MinimapDrawRectTest, ATallMapIsHeightBoundAtEveryPivot) {
    for (HudAnchor const p : k_pivots) {
        SCOPED_TRACE(static_cast<int>(p));
        expectFitted(minimapAt(p, 180, 180), 100'000.0, 250'000.0, Bound::k_height);
    }
}

TEST(MinimapDrawRectTest, ASquareMapInASquareElementIsTheElementRect) {
    for (HudAnchor const p : k_pivots) {
        SCOPED_TRACE(static_cast<int>(p));
        expectEqualsR(minimapAt(p, 180, 180), 200'000.0, 200'000.0, 0.0f);
    }
}

TEST(MinimapDrawRectTest, ASquareMapInAWideElementIsHeightBoundAndSquare) {
    for (HudAnchor const p : k_pivots) {
        SCOPED_TRACE(static_cast<int>(p));
        expectFitted(minimapAt(p, 240, 160), 200'000.0, 200'000.0, Bound::k_height);
    }
}

TEST(MinimapDrawRectTest, ARangeViewIsTheElementRectForAnyAspect) {
    for (HudAnchor const p : k_pivots) {
        SCOPED_TRACE(static_cast<int>(p));
        for (auto const [mw, md] :
             {std::pair{400'000.0, 100'000.0}, std::pair{100'000.0, 250'000.0},
              std::pair{200'000.0, 200'000.0}}) {
            expectEqualsR(minimapAt(p, 240, 160, 50.0f), mw, md, 0.0f);
        }
    }
}

// The element is 3:2; a map aspect one float step either side of it gives (nearly) the element.
TEST(MinimapDrawRectTest, AnAspectOneFloatStepFromTheElementsGivesTheElementRect) {
    float const aspect = 240.0f / 160.0f;
    for (HudAnchor const p : k_pivots) {
        SCOPED_TRACE(static_cast<int>(p));
        for (float const a : {std::nextafter(aspect, 0.0f), std::nextafter(aspect, 10.0f)}) {
            expectEqualsR(minimapAt(p, 240, 160), static_cast<double>(a) * 100'000.0, 100'000.0,
                          1e-3f);
        }
    }
}

}  // namespace
}  // namespace unbound::render
