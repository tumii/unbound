#pragma once

#include <array>
#include <optional>
#include <utility>

#include "src/unbound/overview/overview.hpp"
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
inline constexpr float k_overview_team_ring_px = 1.5f;
inline constexpr float k_overview_viewer_ring_px = 1.0f;
inline constexpr float k_overview_heading_tick_factor = 2.5f;
inline constexpr float k_overview_shot_radius_px = 1.5f;
inline constexpr float k_overview_blast_min_radius_px = 3.0f;
inline constexpr float k_overview_agent_fill_luma = 0.16f;
inline constexpr float k_overview_glyph_extent = 0.60f;
inline constexpr float k_overview_glyph_line_px = 1.5f;
inline constexpr float k_overview_heavy_bar_px = 2.5f;
inline constexpr float k_overview_heavy_bar_offset = 0.28f;
inline constexpr float k_overview_flag_height_px = 12.0f;
inline constexpr float k_overview_flag_rim_px = 1.0f;
inline constexpr float k_overview_structure_outline_px = 1.0f;
inline constexpr float k_overview_structure_rim_darken = 0.6f;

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

/// \brief World (x, y) mm -> screen: `rect centre + (dx, -dy) * pixels_per_mm` where `(dx, dy) = (p
///   - center)`, y FLIPPED (+y world is screen UP, the north-up map convention -- screen y itself
///   still grows downward, the ordinary top-left-origin UI convention). Pure.
[[nodiscard]] OverviewScreenPoint overviewToScreen(OverviewView const& view, double x_mm,
                                                   double y_mm);

/// \brief The symbol scale for a view: `clamp(min(width, height) / k_overview_reference_px,
///   k_overview_symbol_scale_min, k_overview_symbol_scale_max)`, so a 180 px element draws at 1.
[[nodiscard]] float overviewSymbolScale(OverviewView const& view);

/// \brief `k_overview_suit_radius_px[suit] * symbol_scale`.
/// \pre `suit` is one of the three SuitType values.
[[nodiscard]] float overviewSuitRadiusPx(SuitType suit, float symbol_scale);

/// \brief The minimap heading tick direction for one agent, as a unit (x, y) in WORLD space -- the
///   caller must carry it through the same world -> screen mapping `overviewToScreen` uses (y
///   flipped) before treating it as a screen-space offset. Pure.
/// \detail `viewer_heading_yaw` set (only ever meaningful for the row whose `OverviewAgent::
///   is_viewer` is true -- `HudState::viewer_heading_yaw_override`, `nullopt` for every other
///   agent): `(cos(yaw), sin(yaw))`, where `yaw` is world yaw per render/camera3d.hpp's convention
///   (0 => world +x, increasing yaw turns toward world +y). `viewer_heading_yaw` unset:
///   `agent.heading_milli_x/y` as milli-units, the unit velocity direction (see physics/
///   overview.hpp's OverviewAgent) -- points at the world offset the agent's dot is about to move
///   to next tick. Both branches are plain world-space (x, y): a followed remote's velocity-based
///   tick and the local viewer's own yaw-based tick therefore always agree with each other and with
///   every other world-space direction (aim, movement) drawn on the same map, since they all cross
///   into screen space through the identical `overviewToScreen` mapping.
[[nodiscard]] std::pair<double, double> minimapHeadingDirection(
    OverviewAgent const& agent, std::optional<double> viewer_heading_yaw);

/// \brief One glyph segment in screen offsets from the disc centre (screen y down).
struct OverviewGlyphSegment {
    OverviewScreenPoint from;
    OverviewScreenPoint to;
    float thickness_px;
};

/// \brief The suit glyph drawn inside an agent's disc: a filled triangle (light) or 1-2 bars.
struct OverviewSuitGlyph {
    bool has_triangle = false;
    std::array<OverviewScreenPoint, 3> triangle{};  ///< apex first, then base right, base left
    int segment_count = 0;                          ///< 0, 1 (medium) or 2 (heavy)
    std::array<OverviewGlyphSegment, 2> segments{};
};

/// \brief The glyph for `suit` inside a disc of `radius_px`, line thicknesses scaled by `scale`.
/// \detail `e = k_overview_glyph_extent * radius_px`. Light: `has_triangle`, apex (0, -e), base
///   (+0.866e, +0.5e) and (-0.866e, +0.5e), no segments. Medium: one segment (0, -e)..(0, +e),
///   thickness `k_overview_glyph_line_px * scale`. Heavy: two segments (-e, -o)..(+e, -o) and
///   (-e, +o)..(+e, +o) with `o = k_overview_heavy_bar_offset * radius_px`, thickness
///   `k_overview_heavy_bar_px * scale`. All offsets are relative to the disc centre. Pure.
/// \pre radius_px > 0 && scale > 0; `suit` is one of the three SuitType values.
[[nodiscard]] OverviewSuitGlyph overviewSuitGlyph(SuitType suit, float radius_px, float scale);

/// \brief A pennant on a pole, in screen pixels.
struct OverviewFlagSymbol {
    OverviewScreenPoint pole_base;
    OverviewScreenPoint pole_top;
    std::array<OverviewScreenPoint, 3> pennant;  ///< top, outer tip, lower attach
};

/// \brief The pennant geometry for a pole standing at `base` with height `height_px`.
/// \detail `pole_top = base - (0, height_px)`; pennant = `pole_top`, `pole_top + (0.75 h, 0.25 h)`,
///   `pole_top + (0, 0.5 h)`. Pure.
/// \pre height_px > 0.
[[nodiscard]] OverviewFlagSymbol overviewFlagSymbol(OverviewScreenPoint base, float height_px);

}  // namespace unbound::render
