#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <utility>

#include "src/unbound/overview/overview.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "unbound/common/suit/suit_type.hpp"

// Pure fit/projection/symbol-size math for the `minimap` HUD element: a
// rect showing either the whole map or `range` metres around the viewer.
// No ImGui, no SDL, no drawing -- render/hud.cpp's drawMinimapElement is
// the one consumer that turns this into ImDrawList calls.

namespace unbound::render {

inline constexpr float k_overview_reference_px = 180.0f;
inline constexpr float k_overview_symbol_scale_min = 0.75f;
inline constexpr float k_overview_symbol_scale_max = 2.5f;
// Typographic rule of thumb: a font's x-height (a lowercase letter's readable extent) is roughly
// half its nominal size -- the readable-floor half of overviewAgentRadiusPx's max().
inline constexpr float k_overview_em_per_font = 0.5f;
inline constexpr float k_overview_team_ring_px = 1.5f;
inline constexpr float k_overview_viewer_ring_px = 1.0f;
inline constexpr float k_overview_heading_tick_factor = 2.5f;
/// Length of each minimap FOV ray, in multiples of the agent's disc radius, measured outward from
/// the viewer ring -- engineering choice, today's heading-tick length.
inline constexpr float k_overview_fov_ray_length_factor = 2.5f;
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
// At the shipped 180 px minimap reference size the suit glyph reads as a smudge (heavy's bars
// merge) -- these floors give the medium/heavy glyphs a screen-space minimum, growing the disc to
// fit rather than shrinking the glyph below legibility.
inline constexpr float k_overview_glyph_min_px = 8.5f;
inline constexpr float k_overview_glyph_min_bar_thickness_px = 2.0f;
inline constexpr float k_overview_glyph_min_bar_gap_px = 2.0f;
inline constexpr float k_overview_glyph_min_ring_px = 1.0f;
// A dot drawn below ~2 px radius renders as a faint, broken patch rather than a solid mark (ImGui's
// circle fill has too few pixels to anti-alias cleanly), and at the shipped floor
// (`overviewAgentRadiusPx`'s readable-em floor, ~3.25 px at a 13 px HUD font) the naive
// `k_overview_glyph_extent * radius_px / 2` dot lands under 1 px -- this is the light suit's own
// screen-space minimum (a dot IS legible at small sizes in the abstract, but not below this: it
// reads as a hollow ring instead of a mark). The disc grows (see overviewSuitGlyph's light branch)
// only enough to hold a dot of exactly this radius, so a radius_px already large enough for a solid
// dot on its own (~6.67 px, see the light branch's own derivation) is left untouched -- the
// true-scale zoomed-in glyph this floor does not need to touch stays exactly as it already reads.
inline constexpr float k_overview_light_dot_min_px = 2.0f;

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

/// \brief The rect the `minimap` element `e` draws its background, border, clip and map in.
/// \detail With `R = resolveHudRect(e, viewport_w, viewport_h, 0, 0)`:
///   - `e.range_m > 0`: `R`.
///   - otherwise the largest rect of the map's aspect `map_width_mm : map_depth_mm` inside
///     `R`: when `R.w / map_width_mm <= R.h / map_depth_mm` its width is exactly `R.w` and its
///     height `map_depth_mm * R.w / map_width_mm`, else its height is exactly `R.h` and its
///     width `map_width_mm * R.h / map_depth_mm`. It is placed like `R`: the point of the
///     rect at `e.pivot` coincides with the same point of `R` (a top-left pivot keeps the
///     top-left corner, a centre pivot the centre).
///   A square map in a square element gives `R`. Pure.
/// \pre viewport_w > 0 && viewport_h > 0; e.width > 0 && e.height > 0; map_width_mm > 0 &&
///   map_depth_mm > 0.
[[nodiscard]] HudRect minimapDrawRect(HudElement const& e, float viewport_w, float viewport_h,
                                      double map_width_mm, double map_depth_mm);

/// \brief The symbol scale for a view: `clamp(min(width, height) / k_overview_reference_px,
///   k_overview_symbol_scale_min, k_overview_symbol_scale_max)`, so a 180 px element draws at 1.
[[nodiscard]] float overviewSymbolScale(OverviewView const& view);

/// \brief Screen radius of an agent's minimap disc: the capsule's real radius at the view's scale
///   (`suit::describe(suit).radius * view.pixels_per_mm`), but never below half a readable
///   lowercase letter (`k_overview_em_per_font * font_size_px / 2`).
/// \detail The two terms are combined with `max`, so whichever is larger wins: at whole-map/large
///   `range` views the true-scale term is tiny and the readable floor wins; as `range` shrinks (or
///   the element grows) the true-scale term overtakes it and the disc reads at the capsule's actual
///   footprint. `view.pixels_per_mm == 0` degenerates to the floor alone.
/// \pre `font_size_px > 0`; `view.pixels_per_mm >= 0`; `suit` is one of the three suit::SuitType
///   values (not `k_count`).
[[nodiscard]] float overviewAgentRadiusPx(suit::SuitType suit, OverviewView const& view,
                                          float font_size_px);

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

/// \brief The heading override for the minimap's viewer row
/// (HudState::viewer_heading_yaw_override):
///   `own_heading_yaw` when it has a value (the ego itself is the viewer); otherwise
///   `yawFromQuantum(*followed_view_yaw)` (world yaw, as minimapHeadingDirection reads it) when
///   `followed_view_yaw` has a value (the viewer follows an agent: its replicated
///   AgentLook::view_yaw); otherwise nullopt (the row keeps its velocity heading). Pure.
[[nodiscard]] std::optional<double> minimapViewerHeadingYaw(
    std::optional<double> own_heading_yaw, std::optional<std::uint16_t> followed_view_yaw);

/// \brief One edge of the viewer's field of view on the minimap, in screen offsets from the disc
///   centre (screen y down).
struct MinimapFovRay {
    OverviewScreenPoint from;
    OverviewScreenPoint to;
};

/// \brief The two edges of a `horizontal_fov_deg` wide field of view centred on the world-space
///   facing (`heading_x`, `heading_y`), as screen offsets from the disc centre. Pure.
/// \detail `[0]` is the left edge: the facing rotated by +fov/2 in world yaw (render/camera3d.hpp:
///   increasing yaw turns from world +x toward world +y); `[1]` the right edge, rotated by -fov/2.
///   Each ray starts `inner_radius_px` from the centre and ends `outer_radius_px` from it along its
///   edge. World (x, y) maps to screen (x, -y), the same flip `overviewToScreen` applies, so the
///   bisector of the two rays is the facing's own screen direction and the angle between them is
///   the fov. `inner_radius_px == 0` is allowed: both rays then start at the centre.
/// \pre (`heading_x`, `heading_y`) has unit length; 0 < `horizontal_fov_deg` < 180;
///   0 <= `inner_radius_px` < `outer_radius_px`.
[[nodiscard]] std::array<MinimapFovRay, 2> minimapFovRays(double heading_x, double heading_y,
                                                          double horizontal_fov_deg,
                                                          float inner_radius_px,
                                                          float outer_radius_px);

/// \brief Opacity of the minimap FOV rays at their outer end -- engineering value: the rays fade
///   outward but stay far stronger than the wedge between them (raised from 0.35 so the far end
///   still reads on light terrain).
inline constexpr float k_fov_ray_far_alpha = 0.5f;
/// \brief Opacity of the dark wedge between the minimap FOV rays at the ego disc -- engineering
///   value, "slightly tint the space between the bars" (0.30: a white 0.22 tint vanished on
///   mid-grey and beige terrain).
inline constexpr float k_fov_fill_near_alpha = 0.3f;
/// \brief How opaque the black halo under each FOV ray is, as a factor of that ray segment's own
///   `FovAlpha::ray` -- engineering value, keeps the white rays readable on light ground.
inline constexpr float k_fov_ray_halo_factor = 0.8f;
/// \brief How many radial bands the FOV wedge and each ray are drawn in (per-band alpha).
inline constexpr int k_fov_bands = 8;

/// \brief Opacity of the minimap FOV rays and of the wedge between them at one radius.
struct FovAlpha {
    float ray;
    float fill;
};

/// \brief The FOV opacities at `radius_fraction` along the rays: `ray = 1 - (1 -
///   k_fov_ray_far_alpha) f`, `fill = k_fov_fill_near_alpha (1 - f)`, with `f` =
///   `radius_fraction` clamped to [0, 1] (0 at the ego disc edge, 1 at the rays' outer end).
/// \detail Below 0 reads as 0 (ray 1, fill k_fov_fill_near_alpha), above 1 as 1 (ray
///   k_fov_ray_far_alpha, fill 0); NaN is undefined. Both are non-increasing in `f`; `fill` is 0
///   at `f = 1`; `ray >= 3 * fill` for every `f`. Pure.
[[nodiscard]] FovAlpha minimapFovAlpha(double radius_fraction);

/// \brief One glyph segment in screen offsets from the disc centre (screen y down).
struct OverviewGlyphSegment {
    OverviewScreenPoint from;
    OverviewScreenPoint to;
    float thickness_px;
};

/// \brief The suit glyph drawn inside an agent's disc: a filled dot (light) or 1-2 bars
///   (medium/heavy).
struct OverviewSuitGlyph {
    bool has_dot = false;
    float dot_radius_px = 0.0f;  ///< Set iff `has_dot`; radius of the filled dot, disc-centred.
    int segment_count = 0;       ///< 0, 1 (medium) or 2 (heavy)
    std::array<OverviewGlyphSegment, 2> segments{};
    /// The radius the disc (fill circle + team/viewer rings) must draw at to contain this glyph
    /// without clipping it -- >= the `radius_px` `overviewSuitGlyph` was called with, grown only
    /// when that radius was too small to keep the glyph at its documented screen-space minimum.
    float disc_radius_px = 0.0f;
    /// True iff `disc_radius_px` was grown past the input `radius_px` -- the caller shrinks its
    /// team/viewer ring thickness to `k_overview_glyph_min_ring_px` when this is set (see
    /// `overviewGlyphRingPx`), so a still-scaled-up ring does not eat back into the room just made
    /// for the glyph.
    bool disc_grown = false;
};

/// \brief The glyph for `suit` inside a disc of `radius_px`, line thicknesses scaled by `scale`,
///   each suit grown to its own documented screen-space minimum when `radius_px` is too small to
///   hold it solid/legible.
/// \detail Light: `dot_r = max(radius_px, k_overview_light_dot_min_px / (k_overview_glyph_extent /
///   2))` (the disc radius a dot of exactly `k_overview_light_dot_min_px` needs at this glyph's
///   fixed dot-to-disc ratio); `has_dot`, `dot_radius_px = k_overview_glyph_extent * dot_r / 2`
///   (so `dot_radius_px == k_overview_light_dot_min_px` whenever `radius_px` was too small, and
///   the untouched `k_overview_glyph_extent * radius_px / 2` otherwise), no segments,
///   `disc_radius_px = dot_r`. Medium/heavy: `r = max(radius_px, k_overview_glyph_min_px)`; `e =
///   k_overview_glyph_extent * r`. Medium: one segment (0, -e)..(0, +e), thickness
///   `max(k_overview_glyph_line_px * scale, k_overview_glyph_min_bar_thickness_px)`,
///   `disc_radius_px = r`. Heavy: `thickness = max(k_overview_heavy_bar_px * scale,
///   k_overview_glyph_min_bar_thickness_px)`; `o = max(k_overview_heavy_bar_offset * r, (thickness
///   + k_overview_glyph_min_bar_gap_px) / 2)` -- the offset itself grows, at any radius/scale,
///   until the two bars' own edge-to-edge gap `2o - thickness` is at least
///   `k_overview_glyph_min_bar_gap_px`; two segments (-e, -o)..(+e, -o) and (-e, +o)..(+e, +o) at
///   that thickness, `disc_radius_px = max(r, o + thickness / 2)` (so a gap-driven offset that
///   pushes the bars past `r` grows the disc to match, never clipping them). All offsets are
///   relative to the disc centre. `disc_grown = disc_radius_px > radius_px` for every branch (so
///   `overviewGlyphRingPx` thins the ring for light exactly when its dot needed the floor, the
///   same as it already does for medium/heavy). Pure.
/// \pre radius_px > 0 && scale > 0; `suit` is one of the three suit::SuitType values.
[[nodiscard]] OverviewSuitGlyph overviewSuitGlyph(suit::SuitType suit, float radius_px,
                                                  float scale);

/// \brief The team/viewer ring thickness to draw alongside `glyph`: `ring_px * scale`, clamped
///   down to `k_overview_glyph_min_ring_px` once `glyph.disc_grown` is set.
/// \pre ring_px > 0 && scale > 0.
[[nodiscard]] float overviewGlyphRingPx(OverviewSuitGlyph const& glyph, float ring_px, float scale);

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
