/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/minimap_layout.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "src/unbound/overview/overview.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/suit.hpp"

// The pure fit/projection/symbol-size math behind the `minimap` HUD element: minimapFrame's
// north-up and heading-up frames, overviewToScreen's affine mapping, overviewSymbolScale's clamp
// and overviewAgentRadiusPx's readable-floor-vs-true-scale max().
namespace unbound::render {
namespace {

// The centred rectangle field of a map of `w` x `d` mm (the map extent).
PlayBoundsMm mapField(double w, double d) {
    return PlayBoundsMm{-w / 2.0, w / 2.0, -d / 2.0, d / 2.0};
}

// An unrotated view of `rect` at `pixels_per_mm`, centred on (`cx`, `cy`).
OverviewView viewOf(HudRect const& rect, double pixels_per_mm, double cx, double cy) {
    OverviewView v;
    v.left = rect.x;
    v.top = rect.y;
    v.width = rect.w;
    v.height = rect.h;
    v.pixels_per_mm = pixels_per_mm;
    v.center_x_mm = cx;
    v.center_y_mm = cy;
    return v;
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

// -- minimapFrame rect ---------------------------------------------------------

constexpr float k_mm_vw = 1280.0f;
constexpr float k_mm_vh = 720.0f;

// A minimap element of `w` x `h` placed at `pivot` (anchored at the same screen reference).
HudElement minimapAt(HudAnchor pivot, float w, float h, float range_m = k_minimap_default_range_m) {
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
    HudRect const d = minimapFrame(e, k_mm_vw, k_mm_vh, mapField(map_w, map_d), std::nullopt).rect;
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

void expectEqualsR(HudElement const& e, double map_w, double map_d, float tol,
                   std::optional<MinimapViewer> const& viewer = std::nullopt) {
    HudRect const r = resolveHudRect(e, k_mm_vw, k_mm_vh, 0, 0);
    HudRect const d = minimapFrame(e, k_mm_vw, k_mm_vh, mapField(map_w, map_d), viewer).rect;
    EXPECT_NEAR(d.x, r.x, tol);
    EXPECT_NEAR(d.y, r.y, tol);
    EXPECT_NEAR(d.w, r.w, tol);
    EXPECT_NEAR(d.h, r.h, tol);
}

TEST(MinimapFrameRectTest, AWideMapIsWidthBoundAtEveryPivot) {
    for (HudAnchor const p : k_pivots) {
        SCOPED_TRACE(static_cast<int>(p));
        expectFitted(minimapAt(p, 180, 180), 400'000.0, 100'000.0, Bound::k_width);
    }
}

TEST(MinimapFrameRectTest, ATallMapIsHeightBoundAtEveryPivot) {
    for (HudAnchor const p : k_pivots) {
        SCOPED_TRACE(static_cast<int>(p));
        expectFitted(minimapAt(p, 180, 180), 100'000.0, 250'000.0, Bound::k_height);
    }
}

TEST(MinimapFrameRectTest, ASquareMapInASquareElementIsTheElementRect) {
    for (HudAnchor const p : k_pivots) {
        SCOPED_TRACE(static_cast<int>(p));
        expectEqualsR(minimapAt(p, 180, 180), 200'000.0, 200'000.0, 0.0f);
    }
}

TEST(MinimapFrameRectTest, ASquareMapInAWideElementIsHeightBoundAndSquare) {
    for (HudAnchor const p : k_pivots) {
        SCOPED_TRACE(static_cast<int>(p));
        expectFitted(minimapAt(p, 240, 160), 200'000.0, 200'000.0, Bound::k_height);
    }
}

TEST(MinimapFrameRectTest, AHeadingUpViewIsTheElementRectForAnyAspect) {
    for (HudAnchor const p : k_pivots) {
        SCOPED_TRACE(static_cast<int>(p));
        for (auto const [mw, md] :
             {std::pair{400'000.0, 100'000.0}, std::pair{100'000.0, 250'000.0},
              std::pair{200'000.0, 200'000.0}}) {
            HudElement e = minimapAt(p, 240, 160, 50.0f);
            e.heading_up = true;
            expectEqualsR(e, mw, md, 0.0f, MinimapViewer{0.0, 0.0, 0.3});
        }
    }
}

// The element is 3:2; a map aspect one float step either side of it gives (nearly) the element.
TEST(MinimapFrameRectTest, AnAspectOneFloatStepFromTheElementsGivesTheElementRect) {
    float const aspect = 240.0f / 160.0f;
    for (HudAnchor const p : k_pivots) {
        SCOPED_TRACE(static_cast<int>(p));
        for (float const a : {std::nextafter(aspect, 0.0f), std::nextafter(aspect, 10.0f)}) {
            expectEqualsR(minimapAt(p, 240, 160), static_cast<double>(a) * 100'000.0, 100'000.0,
                          1e-3f);
        }
    }
}

// -- play field: minimapField / minimapFrame.round ---------------------------------

PlayBoundsMm rectField(double x0, double x1, double y0, double y1) {
    return PlayBoundsMm{x0, x1, y0, y1};
}

HudElement minimapElement(float w, float h, float range_m, HudAnchor pivot) {
    HudElement e;
    e.type = HudElementType::k_minimap;
    e.anchor = HudAnchor::k_top_left;
    e.pivot = pivot;
    e.offset_x = 40.0f;
    e.offset_y = 30.0f;
    e.width = w;
    e.height = h;
    e.range_m = range_m;
    return e;
}

double shoelace(std::span<OverviewScreenPoint const> poly) {
    double sum = 0.0;
    for (std::size_t i = 0; i < poly.size(); ++i) {
        OverviewScreenPoint const a = poly[i];
        OverviewScreenPoint const b = poly[(i + 1) % poly.size()];
        sum += static_cast<double>(a.x) * b.y - static_cast<double>(b.x) * a.y;
    }
    return sum;
}

double polyArea(std::span<OverviewScreenPoint const> poly) {
    return std::abs(shoelace(poly)) / 2.0;
}

// Clockwise on screen (y down): positive shoelace.
std::vector<OverviewScreenPoint> square(float x0, float y0, float x1, float y1) {
    return {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
}

bool samePoint(OverviewScreenPoint a, OverviewScreenPoint b) {
    return std::abs(a.x - b.x) < 1e-4f && std::abs(a.y - b.y) < 1e-4f;
}

TEST(MinimapFieldTest, ASetPlayFieldIsReturnedUnchanged) {
    for (PlayBoundsMm const& f :
         {rectField(-500.0, 500.0, -300.0, 300.0), circleBounds(1000.0, -2000.0, 50'000.0),
          rectField(-1000.0, 3000.0, 500.0, 1500.0)}) {
        EXPECT_EQ(minimapField(f, 999'000.0, 777'000.0), f);
    }
}

TEST(MinimapFieldTest, NoPlayFieldGivesTheCentredMapExtent) {
    EXPECT_EQ(minimapField(std::nullopt, 4000.0, 4000.0),
              rectField(-2000.0, 2000.0, -2000.0, 2000.0));
    EXPECT_EQ(minimapField(std::nullopt, 6000.0, 2000.0),
              rectField(-3000.0, 3000.0, -1000.0, 1000.0));
}

bool frameRound(HudElement const& e, PlayBoundsMm const& field,
                std::optional<MinimapViewer> const& viewer) {
    return minimapFrame(e, 1280, 720, field, viewer).round;
}

TEST(MinimapFrameRoundTest, CircleFieldAtTheDefaultRangeIsRound) {
    PlayBoundsMm const c = circleBounds(0.0, 0.0, 1'000'000.0);
    HudElement const e = minimapElement(200, 200, k_minimap_default_range_m, HudAnchor::k_top_left);
    EXPECT_TRUE(frameRound(e, c, std::nullopt));
    EXPECT_TRUE(frameRound(e, c, MinimapViewer{0.0, 0.0, std::nullopt}));
}

TEST(MinimapFrameRoundTest, ZoomedInHeadingUpOrARectangleFieldIsNotRound) {
    PlayBoundsMm const c = circleBounds(0.0, 0.0, 1'000'000.0);
    PlayBoundsMm const r = rectField(-10.0, 10.0, -10.0, 10.0);
    EXPECT_FALSE(frameRound(minimapElement(200, 200, 50.0f, HudAnchor::k_top_left), c,
                            MinimapViewer{0.0, 0.0, std::nullopt}));
    HudElement up = minimapElement(200, 200, k_minimap_default_range_m, HudAnchor::k_top_left);
    up.heading_up = true;
    EXPECT_FALSE(frameRound(up, c, MinimapViewer{0.0, 0.0, 0.0}));
    for (float range : {0.001f, 50.0f, k_minimap_default_range_m}) {
        EXPECT_FALSE(frameRound(minimapElement(200, 200, range, HudAnchor::k_top_left), r,
                                MinimapViewer{0.0, 0.0, std::nullopt}));
    }
}

// -- minimapFrame over a field ---------------------------------------------------------------

TEST(MinimapFrameFieldTest, OffCentreRectangleFieldIsCentredAndTouchesTheLimitingEdges) {
    PlayBoundsMm const f = rectField(-1000.0, 3000.0, 500.0, 1500.0);
    HudElement const e = minimapElement(300, 200, k_minimap_default_range_m, HudAnchor::k_top_left);
    MinimapFrame const frame = minimapFrame(e, 1280, 720, f, MinimapViewer{77.0, 888.0, 0.5});
    HudRect const& rect = frame.rect;
    EXPECT_DOUBLE_EQ(frame.view.center_x_mm, 1000.0);
    EXPECT_DOUBLE_EQ(frame.view.center_y_mm, 1000.0);
    EXPECT_DOUBLE_EQ(frame.view.rotation_rad, 0.0);
    OverviewScreenPoint const tl = overviewToScreen(frame.view, f.min_x_mm, f.max_y_mm);
    OverviewScreenPoint const br = overviewToScreen(frame.view, f.max_x_mm, f.min_y_mm);
    EXPECT_NEAR(tl.x, rect.x, 1e-3);
    EXPECT_NEAR(br.x, rect.x + rect.w, 1e-3);
    EXPECT_NEAR(tl.y, rect.y, 1e-3);
    EXPECT_NEAR(br.y, rect.y + rect.h, 1e-3);
}

TEST(MinimapFrameFieldTest, CircleFieldFitsTheDiameterAndCentresOnTheCircle) {
    HudElement const e = minimapElement(300, 200, k_minimap_default_range_m, HudAnchor::k_top_left);
    MinimapFrame const frame =
        minimapFrame(e, 1280, 720, circleBounds(5000.0, -3000.0, 1000.0), std::nullopt);
    EXPECT_DOUBLE_EQ(frame.view.pixels_per_mm, 200.0 / 2000.0);
    EXPECT_DOUBLE_EQ(frame.view.center_x_mm, 5000.0);
    EXPECT_DOUBLE_EQ(frame.view.center_y_mm, -3000.0);
    EXPECT_TRUE(frame.round);
}

TEST(MinimapFrameFieldTest, ASmallRangeCentresOnTheViewerAndReachesRangeToTheNearerEdge) {
    PlayBoundsMm const f = rectField(-500'000.0, 500'000.0, -500'000.0, 500'000.0);
    HudElement const e = minimapElement(300, 300, 100.0f, HudAnchor::k_top_left);
    MinimapFrame const frame = minimapFrame(e, 1280, 720, f, MinimapViewer{1000.0, -2000.0, {}});
    EXPECT_DOUBLE_EQ(frame.view.center_x_mm, 1000.0);
    EXPECT_DOUBLE_EQ(frame.view.center_y_mm, -2000.0);
    EXPECT_NEAR(std::min(frame.rect.w, frame.rect.h) / 2.0 / frame.view.pixels_per_mm, 100'000.0,
                1e-3);
    EXPECT_FALSE(frame.round);
}

// -- minimapFrame's rect -------------------------------------------------------------------

TEST(MinimapFrameFieldRectTest, HeadingUpIsTheElementRectForAnyField) {
    HudElement e = minimapElement(300, 200, 80.0f, HudAnchor::k_center);
    e.heading_up = true;
    HudRect const r = resolveHudRect(e, 1280, 720, 0, 0);
    for (PlayBoundsMm const& f :
         {circleBounds(0, 0, 1000), rectField(-1000.0, 3000.0, 500.0, 1500.0)}) {
        HudRect const d = minimapFrame(e, 1280, 720, f, MinimapViewer{0.0, 1000.0, 2.0}).rect;
        EXPECT_FLOAT_EQ(d.x, r.x);
        EXPECT_FLOAT_EQ(d.y, r.y);
        EXPECT_FLOAT_EQ(d.w, r.w);
        EXPECT_FLOAT_EQ(d.h, r.h);
    }
}

TEST(MinimapFrameFieldRectTest, CircleFieldGivesASquareKeepingThePivotPoint) {
    PlayBoundsMm const c = circleBounds(100, 200, 1000);
    HudElement const tl =
        minimapElement(300, 200, k_minimap_default_range_m, HudAnchor::k_top_left);
    HudRect const r = resolveHudRect(tl, 1280, 720, 0, 0);
    HudRect const d = minimapFrame(tl, 1280, 720, c, std::nullopt).rect;
    EXPECT_NEAR(d.w, std::min(r.w, r.h), 1e-3);
    EXPECT_NEAR(d.h, std::min(r.w, r.h), 1e-3);
    EXPECT_NEAR(d.x, r.x, 1e-3);
    EXPECT_NEAR(d.y, r.y, 1e-3);

    HudElement const ce = minimapElement(300, 200, k_minimap_default_range_m, HudAnchor::k_center);
    HudRect const rc = resolveHudRect(ce, 1280, 720, 0, 0);
    HudRect const dc = minimapFrame(ce, 1280, 720, c, std::nullopt).rect;
    EXPECT_NEAR(dc.w, std::min(rc.w, rc.h), 1e-3);
    EXPECT_NEAR(dc.h, std::min(rc.w, rc.h), 1e-3);
    EXPECT_NEAR(dc.x + dc.w / 2, rc.x + rc.w / 2, 1e-3);
    EXPECT_NEAR(dc.y + dc.h / 2, rc.y + rc.h / 2, 1e-3);
}

TEST(MinimapFrameFieldRectTest, RectangleFieldTakesItsAspectAndTheLimitingSide) {
    HudElement const e = minimapElement(300, 200, k_minimap_default_range_m, HudAnchor::k_top_left);
    HudRect const r = resolveHudRect(e, 1280, 720, 0, 0);
    HudRect const d =
        minimapFrame(e, 1280, 720, rectField(-1000.0, 3000.0, 500.0, 1500.0), std::nullopt).rect;
    EXPECT_NEAR(d.w / d.h, 4.0, 4e-4);
    EXPECT_FLOAT_EQ(d.w, r.w);
    HudRect const dt =
        minimapFrame(e, 1280, 720, rectField(-1000.0, 0.0, 0.0, 3000.0), std::nullopt).rect;
    EXPECT_NEAR(dt.w / dt.h, 1.0 / 3.0, 1e-4 / 3.0);
    EXPECT_FLOAT_EQ(dt.h, r.h);
}

// -- minimapFieldOutline ----------------------------------------------------------------------

TEST(MinimapFieldOutlineTest, RectangleIsItsFourCornersClockwiseFromTopLeft) {
    PlayBoundsMm const f = rectField(-1000.0, 3000.0, 500.0, 1500.0);
    OverviewView const v = viewOf({0, 0, 300, 200}, 300.0 / 4000.0, 1000.0, 1000.0);
    std::vector<OverviewScreenPoint> const o = minimapFieldOutline(v, f);
    ASSERT_EQ(o.size(), 4u);
    std::array<OverviewScreenPoint, 4> const want{
        overviewToScreen(v, f.min_x_mm, f.max_y_mm), overviewToScreen(v, f.max_x_mm, f.max_y_mm),
        overviewToScreen(v, f.max_x_mm, f.min_y_mm), overviewToScreen(v, f.min_x_mm, f.min_y_mm)};
    for (std::size_t i = 0; i < 4; ++i) {
        EXPECT_FLOAT_EQ(o[i].x, want[i].x) << i;
        EXPECT_FLOAT_EQ(o[i].y, want[i].y) << i;
    }
    EXPECT_GT(shoelace(o), 0.0);
}

TEST(MinimapFieldOutlineTest, CircleIsInscribedStartsEastAndRunsClockwiseOnScreen) {
    PlayBoundsMm const c = circleBounds(5000, -3000, 1000);
    OverviewView const v = viewOf({10, 20, 300, 200}, 200.0 / 2000.0, 5000.0, -3000.0);
    std::vector<OverviewScreenPoint> const o = minimapFieldOutline(v, c);
    ASSERT_EQ(o.size(), static_cast<std::size_t>(k_minimap_circle_segments));
    OverviewScreenPoint const centre = overviewToScreen(v, 5000, -3000);
    double const r_px = 1000.0 * v.pixels_per_mm;
    for (OverviewScreenPoint const p : o) {
        EXPECT_NEAR(std::hypot(p.x - centre.x, p.y - centre.y), r_px, 1e-3);
    }
    EXPECT_GT(o[0].x, centre.x);
    EXPECT_NEAR(o[0].y, centre.y, 1e-3);
    EXPECT_GT(o[1].y, centre.y);
    EXPECT_GT(shoelace(o), 0.0);
}

// -- clipConvexPolygon ------------------------------------------------------------------------

TEST(ClipConvexPolygonTest, SubjectInsideClipIsACyclicRotationOfTheSubject) {
    std::vector<OverviewScreenPoint> const subject = square(1, 1, 2, 2);
    std::vector<OverviewScreenPoint> const out = clipConvexPolygon(subject, square(0, 0, 3, 3));
    ASSERT_EQ(out.size(), subject.size());
    bool rotation = false;
    for (std::size_t k = 0; k < subject.size() && !rotation; ++k) {
        rotation = true;
        for (std::size_t i = 0; i < subject.size(); ++i) {
            rotation = rotation && samePoint(out[i], subject[(i + k) % subject.size()]);
        }
    }
    EXPECT_TRUE(rotation);
}

TEST(ClipConvexPolygonTest, ClipInsideSubjectIsTheClipInTheSubjectsOrientation) {
    std::vector<OverviewScreenPoint> clip = square(1, 1, 2, 2);
    std::ranges::reverse(clip);  // counter-clockwise; the subject is clockwise
    std::vector<OverviewScreenPoint> const out = clipConvexPolygon(square(0, 0, 3, 3), clip);
    ASSERT_EQ(out.size(), clip.size());
    for (OverviewScreenPoint const c : clip) {
        EXPECT_TRUE(
            std::ranges::any_of(out, [&](OverviewScreenPoint p) { return samePoint(p, c); }));
    }
    EXPECT_GT(shoelace(out), 0.0);
}

TEST(ClipConvexPolygonTest, DisjointOrTouchingPolygonsGiveAnEmptyResult) {
    std::vector<OverviewScreenPoint> const clip = square(0, 0, 1, 1);
    EXPECT_TRUE(clipConvexPolygon(square(5, 5, 6, 6), clip).empty());
    EXPECT_TRUE(clipConvexPolygon(square(1, 1, 2, 2), clip).empty());  // one vertex
    EXPECT_TRUE(clipConvexPolygon(square(1, 0, 2, 1), clip).empty());  // one edge
}

TEST(ClipConvexPolygonTest, PartialOverlapGivesTheOverlapArea) {
    std::vector<OverviewScreenPoint> const clip = square(0, 0, 1, 1);
    EXPECT_NEAR(polyArea(clipConvexPolygon(square(0.5f, 0, 1.5f, 1), clip)), 0.5, 1e-6);
    EXPECT_NEAR(polyArea(clipConvexPolygon(square(0.5f, 0.5f, 1.5f, 1.5f), clip)), 0.25, 1e-6);
}

TEST(ClipConvexPolygonTest, ClipWindingDoesNotChangeTheResultAndTheSubjectKeepsItsOrientation) {
    std::vector<OverviewScreenPoint> const subject = square(0.5f, 0.25f, 1.5f, 1.25f);
    std::vector<OverviewScreenPoint> const cw = square(0, 0, 1, 1);
    std::vector<OverviewScreenPoint> ccw = cw;
    std::ranges::reverse(ccw);
    std::vector<OverviewScreenPoint> const a = clipConvexPolygon(subject, cw);
    std::vector<OverviewScreenPoint> const b = clipConvexPolygon(subject, ccw);
    EXPECT_NEAR(polyArea(a), 0.375, 1e-6);
    EXPECT_NEAR(polyArea(a), polyArea(b), 1e-6);
    EXPECT_GT(shoelace(a), 0.0);
    EXPECT_GT(shoelace(b), 0.0);

    std::vector<OverviewScreenPoint> subject_ccw = subject;
    std::ranges::reverse(subject_ccw);
    EXPECT_LT(shoelace(clipConvexPolygon(subject_ccw, cw)), 0.0);
}

TEST(ClipConvexPolygonTest, SquareStraddlingACircleOutlineStaysInsideTheCircle) {
    PlayBoundsMm const c = circleBounds(0, 0, 1000);
    OverviewView const v = viewOf({0, 0, 200, 200}, 200.0 / 2000.0, 0.0, 0.0);
    std::vector<OverviewScreenPoint> const circle = minimapFieldOutline(v, c);
    OverviewScreenPoint const centre = overviewToScreen(v, 0, 0);
    OverviewScreenPoint const east = overviewToScreen(v, 1000, 0);
    std::vector<OverviewScreenPoint> const out =
        clipConvexPolygon(square(east.x - 10, east.y - 10, east.x + 10, east.y + 10), circle);
    ASSERT_FALSE(out.empty());
    double const r_px = 1000.0 * v.pixels_per_mm;
    for (OverviewScreenPoint const p : out) {
        EXPECT_LE(std::hypot(p.x - centre.x, p.y - centre.y), r_px + 1e-3);
    }
}

TEST(ClipConvexPolygonTest, ATwoVertexSubjectDoesNotCrash) {
    std::vector<OverviewScreenPoint> const subject{{0, 0}, {1, 1}};
    (void)clipConvexPolygon(subject, square(0, 0, 1, 1));
}

// -- minimapCellInsideField -------------------------------------------------------------------

TEST(MinimapCellInsideFieldTest, RectangleFieldEdgesAreInclusive) {
    PlayBoundsMm const f = rectField(-100.0, 100.0, -50.0, 50.0);
    EXPECT_TRUE(minimapCellInsideField(f, -10, -10, 10, 10));
    EXPECT_TRUE(minimapCellInsideField(f, 0, 0, 100, 10));
    double const past = std::nextafter(100.0, std::numeric_limits<double>::infinity());
    EXPECT_FALSE(minimapCellInsideField(f, 0, 0, past, 10));
}

TEST(MinimapCellInsideFieldTest, CircleFieldUsesTheInscribedPolygonsInradius) {
    double const r = 1000.0;
    PlayBoundsMm const c = circleBounds(0, 0, r);
    double const in = r * std::cos(std::numbers::pi / k_minimap_circle_segments);
    EXPECT_TRUE(minimapCellInsideField(c, 0, 0, in, 0));
    EXPECT_FALSE(minimapCellInsideField(c, 0, 0, in * (1 + 1e-9), 0));
    EXPECT_FALSE(minimapCellInsideField(c, 0.5 * r, 0, 1.5 * r, 10));     // straddles the circle
    EXPECT_FALSE(minimapCellInsideField(c, 2 * r, 2 * r, 3 * r, 3 * r));  // entirely outside
}

// -- overviewToScreen / overviewDirectionToScreen under rotation -------------------------------

OverviewView rotatedView(double rotation_rad) {
    OverviewView v = viewOf({30, 40, 300, 200}, 0.02, 1500.0, -700.0);
    v.rotation_rad = rotation_rad;
    return v;
}

TEST(OverviewToScreenRotationTest, ZeroRotationReproducesTheUnrotatedMapping) {
    OverviewView const v = rotatedView(0.0);
    for (auto const [x, y] :
         {std::pair{1500.0, -700.0}, std::pair{4000.0, 300.0}, std::pair{-2500.0, -9000.0}}) {
        OverviewScreenPoint const p = overviewToScreen(v, x, y);
        EXPECT_NEAR(p.x, 30.0 + 150.0 + (x - 1500.0) * 0.02, 1e-3);
        EXPECT_NEAR(p.y, 40.0 + 100.0 - (y + 700.0) * 0.02, 1e-3);
    }
}

TEST(OverviewToScreenRotationTest, AWorldStepMapsToTheScaledDirectionUnderAnyRotation) {
    for (double const rot : {0.0, 0.4, std::numbers::pi / 2.0, -2.1}) {
        SCOPED_TRACE(rot);
        OverviewView const v = rotatedView(rot);
        double const px = 2000.0;
        double const py = -1000.0;
        double const t = 3000.0;
        double const dx = 0.6;
        double const dy = -0.8;
        OverviewScreenPoint const a = overviewToScreen(v, px, py);
        OverviewScreenPoint const b = overviewToScreen(v, px + t * dx, py + t * dy);
        OverviewScreenPoint const d = overviewDirectionToScreen(v, dx, dy);
        EXPECT_NEAR(b.x - a.x, t * v.pixels_per_mm * d.x, 1e-3);
        EXPECT_NEAR(b.y - a.y, t * v.pixels_per_mm * d.y, 1e-3);
    }
}

TEST(OverviewDirectionToScreenTest, PreservesLengthAndMapsZeroToZero) {
    for (double const rot : {0.0, 0.4, std::numbers::pi, -2.1}) {
        SCOPED_TRACE(rot);
        OverviewView const v = rotatedView(rot);
        OverviewScreenPoint const d = overviewDirectionToScreen(v, 3.0, -4.0);
        EXPECT_NEAR(std::hypot(d.x, d.y), 5.0, 1e-5);
        OverviewScreenPoint const z = overviewDirectionToScreen(v, 0.0, 0.0);
        EXPECT_FLOAT_EQ(z.x, 0.0f);
        EXPECT_FLOAT_EQ(z.y, 0.0f);
    }
}

// -- minimapFrame: classes, cap, clamp, rotation ---------------------------------------------

bool sameFrame(MinimapFrame const& a, MinimapFrame const& b) {
    return a.rect.x == b.rect.x && a.rect.y == b.rect.y && a.rect.w == b.rect.w &&
           a.rect.h == b.rect.h && a.view.left == b.view.left && a.view.top == b.view.top &&
           a.view.width == b.view.width && a.view.height == b.view.height &&
           a.view.pixels_per_mm == b.view.pixels_per_mm &&
           a.view.center_x_mm == b.view.center_x_mm && a.view.center_y_mm == b.view.center_y_mm &&
           a.view.rotation_rad == b.view.rotation_rad && a.round == b.round;
}

// Asserts `frame` shows the whole AABB of `field`: centred, north-up, inside the rect and
// touching two opposite sides of it.
void expectWholeField(MinimapFrame const& frame, PlayBoundsMm const& field) {
    PlayBoundsMm const a = boundsAabb(field);
    EXPECT_NEAR(frame.view.center_x_mm, (a.min_x_mm + a.max_x_mm) / 2.0, 1e-6);
    EXPECT_NEAR(frame.view.center_y_mm, (a.min_y_mm + a.max_y_mm) / 2.0, 1e-6);
    EXPECT_DOUBLE_EQ(frame.view.rotation_rad, 0.0);
    OverviewScreenPoint const tl = overviewToScreen(frame.view, a.min_x_mm, a.max_y_mm);
    OverviewScreenPoint const br = overviewToScreen(frame.view, a.max_x_mm, a.min_y_mm);
    HudRect const& r = frame.rect;
    EXPECT_GE(tl.x, r.x - 1e-3f);
    EXPECT_GE(tl.y, r.y - 1e-3f);
    EXPECT_LE(br.x, r.x + r.w + 1e-3f);
    EXPECT_LE(br.y, r.y + r.h + 1e-3f);
    bool const touches_x = std::abs(tl.x - r.x) < 1e-3f && std::abs(br.x - (r.x + r.w)) < 1e-3f;
    bool const touches_y = std::abs(tl.y - r.y) < 1e-3f && std::abs(br.y - (r.y + r.h)) < 1e-3f;
    EXPECT_TRUE(touches_x || touches_y);
}

// World mm from the view centre to the nearer edge of the frame's rect.
double reachToNearerEdgeMm(MinimapFrame const& f) {
    return std::min(f.rect.w, f.rect.h) / 2.0 / f.view.pixels_per_mm;
}

constexpr double k_square_field_half_size_m = 100.0;

PlayBoundsMm squareField() {
    return rectField(-k_square_field_half_size_m * 1000.0, k_square_field_half_size_m * 1000.0,
                     -k_square_field_half_size_m * 1000.0, k_square_field_half_size_m * 1000.0);
}

TEST(MinimapFrameCapTest, RangeAtOrAboveTheHalfSizeGivesTheWholeFieldFrame) {
    PlayBoundsMm const f = squareField();
    MinimapViewer const viewer{90'000.0, -60'000.0, 0.3};
    for (double const n_m : {k_square_field_half_size_m, k_square_field_half_size_m + 1.0}) {
        SCOPED_TRACE(n_m);
        HudElement const e =
            minimapElement(200, 200, static_cast<float>(n_m), HudAnchor::k_top_left);
        MinimapFrame const with_viewer = minimapFrame(e, 1280, 720, f, viewer);
        expectWholeField(with_viewer, f);
        EXPECT_TRUE(sameFrame(with_viewer, minimapFrame(e, 1280, 720, f, std::nullopt)));
    }
}

TEST(MinimapFrameCapTest, RangeBelowTheHalfSizeZoomsInAndClampsTheCentre) {
    PlayBoundsMm const f = squareField();
    MinimapViewer const viewer{90'000.0, -95'000.0, std::nullopt};
    HudElement const whole = minimapElement(
        200, 200, static_cast<float>(k_square_field_half_size_m), HudAnchor::k_top_left);
    HudElement const zoomed = minimapElement(
        200, 200, static_cast<float>(k_square_field_half_size_m - 1.0), HudAnchor::k_top_left);
    MinimapFrame const w = minimapFrame(whole, 1280, 720, f, viewer);
    MinimapFrame const z = minimapFrame(zoomed, 1280, 720, f, viewer);
    EXPECT_GT(z.view.pixels_per_mm, w.view.pixels_per_mm);
    EXPECT_NEAR(reachToNearerEdgeMm(z), (k_square_field_half_size_m - 1.0) * 1000.0, 1e-3);
    double const hx = z.rect.w / (2.0 * z.view.pixels_per_mm);
    double const hy = z.rect.h / (2.0 * z.view.pixels_per_mm);
    EXPECT_NEAR(z.view.center_x_mm, f.max_x_mm - hx, 1e-3);
    EXPECT_NEAR(z.view.center_y_mm, f.min_y_mm + hy, 1e-3);
}

TEST(MinimapFrameCapTest, CircleFieldIsRoundAtTheHalfSizeAndNotJustBelow) {
    PlayBoundsMm const c = circleBounds(0.0, 0.0, k_square_field_half_size_m * 1000.0);
    MinimapViewer const viewer{0.0, 0.0, std::nullopt};
    EXPECT_TRUE(frameRound(minimapElement(200, 200, static_cast<float>(k_square_field_half_size_m),
                                          HudAnchor::k_top_left),
                           c, viewer));
    EXPECT_FALSE(
        frameRound(minimapElement(200, 200, static_cast<float>(k_square_field_half_size_m - 1.0),
                                  HudAnchor::k_top_left),
                   c, viewer));
}

TEST(MinimapFrameCapTest, NorthUpWithoutViewerIgnoresRangeAndShowsTheWholeField) {
    for (PlayBoundsMm const& f : {squareField(), rectField(-200'000.0, 200'000.0, 0.0, 100'000.0),
                                  circleBounds(5000.0, 0.0, 80'000.0)}) {
        for (auto const [w, h] : {std::pair{200.0f, 200.0f}, std::pair{300.0f, 200.0f}}) {
            expectWholeField(minimapFrame(minimapElement(w, h, 5.0f, HudAnchor::k_center), 1280,
                                          720, f, std::nullopt),
                             f);
        }
    }
}

TEST(MinimapFrameClampTest, ViewerAtTheCornerCentresHalfAWindowInsideOnEachAxis) {
    for (PlayBoundsMm const& f :
         {squareField(), rectField(-200'000.0, 200'000.0, 0.0, 100'000.0)}) {
        for (auto const [w, h] : {std::pair{200.0f, 200.0f}, std::pair{300.0f, 200.0f}}) {
            HudElement const e = minimapElement(w, h, 10.0f, HudAnchor::k_top_left);
            MinimapFrame const z =
                minimapFrame(e, 1280, 720, f, MinimapViewer{f.min_x_mm, f.min_y_mm, 1.0});
            double const hx = z.rect.w / (2.0 * z.view.pixels_per_mm);
            double const hy = z.rect.h / (2.0 * z.view.pixels_per_mm);
            EXPECT_NEAR(z.view.center_x_mm, f.min_x_mm + hx, 1e-3);
            EXPECT_NEAR(z.view.center_y_mm, f.min_y_mm + hy, 1e-3);
        }
    }
}

TEST(MinimapFrameClampTest, ViewerAtTheCentreIsTheCentre) {
    PlayBoundsMm const f = rectField(-200'000.0, 200'000.0, 0.0, 100'000.0);
    MinimapFrame const z = minimapFrame(minimapElement(300, 200, 10.0f, HudAnchor::k_top_left),
                                        1280, 720, f, MinimapViewer{1234.0, 50'000.0, 1.0});
    EXPECT_DOUBLE_EQ(z.view.center_x_mm, 1234.0);
    EXPECT_DOUBLE_EQ(z.view.center_y_mm, 50'000.0);
    EXPECT_NEAR(reachToNearerEdgeMm(z), 10'000.0, 1e-3);
}

TEST(MinimapFrameHeadingUpTest, ActiveCentresOnTheViewerAtRangeAndIsNotRound) {
    for (PlayBoundsMm const& f : {squareField(), circleBounds(0.0, 0.0, 100'000.0)}) {
        for (auto const [w, h] : {std::pair{200.0f, 200.0f}, std::pair{300.0f, 200.0f}}) {
            HudElement e = minimapElement(w, h, 20.0f, HudAnchor::k_top_left);
            e.heading_up = true;
            MinimapFrame const fr =
                minimapFrame(e, 1280, 720, f, MinimapViewer{-5000.0, 70'000.0, 0.8});
            EXPECT_DOUBLE_EQ(fr.view.center_x_mm, -5000.0);
            EXPECT_DOUBLE_EQ(fr.view.center_y_mm, 70'000.0);
            EXPECT_NEAR(reachToNearerEdgeMm(fr), 20'000.0, 1e-3);
            EXPECT_FALSE(fr.round);
        }
    }
}

TEST(MinimapFrameHeadingUpTest, WithoutViewerOrWithoutYawFallsBackToNorthUp) {
    PlayBoundsMm const f = rectField(-200'000.0, 200'000.0, 0.0, 100'000.0);
    HudElement const north = minimapElement(300, 200, 20.0f, HudAnchor::k_center);
    HudElement up = north;
    up.heading_up = true;
    EXPECT_TRUE(sameFrame(minimapFrame(up, 1280, 720, f, std::nullopt),
                          minimapFrame(north, 1280, 720, f, std::nullopt)));
    MinimapViewer const no_yaw{-150'000.0, 90'000.0, std::nullopt};
    MinimapFrame const fallback = minimapFrame(up, 1280, 720, f, no_yaw);
    EXPECT_DOUBLE_EQ(fallback.view.rotation_rad, 0.0);
    EXPECT_TRUE(sameFrame(fallback, minimapFrame(north, 1280, 720, f, no_yaw)));
}

TEST(MinimapFrameHeadingUpTest, RangeAboveHalfTheLargerSideIsCappedThere) {
    PlayBoundsMm const f = rectField(-200'000.0, 200'000.0, 0.0, 100'000.0);
    MinimapViewer const viewer{0.0, 50'000.0, 1.0};
    HudElement at_cap = minimapElement(300, 200, 200.0f, HudAnchor::k_top_left);
    at_cap.heading_up = true;
    HudElement beyond = at_cap;
    beyond.range_m = 500.0f;
    EXPECT_DOUBLE_EQ(minimapFrame(beyond, 1280, 720, f, viewer).view.pixels_per_mm,
                     minimapFrame(at_cap, 1280, 720, f, viewer).view.pixels_per_mm);
}

TEST(MinimapFrameHeadingUpTest, TheFacingPointsUpAndItsRightPointsRight) {
    PlayBoundsMm const f = squareField();
    for (double const yaw : {0.0, std::numbers::pi / 2.0, std::numbers::pi, 2.3}) {
        SCOPED_TRACE(yaw);
        HudElement e = minimapElement(200, 200, 30.0f, HudAnchor::k_top_left);
        e.heading_up = true;
        MinimapViewer const v{1000.0, -2000.0, yaw};
        MinimapFrame const fr = minimapFrame(e, 1280, 720, f, v);
        OverviewScreenPoint const c = overviewToScreen(fr.view, v.x_mm, v.y_mm);
        double const d = 10'000.0;
        OverviewScreenPoint const ahead =
            overviewToScreen(fr.view, v.x_mm + d * std::cos(yaw), v.y_mm + d * std::sin(yaw));
        OverviewScreenPoint const right =
            overviewToScreen(fr.view, v.x_mm + d * std::sin(yaw), v.y_mm - d * std::cos(yaw));
        EXPECT_NEAR(ahead.x, c.x, 1e-3);
        EXPECT_LT(ahead.y, c.y);
        EXPECT_GT(right.x, c.x);
        EXPECT_NEAR(right.y, c.y, 1e-3);
    }
}

// -- minimapFieldOutline under a rotated view ------------------------------------------------

TEST(MinimapFieldOutlineTest, ARotatedViewKeepsCountWindingAndTheDocumentedWorldPoints) {
    OverviewView const v = rotatedView(0.7);
    PlayBoundsMm const r = rectField(-1000.0, 3000.0, 500.0, 1500.0);
    std::vector<OverviewScreenPoint> const ro = minimapFieldOutline(v, r);
    ASSERT_EQ(ro.size(), 4u);
    std::array<std::pair<double, double>, 4> const corners{
        std::pair{r.min_x_mm, r.max_y_mm}, std::pair{r.max_x_mm, r.max_y_mm},
        std::pair{r.max_x_mm, r.min_y_mm}, std::pair{r.min_x_mm, r.min_y_mm}};
    for (std::size_t i = 0; i < 4; ++i) {
        OverviewScreenPoint const want = overviewToScreen(v, corners[i].first, corners[i].second);
        EXPECT_NEAR(ro[i].x, want.x, 1e-3) << i;
        EXPECT_NEAR(ro[i].y, want.y, 1e-3) << i;
    }
    EXPECT_GT(shoelace(ro), 0.0);

    PlayBoundsMm const c = circleBounds(2000.0, -500.0, 3000.0);
    std::vector<OverviewScreenPoint> const co = minimapFieldOutline(v, c);
    ASSERT_EQ(co.size(), static_cast<std::size_t>(k_minimap_circle_segments));
    for (std::size_t i = 0; i < co.size(); ++i) {
        double const a = -2.0 * std::numbers::pi * static_cast<double>(i) /
                         static_cast<double>(k_minimap_circle_segments);
        OverviewScreenPoint const want =
            overviewToScreen(v, 2000.0 + 3000.0 * std::cos(a), -500.0 + 3000.0 * std::sin(a));
        EXPECT_NEAR(co[i].x, want.x, 1e-3) << i;
        EXPECT_NEAR(co[i].y, want.y, 1e-3) << i;
    }
    EXPECT_GT(shoelace(co), 0.0);
}

// -- overviewSymbolShape / overviewSymbolOutline ---------------------------------------------

TEST(OverviewSymbolShapeTest, EachSuitHasItsShapeAndSparseIsARing) {
    EXPECT_EQ(overviewSymbolShape(suit::SuitType::k_light, false), OverviewSymbolShape::k_triangle);
    EXPECT_EQ(overviewSymbolShape(suit::SuitType::k_medium, false), OverviewSymbolShape::k_disc);
    EXPECT_EQ(overviewSymbolShape(suit::SuitType::k_heavy, false),
              OverviewSymbolShape::k_rounded_square);
    for (suit::SuitType const s :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        EXPECT_EQ(overviewSymbolShape(s, true), OverviewSymbolShape::k_ring);
    }
}

constexpr std::array<OverviewSymbolShape, 4> k_shapes{
    OverviewSymbolShape::k_triangle, OverviewSymbolShape::k_disc,
    OverviewSymbolShape::k_rounded_square, OverviewSymbolShape::k_ring};

TEST(OverviewSymbolOutlineTest, EveryShapeIsConvexClockwiseWithoutRepeatedPoints) {
    for (OverviewSymbolShape const s : k_shapes) {
        SCOPED_TRACE(static_cast<int>(s));
        std::vector<OverviewScreenPoint> const o = overviewSymbolOutline(s, 10.0f, {0.3f, -0.9f});
        ASSERT_GE(o.size(), 3u);
        EXPECT_GT(shoelace(o), 0.0);
        for (std::size_t i = 0; i < o.size(); ++i) {
            OverviewScreenPoint const a = o[i];
            OverviewScreenPoint const b = o[(i + 1) % o.size()];
            OverviewScreenPoint const c = o[(i + 2) % o.size()];
            double const cross = static_cast<double>(b.x - a.x) * (c.y - b.y) -
                                 static_cast<double>(b.y - a.y) * (c.x - b.x);
            EXPECT_GE(cross, -1e-4) << i;
            for (std::size_t j = i + 1; j < o.size(); ++j) {
                EXPECT_FALSE(samePoint(o[i], o[j])) << i << " " << j;
            }
        }
    }
}

TEST(OverviewSymbolOutlineTest, DiscAndRingPointsLieAtTheRadius) {
    for (OverviewSymbolShape const s : {OverviewSymbolShape::k_disc, OverviewSymbolShape::k_ring}) {
        for (OverviewScreenPoint const p : overviewSymbolOutline(s, 7.5f, {1.0f, 0.0f})) {
            EXPECT_NEAR(std::hypot(p.x, p.y), 7.5, 1e-4);
        }
    }
}

TEST(OverviewSymbolOutlineTest, RoundedSquareReachesItsBoxOnBothAxesWhateverTheForward) {
    float const r = 9.0f;
    std::vector<OverviewScreenPoint> const o =
        overviewSymbolOutline(OverviewSymbolShape::k_rounded_square, r, {0.0f, -1.0f});
    float lo_x = 0.0f;
    float hi_x = 0.0f;
    float lo_y = 0.0f;
    float hi_y = 0.0f;
    for (OverviewScreenPoint const p : o) {
        EXPECT_LE(std::abs(p.x), r + 1e-4f);
        EXPECT_LE(std::abs(p.y), r + 1e-4f);
        lo_x = std::min(lo_x, p.x);
        hi_x = std::max(hi_x, p.x);
        lo_y = std::min(lo_y, p.y);
        hi_y = std::max(hi_y, p.y);
    }
    EXPECT_NEAR(lo_x, -r, 1e-4);
    EXPECT_NEAR(hi_x, r, 1e-4);
    EXPECT_NEAR(lo_y, -r, 1e-4);
    EXPECT_NEAR(hi_y, r, 1e-4);
    std::vector<OverviewScreenPoint> const turned =
        overviewSymbolOutline(OverviewSymbolShape::k_rounded_square, r, {0.6f, 0.8f});
    ASSERT_EQ(turned.size(), o.size());
    for (std::size_t i = 0; i < o.size(); ++i) {
        EXPECT_TRUE(samePoint(o[i], turned[i])) << i;
    }
}

TEST(OverviewSymbolOutlineTest, TriangleTipIsForwardTimesRadiusAndFitsItsBox) {
    float const r = 6.0f;
    double const fx = 0.6;
    double const fy = 0.8;
    std::vector<OverviewScreenPoint> const o = overviewSymbolOutline(
        OverviewSymbolShape::k_triangle, r, {static_cast<float>(fx), static_cast<float>(fy)});
    ASSERT_EQ(o.size(), 3u);
    bool tip_found = false;
    for (OverviewScreenPoint const p : o) {
        tip_found =
            tip_found || samePoint(p, {static_cast<float>(fx * r), static_cast<float>(fy * r)});
        double const along_forward = p.x * fx + p.y * fy;
        double const along_perpendicular = p.x * -fy + p.y * fx;
        EXPECT_LE(std::abs(along_forward), r + 1e-4);
        EXPECT_LE(std::abs(along_perpendicular), r + 1e-4);
    }
    EXPECT_TRUE(tip_found);
}

TEST(OverviewSymbolOutlineTest, TriangleWithZeroForwardPointsUp) {
    std::vector<OverviewScreenPoint> const o =
        overviewSymbolOutline(OverviewSymbolShape::k_triangle, 5.0f, {0.0f, 0.0f});
    std::vector<OverviewScreenPoint> const up =
        overviewSymbolOutline(OverviewSymbolShape::k_triangle, 5.0f, {0.0f, -1.0f});
    ASSERT_EQ(o.size(), up.size());
    for (std::size_t i = 0; i < o.size(); ++i) {
        EXPECT_TRUE(samePoint(o[i], up[i])) << i;
    }
    bool tip_up = false;
    for (OverviewScreenPoint const p : o) {
        tip_up = tip_up || samePoint(p, {0.0f, -5.0f});
    }
    EXPECT_TRUE(tip_up);
}

TEST(OverviewSymbolOutlineTest, TriangleForwardLengthDoesNotMatter) {
    std::vector<OverviewScreenPoint> const unit =
        overviewSymbolOutline(OverviewSymbolShape::k_triangle, 5.0f, {0.6f, -0.8f});
    std::vector<OverviewScreenPoint> const five =
        overviewSymbolOutline(OverviewSymbolShape::k_triangle, 5.0f, {3.0f, -4.0f});
    ASSERT_EQ(unit.size(), five.size());
    for (std::size_t i = 0; i < unit.size(); ++i) {
        EXPECT_TRUE(samePoint(unit[i], five[i])) << i;
    }
}

TEST(OverviewSymbolOutlineTest, RadiusScalesEveryShapeLinearly) {
    for (OverviewSymbolShape const s : k_shapes) {
        SCOPED_TRACE(static_cast<int>(s));
        std::vector<OverviewScreenPoint> const one = overviewSymbolOutline(s, 4.0f, {0.6f, 0.8f});
        std::vector<OverviewScreenPoint> const three =
            overviewSymbolOutline(s, 12.0f, {0.6f, 0.8f});
        ASSERT_EQ(one.size(), three.size());
        for (std::size_t i = 0; i < one.size(); ++i) {
            EXPECT_NEAR(three[i].x, 3.0f * one[i].x, 1e-4) << i;
            EXPECT_NEAR(three[i].y, 3.0f * one[i].y, 1e-4) << i;
        }
    }
}

// -- spot pings ------------------------------------------------------------------

TEST(SpotPingActiveTest, RunsOnZeroToDurationOnly) {
    EXPECT_FALSE(spotPingActive(-1));
    EXPECT_TRUE(spotPingActive(0));
    EXPECT_TRUE(spotPingActive(k_spot_ping_duration_ns - 1));
    EXPECT_FALSE(spotPingActive(k_spot_ping_duration_ns));
}

TEST(SpotPingRadiusPxTest, ZeroScaleIsTheSymbolRadius) {
    for (std::int64_t age :
         {std::int64_t{0}, k_spot_ping_duration_ns / 2, k_spot_ping_duration_ns}) {
        EXPECT_FLOAT_EQ(spotPingRadiusPx(age, 0.0, 6.0f), 6.0f);
    }
}

TEST(SpotPingRadiusPxTest, LargeScaleStartsAtTheWorldRadiusAndShrinksOntoTheSymbol) {
    double const ppm = 0.002;
    float const symbol = 4.0f;
    float const start = static_cast<float>(k_spot_ping_radius_mm * ppm);
    ASSERT_GT(start, symbol);
    EXPECT_FLOAT_EQ(spotPingRadiusPx(0, ppm, symbol), start);
    EXPECT_FLOAT_EQ(spotPingRadiusPx(-1'000'000, ppm, symbol), start);
    ASSERT_GT(start / 2.0f, symbol);
    EXPECT_FLOAT_EQ(spotPingRadiusPx(k_spot_ping_duration_ns / 2, ppm, symbol), start / 2.0f);
    float const last = spotPingRadiusPx(k_spot_ping_duration_ns - 1, ppm, symbol);
    EXPECT_GE(last, symbol);
    EXPECT_LT(last, start / 2.0f);
    EXPECT_FLOAT_EQ(spotPingRadiusPx(k_spot_ping_duration_ns, ppm, symbol), symbol);
    EXPECT_FLOAT_EQ(spotPingRadiusPx(2 * k_spot_ping_duration_ns, ppm, symbol), symbol);
}

TEST(SpotPingRadiusPxTest, SmallScaleIsAlwaysTheSymbolRadius) {
    float const symbol = 8.0f;
    double const ppm = 0.5 * symbol / k_spot_ping_radius_mm;
    for (std::int64_t age :
         {std::int64_t{-1}, std::int64_t{0}, k_spot_ping_duration_ns / 2,
          k_spot_ping_duration_ns - 1, k_spot_ping_duration_ns, 2 * k_spot_ping_duration_ns}) {
        EXPECT_FLOAT_EQ(spotPingRadiusPx(age, ppm, symbol), symbol) << age;
    }
}

TEST(SpotPingRadiusPxTest, NonIncreasingOverASweep) {
    double const ppm = 0.002;
    float previous = spotPingRadiusPx(-k_spot_ping_duration_ns / 10, ppm, 4.0f);
    for (std::int64_t age = -k_spot_ping_duration_ns / 10; age <= 2 * k_spot_ping_duration_ns;
         age += k_spot_ping_duration_ns / 100) {
        float const r = spotPingRadiusPx(age, ppm, 4.0f);
        EXPECT_LE(r, previous) << age;
        EXPECT_GE(r, 4.0f) << age;
        previous = r;
    }
}

TEST(SpotPingPulseOnTest, OnForTheFirstHalfOfEachPeriod) {
    std::int64_t const half = k_spot_ping_pulse_period_ns / 2;
    EXPECT_TRUE(spotPingPulseOn(0));
    EXPECT_TRUE(spotPingPulseOn(half - 1));
    EXPECT_FALSE(spotPingPulseOn(half));
    EXPECT_FALSE(spotPingPulseOn(k_spot_ping_pulse_period_ns - 1));
    EXPECT_TRUE(spotPingPulseOn(k_spot_ping_pulse_period_ns));
}

TEST(SpotPingPulseOnTest, OffOutsideTheRunningPing) {
    EXPECT_FALSE(spotPingPulseOn(-1));
    EXPECT_FALSE(spotPingPulseOn(k_spot_ping_duration_ns));
}

TEST(SpotPingPulseOnTest, OnPhaseCountIsDurationOverPeriod) {
    std::int64_t constexpr k_ms = 1'000'000;
    int on_phases = 0;
    bool was_on = false;
    for (std::int64_t age = 0; age < k_spot_ping_duration_ns; age += k_ms) {
        bool const on = spotPingPulseOn(age);
        if (on && !was_on) ++on_phases;
        was_on = on;
    }
    EXPECT_EQ(on_phases, k_spot_ping_duration_ns / k_spot_ping_pulse_period_ns);
}

// -- clipSegmentToConvexPolygon ----------------------------------------------------

constexpr float k_clip_tol = 1e-3f;

// The square (0, 0)-(100, 100) and the minimap outline of a circle of radius 100 px centred on
// (100, 100), each in its own winding and reversed.
std::vector<std::vector<OverviewScreenPoint>> clipSquares() {
    std::vector<OverviewScreenPoint> const cw = square(0.0f, 0.0f, 100.0f, 100.0f);
    return {cw, std::vector<OverviewScreenPoint>(cw.rbegin(), cw.rend())};
}

std::vector<std::vector<OverviewScreenPoint>> clipCircles() {
    std::vector<OverviewScreenPoint> const cw = minimapFieldOutline(
        viewOf(HudRect{0.0f, 0.0f, 200.0f, 200.0f}, 0.1, 0.0, 0.0), circleBounds(0.0, 0.0, 1000.0));
    return {cw, std::vector<OverviewScreenPoint>(cw.rbegin(), cw.rend())};
}

bool near(OverviewScreenPoint p, OverviewScreenPoint q, float tol = k_clip_tol) {
    return std::abs(p.x - q.x) <= tol && std::abs(p.y - q.y) <= tol;
}

double cross(OverviewScreenPoint o, OverviewScreenPoint a, OverviewScreenPoint b) {
    return (static_cast<double>(a.x) - o.x) * (static_cast<double>(b.y) - o.y) -
           (static_cast<double>(a.y) - o.y) * (static_cast<double>(b.x) - o.x);
}

bool strictlyInside(std::span<OverviewScreenPoint const> poly, OverviewScreenPoint p) {
    double const sign = shoelace(poly) > 0.0 ? 1.0 : -1.0;
    for (std::size_t i = 0; i < poly.size(); ++i) {
        if (sign * cross(poly[i], poly[(i + 1) % poly.size()], p) <= 0.0) return false;
    }
    return true;
}

double distanceToBoundary(std::span<OverviewScreenPoint const> poly, OverviewScreenPoint p) {
    double best = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < poly.size(); ++i) {
        OverviewScreenPoint const a = poly[i];
        OverviewScreenPoint const b = poly[(i + 1) % poly.size()];
        double const ex = static_cast<double>(b.x) - a.x;
        double const ey = static_cast<double>(b.y) - a.y;
        double t = ((static_cast<double>(p.x) - a.x) * ex + (static_cast<double>(p.y) - a.y) * ey) /
                   (ex * ex + ey * ey);
        t = std::clamp(t, 0.0, 1.0);
        best = std::min(best, std::hypot(a.x + t * ex - p.x, a.y + t * ey - p.y));
    }
    return best;
}

double distanceToLine(OverviewScreenPoint a, OverviewScreenPoint b, OverviewScreenPoint p) {
    return std::abs(cross(a, b, p)) /
           std::hypot(static_cast<double>(b.x) - a.x, static_cast<double>(b.y) - a.y);
}

TEST(ClipSegmentToConvexPolygonTest, AWhollyInsideSegmentComesBackWhole) {
    OverviewScreenPoint const sa{10.0f, 20.0f};
    OverviewScreenPoint const sb{80.0f, 70.0f};
    for (auto const& clip : clipSquares()) {
        auto const r = clipSegmentToConvexPolygon(sa, sb, clip);
        ASSERT_TRUE(r.has_value());
        EXPECT_TRUE(near(r->a, sa));
        EXPECT_TRUE(near(r->b, sb));
    }
    OverviewScreenPoint const ca{80.0f, 90.0f};
    OverviewScreenPoint const cb{120.0f, 110.0f};
    for (auto const& clip : clipCircles()) {
        auto const r = clipSegmentToConvexPolygon(ca, cb, clip);
        ASSERT_TRUE(r.has_value());
        EXPECT_TRUE(near(r->a, ca));
        EXPECT_TRUE(near(r->b, cb));
    }
}

TEST(ClipSegmentToConvexPolygonTest, AWhollyOutsideSegmentGivesNullopt) {
    for (auto const& clip : clipSquares()) {
        EXPECT_FALSE(clipSegmentToConvexPolygon({150.0f, 10.0f}, {180.0f, 90.0f}, clip));
        // Its line crosses the square, the segment does not.
        EXPECT_FALSE(clipSegmentToConvexPolygon({-50.0f, 10.0f}, {-10.0f, 30.0f}, clip));
    }
    for (auto const& clip : clipCircles()) {
        EXPECT_FALSE(clipSegmentToConvexPolygon({0.0f, 0.0f}, {20.0f, 0.0f}, clip));
    }
}

void expectCrossingCut(std::span<OverviewScreenPoint const> clip, OverviewScreenPoint a,
                       OverviewScreenPoint b) {
    auto const r = clipSegmentToConvexPolygon(a, b, clip);
    ASSERT_TRUE(r.has_value());
    EXPECT_LE(distanceToBoundary(clip, r->a), k_clip_tol);
    EXPECT_LE(distanceToBoundary(clip, r->b), k_clip_tol);
    EXPECT_LE(distanceToLine(a, b, r->a), k_clip_tol);
    EXPECT_LE(distanceToLine(a, b, r->b), k_clip_tol);
    // `a`'s side first.
    EXPECT_LT(std::hypot(r->a.x - a.x, r->a.y - a.y), std::hypot(r->b.x - a.x, r->b.y - a.y));
    EXPECT_TRUE(strictlyInside(clip, {(r->a.x + r->b.x) / 2.0f, (r->a.y + r->b.y) / 2.0f}));
}

TEST(ClipSegmentToConvexPolygonTest, ACrossingSegmentIsCutAtTheEdgesAsSideFirst) {
    for (auto const& clip : clipSquares()) {
        expectCrossingCut(clip, {-50.0f, 50.0f}, {150.0f, 30.0f});
        expectCrossingCut(clip, {150.0f, 30.0f}, {-50.0f, 50.0f});
        expectCrossingCut(clip, {20.0f, -40.0f}, {70.0f, 160.0f});
    }
    for (auto const& clip : clipCircles()) {
        expectCrossingCut(clip, {-20.0f, 100.0f}, {230.0f, 90.0f});
        expectCrossingCut(clip, {170.0f, -30.0f}, {40.0f, 230.0f});
    }
}

TEST(ClipSegmentToConvexPolygonTest, AnEndInsideIsUnchanged) {
    for (auto const& clip : clipSquares()) {
        auto const out = clipSegmentToConvexPolygon({50.0f, 50.0f}, {150.0f, 70.0f}, clip);
        ASSERT_TRUE(out.has_value());
        EXPECT_TRUE(near(out->a, {50.0f, 50.0f}));
        EXPECT_LE(distanceToBoundary(clip, out->b), k_clip_tol);
        auto const in = clipSegmentToConvexPolygon({150.0f, 70.0f}, {50.0f, 50.0f}, clip);
        ASSERT_TRUE(in.has_value());
        EXPECT_TRUE(near(in->b, {50.0f, 50.0f}));
        EXPECT_LE(distanceToBoundary(clip, in->a), k_clip_tol);
    }
    for (auto const& clip : clipCircles()) {
        auto const out = clipSegmentToConvexPolygon({100.0f, 100.0f}, {250.0f, 120.0f}, clip);
        ASSERT_TRUE(out.has_value());
        EXPECT_TRUE(near(out->a, {100.0f, 100.0f}));
        EXPECT_LE(distanceToBoundary(clip, out->b), k_clip_tol);
    }
}

TEST(ClipSegmentToConvexPolygonTest, ADegenerateSegmentIsKeptInsideAndDroppedOutside) {
    for (auto const& clip : clipSquares()) {
        OverviewScreenPoint const in{40.0f, 60.0f};
        auto const r = clipSegmentToConvexPolygon(in, in, clip);
        ASSERT_TRUE(r.has_value());
        EXPECT_TRUE(near(r->a, in));
        EXPECT_TRUE(near(r->b, in));
        OverviewScreenPoint const far_out{100.01f, 50.0f};
        EXPECT_FALSE(clipSegmentToConvexPolygon(far_out, far_out, clip));
        OverviewScreenPoint const barely_out{100.00001f, 50.0f};
        auto const kept = clipSegmentToConvexPolygon(barely_out, barely_out, clip);
        ASSERT_TRUE(kept.has_value());
        EXPECT_TRUE(near(kept->a, barely_out));
        EXPECT_TRUE(near(kept->b, barely_out));
    }
}

TEST(ClipSegmentToConvexPolygonTest, ASegmentAlongAnEdgeGivesItsOverlap) {
    for (auto const& clip : clipSquares()) {
        auto const r = clipSegmentToConvexPolygon({-20.0f, 0.0f}, {60.0f, 0.0f}, clip);
        ASSERT_TRUE(r.has_value());
        EXPECT_TRUE(near(r->a, {0.0f, 0.0f}));
        EXPECT_TRUE(near(r->b, {60.0f, 0.0f}));
    }
}

TEST(ClipSegmentToConvexPolygonTest, ASegmentTouchingOnlyAVertexGivesOneRepeatedPoint) {
    for (auto const& clip : clipSquares()) {
        auto const r = clipSegmentToConvexPolygon({-10.0f, 10.0f}, {10.0f, -10.0f}, clip);
        ASSERT_TRUE(r.has_value());
        EXPECT_TRUE(near(r->a, {0.0f, 0.0f}));
        EXPECT_TRUE(near(r->b, {0.0f, 0.0f}));
    }
}

TEST(ClipSegmentToConvexPolygonTest, BothWindingsGiveTheSameResult) {
    std::vector<std::pair<OverviewScreenPoint, OverviewScreenPoint>> const segments = {
        {{10.0f, 20.0f}, {80.0f, 70.0f}},   {{-50.0f, 50.0f}, {150.0f, 30.0f}},
        {{50.0f, 50.0f}, {150.0f, 70.0f}},  {{-20.0f, 0.0f}, {60.0f, 0.0f}},
        {{-10.0f, 10.0f}, {10.0f, -10.0f}}, {{150.0f, 10.0f}, {180.0f, 90.0f}},
        {{-20.0f, 100.0f}, {230.0f, 90.0f}}};
    for (auto const& polys : {clipSquares(), clipCircles()}) {
        for (auto const& [sa, sb] : segments) {
            auto const one = clipSegmentToConvexPolygon(sa, sb, polys[0]);
            auto const other = clipSegmentToConvexPolygon(sa, sb, polys[1]);
            ASSERT_EQ(one.has_value(), other.has_value());
            if (!one) continue;
            EXPECT_TRUE(near(one->a, other->a));
            EXPECT_TRUE(near(one->b, other->b));
        }
    }
}

TEST(ClipSegmentToConvexPolygonTest, AViolatedPreconditionDoesNotCrash) {
    OverviewScreenPoint const a{-10.0f, 5.0f};
    OverviewScreenPoint const b{30.0f, 5.0f};
    std::vector<std::vector<OverviewScreenPoint>> const bad = {
        {},
        {{0.0f, 0.0f}},
        {{0.0f, 0.0f}, {10.0f, 10.0f}},
        {{0.0f, 0.0f}, {10.0f, 0.0f}, {20.0f, 0.0f}},
        {{0.0f, 0.0f}, {0.0f, 0.0f}, {10.0f, 0.0f}, {10.0f, 10.0f}},
        {{0.0f, 0.0f}, {20.0f, 0.0f}, {5.0f, 5.0f}, {20.0f, 20.0f}, {0.0f, 20.0f}},
    };
    for (auto const& clip : bad) {
        (void)clipSegmentToConvexPolygon(a, b, clip);
        (void)clipSegmentToConvexPolygon(a, a, clip);
    }
    SUCCEED();
}

}  // namespace
}  // namespace unbound::render
