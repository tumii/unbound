#pragma once

#include <array>
#include <optional>
#include <utility>

#include "src/unbound/physics/overview.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/render/hud_layout.hpp"

// Pure fit/projection/symbol-size math for the `minimap` HUD element: a
// rect showing either the whole map or `range` metres around the viewer.
// No ImGui, no SDL, no drawing -- render/hud.cpp's drawMinimapElement is
// the one consumer that turns this into ImDrawList calls.

namespace unbound::render {

inline constexpr float k_overview_reference_px = 180.0f;
inline constexpr float k_overview_symbol_scale_min = 0.75f;
inline constexpr float k_overview_symbol_scale_max = 2.5f;
inline constexpr std::array<float, 3> k_overview_suit_radius_px{3.5f, 4.5f, 5.5f};
inline constexpr std::array<float, 3> k_overview_suit_fill_luma{0.92f, 0.66f, 0.40f};
inline constexpr float k_overview_team_ring_px = 1.5f;
inline constexpr float k_overview_viewer_ring_px = 1.0f;
inline constexpr float k_overview_heading_tick_factor = 2.5f;
inline constexpr float k_overview_shot_radius_px = 1.5f;
inline constexpr float k_overview_blast_min_radius_px = 3.0f;

/// \brief The world -> element-pixel mapping of one minimap draw: the element rect, the scale and
///   the world point shown at the rect's centre.
struct OverviewView {
    float left = 0.0f;
    float top = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    double pixels_per_mm = 0.0;
    double center_x_mm = 0.0;
    double center_y_mm = 0.0;
};

/// \brief Fits a map of `map_width_mm` x `map_depth_mm` into `rect`.
/// \detail `range_m <= 0`: the whole map, `pixels_per_mm = min(rect.w / map_width_mm, rect.h /
///   map_depth_mm)` (letterboxed, centre = (0, 0), `center_*_mm` arguments ignored). `range_m >
///   0`: `pixels_per_mm = rect.w / (range_m * 1000)` and the view is centred on
///   (`center_x_mm`, `center_y_mm`) -- the caller passes the viewer's position (or (0, 0) when
///   there is none); the centre is NOT clamped to the map, so a viewer at the map edge sees the
///   outside as background. Pure.
/// \pre rect.w > 0 && rect.h > 0 && map_width_mm > 0 && map_depth_mm > 0.
[[nodiscard]] OverviewView fitOverviewView(HudRect const& rect, double map_width_mm,
                                           double map_depth_mm, double range_m, double center_x_mm,
                                           double center_y_mm);

/// \brief One screen point in element pixels.
struct OverviewScreenPoint {
    float x = 0.0f;
    float y = 0.0f;
};

/// \brief World (x, y) mm -> screen: `rect centre + (p - center) * pixels_per_mm`, y unflipped
///   (+y world is +y screen, the bird's-eye convention). Pure.
[[nodiscard]] OverviewScreenPoint overviewToScreen(OverviewView const& view, double x_mm,
                                                   double y_mm);

/// \brief The symbol scale for a view: `clamp(min(width, height) / k_overview_reference_px,
///   k_overview_symbol_scale_min, k_overview_symbol_scale_max)`, so a 180 px element draws at 1.
[[nodiscard]] float overviewSymbolScale(OverviewView const& view);

/// \brief `k_overview_suit_radius_px[suit] * symbol_scale`.
/// \pre `suit` is one of the three SuitType values.
[[nodiscard]] float overviewSuitRadiusPx(SuitType suit, float symbol_scale);

/// \brief The minimap heading tick direction for one agent, as a unit (x, y) already usable as a
///   screen-space offset (i.e. directly scalable and added to a screen point, with no further call
///   to `overviewToScreen` needed). Pure.
/// \detail `viewer_heading_yaw` set (only ever meaningful for the row whose `OverviewAgent::
///   is_viewer` is true -- `HudState::viewer_heading_yaw_override`, `nullopt` for every other
///   agent): `(cos(yaw), -sin(yaw))`, where `yaw` is world yaw per render/camera3d.hpp's convention
///   (0 => world +x, increasing yaw turns toward world +y, i.e. toward the agent's own left).
///   `overviewToScreen` maps world (x, y) to screen (x, y) unflipped, and screen y grows downward
///   (`OverviewFrame`'s "bird's-eye convention", physics/overview.hpp) -- a mirror of the
///   "north-up, y-up" reading a raw (cos, sin) turning left would need to sweep counter-clockwise
///   on screen, so the y term is negated here to keep the on-screen sweep direction matching the
///   way the viewer actually turns (left turn -> counter-clockwise tick) rather than the literal
///   screen location of world +y. `viewer_heading_yaw` unset: `agent.heading_milli_x/y` unreflected
///   (as milli-units), because that value must instead point at the world offset the agent's dot is
///   about to move to next tick -- position and this fallback both go through the same unflipped
///   `overviewToScreen`, so reflecting one without the other would point it away from the agent's
///   actual path.
[[nodiscard]] std::pair<double, double> minimapHeadingDirection(
    OverviewAgent const& agent, std::optional<double> viewer_heading_yaw);

}  // namespace unbound::render
