/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "src/unbound/overview/overview.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "unbound/common/suit/suit_type.hpp"

// Pure fit/projection/symbol-size math for the `minimap` HUD element: a
// rect showing the whole play field or `range` metres around the viewer, north-up or heading-up.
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
/// \brief A minimap beam's line width in px at symbol scale 1 (times overviewSymbolScale).
inline constexpr float k_overview_beam_width_px = 2.0f;
inline constexpr float k_overview_blast_min_radius_px = 3.0f;
inline constexpr float k_overview_agent_fill_luma = 0.16f;
inline constexpr float k_overview_flag_height_px = 12.0f;
inline constexpr float k_overview_flag_rim_px = 1.0f;
inline constexpr float k_overview_structure_outline_px = 1.0f;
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
    /// World offsets from the centre turn by this angle (counter-clockwise: world +x toward +y)
    /// before the y flip; 0 = north-up (world +y is screen up).
    double rotation_rad = 0.0;
};

/// \brief How many straight edges approximate a round minimap -- engineering choice: the
///   polygon's sagitta is 0.11 px at a 180 px element and 0.27 px at 450 px.
inline constexpr int k_minimap_circle_segments = 64;

/// \brief The play field the minimap frames: `*play_field` when set, else the map extent as a
///   rectangle `[-map_width_mm / 2, +map_width_mm / 2] x [-map_depth_mm / 2, +map_depth_mm / 2]`.
/// \pre map_width_mm > 0 && map_depth_mm > 0 (only read when `play_field` is nullopt); a set
///   `play_field` is well-formed (rectangle min < max on both axes, or circle radius > 0).
///   Pure.
[[nodiscard]] PlayBoundsMm minimapField(std::optional<PlayBoundsMm> const& play_field,
                                        double map_width_mm, double map_depth_mm);

/// \brief One screen point in element pixels.
struct OverviewScreenPoint {
    float x = 0.0f;
    float y = 0.0f;
};

/// \brief World (x, y) mm -> screen: with `(dx, dy) = p - center` and `θ = view.rotation_rad`,
///   `rx = dx cosθ - dy sinθ`, `ry = dx sinθ + dy cosθ`, the point is `(left + width / 2 + rx *
///   pixels_per_mm, top + height / 2 - ry * pixels_per_mm)` -- y flipped, screen y grows down.
///   `rotation_rad == 0`: world +y is screen up. Pure.
[[nodiscard]] OverviewScreenPoint overviewToScreen(OverviewView const& view, double x_mm,
                                                   double y_mm);

/// \brief A world direction (x, y) as a screen offset through `view`'s rotation and y flip, no
///   scale: `(rx, -ry)` with `rx`, `ry` as in overviewToScreen. Length is preserved; (0, 0) gives
///   (0, 0). So `overviewToScreen(view, p + t * d) - overviewToScreen(view, p) == t *
///   pixels_per_mm * overviewDirectionToScreen(view, d)`. Pure.
[[nodiscard]] OverviewScreenPoint overviewDirectionToScreen(OverviewView const& view, double x,
                                                            double y);

/// \brief Where the minimap centres and turns: the viewer's world position and its facing yaw
///   (render/camera3d.hpp convention; nullopt = no facing known).
struct MinimapViewer {
    double x_mm = 0.0;
    double y_mm = 0.0;
    std::optional<double> heading_yaw;
};

/// \brief One minimap draw's geometry.
struct MinimapFrame {
    HudRect rect;        ///< background, clip rect and map area
    OverviewView view;   ///< world -> screen through `rect` (left/top/width/height are `rect`'s)
    bool round = false;  ///< draw `field`'s outline as the shape (disc background, clipped terrain)
};

/// \brief The `minimap` element `e`'s rect, scale, centre and rotation over `field`.
/// \detail With `R = resolveHudRect(e, viewport_w, viewport_h, 0, 0)`, `A = boundsAabb(field)`,
///   `W`, `D` its width and depth (mm) and `n = e.range_m * 1000`:
///   - Heading-up (`e.heading_up`, `viewer` set and `viewer->heading_yaw` set): `rect = R`;
///     `view.rotation_rad = π/2 - *viewer->heading_yaw` (the facing is screen up); centre =
///     (`viewer->x_mm`, `viewer->y_mm`); `pixels_per_mm = min(R.w, R.h) / (2 * min(n, max(W, D)
///     / 2))`; `round = false`.
///   - Otherwise north-up, `rotation_rad = 0`: `rect` = the largest rect of aspect `W : D` inside
///     `R` (when `R.w / W <= R.h / D` its width is `R.w` and height `D * R.w / W`, else height
///     `R.h` and width `W * R.h / D`), its point at `e.pivot` on the same point of `R`;
///     `fit = min(rect.w / W, rect.h / D)`. Without `viewer`: `pixels_per_mm = fit`, centre =
///     A's centre. With `viewer`: `pixels_per_mm = max(fit, min(rect.w, rect.h) / (2 n))`; per
///     axis with half-window `h = rect.w / (2 pixels_per_mm)` (x) or `rect.h / (2
///     pixels_per_mm)` (y): centre = A's midpoint on that axis when `A.min + h >= A.max - h`,
///     else the viewer's coordinate clamped to `[A.min + h, A.max - h]` -- the window never
///     leaves A. `round` = `field` is a circle and `pixels_per_mm == fit`.
///   So for `n >= min(W, D) / 2` north-up gives the whole-field frame (A centred, touching two
///   opposite sides of `rect`) wherever the viewer is; a circle field then draws round. Pure.
/// \pre viewport_w > 0 && viewport_h > 0; e.width > 0 && e.height > 0; e.range_m > 0; `field`
///   well-formed (minimapField); a set `viewer` lies inside A (play bounds clamp suits).
[[nodiscard]] MinimapFrame minimapFrame(HudElement const& e, float viewport_w, float viewport_h,
                                        PlayBoundsMm const& field,
                                        std::optional<MinimapViewer> const& viewer);

/// \brief The outline of `field` in screen points through `view` (overviewToScreen), clockwise
///   on screen (y down: a positive shoelace sum), as ImGui's filled shapes need.
/// \detail Rectangle: 4 points, the field's corners (min_x, max_y), (max_x, max_y),
///   (max_x, min_y), (min_x, min_y) -- top-left, top-right, bottom-right, bottom-left on screen.
///   Circle: `k_minimap_circle_segments` points, point `i` the world point at angle
///   `-2 pi i / k_minimap_circle_segments` from world +x on the circle (centre + radius *
///   (cos, sin)), so point 0 is the field's east point and the sequence runs east, south, west,
///   north; every point lies on the circle (the polygon is inscribed). No point is repeated.
///   Through `view`'s rotation: the points are `overviewToScreen` of the same world points, so a
///   rotated view keeps the order and the clockwise winding. Pure.
/// \pre `field` well-formed; `view.pixels_per_mm > 0`.
[[nodiscard]] std::vector<OverviewScreenPoint> minimapFieldOutline(OverviewView const& view,
                                                                   PlayBoundsMm const& field);

/// \brief The intersection of two convex polygons in the plane (Sutherland-Hodgman, `subject`
///   clipped by each edge of `clip`).
/// \detail A point on a `clip` edge counts as inside. The result's vertices are `subject`
///   vertices inside `clip`, `clip` vertices inside `subject`, or crossings of a `subject` edge
///   with a `clip` edge, in `subject`'s orientation; consecutive vertices closer than 1e-4
///   (also the last and the first) are merged into one. `clip` may wind either way. Cases:
///   `subject` inside `clip` -> `subject`'s vertices, possibly starting at a different vertex;
///   `clip` inside `subject` -> `clip`'s vertices in `subject`'s orientation; the
///   intersection's area below 1e-6 (disjoint, touching at a point or along an edge) -> an
///   empty vector, as is any result with fewer than 3 vertices. Pure.
/// \pre Both polygons convex, at least 3 vertices, area > 0, no repeated consecutive vertex.
///   A violated precondition gives an unspecified polygon (no throw, no crash).
[[nodiscard]] std::vector<OverviewScreenPoint> clipConvexPolygon(
    std::span<OverviewScreenPoint const> subject, std::span<OverviewScreenPoint const> clip);

/// \brief A segment in element pixels, from `a` to `b`.
struct OverviewScreenSegment {
    OverviewScreenPoint a;
    OverviewScreenPoint b;
};

/// \brief The part of the segment `a`-`b` that lies inside the convex polygon `clip`
///   (Cyrus-Beck), or nullopt when no point of the segment is inside.
/// \detail With `P(t) = a + t (b - a)`, the result is `{P(t0), P(t1)}`, where t0 <= t1 are the
///   smallest and largest `t` in [0, 1] with `P(t)` inside. A point on an edge, or within 1e-4 px
///   outside it, counts as inside. So: a segment wholly inside comes back as `{a, b}`; a crossing
///   segment comes back cut at the edges, `a`'s side first; a segment touching only a vertex comes
///   back as one repeated point; a segment along an edge comes back as its overlap with that edge.
///   `a == b` gives `{a, a}` when `a` is inside, else nullopt. `clip` may wind either way. Pure.
/// \pre `clip` is convex with at least 3 vertices, area > 0 and no repeated consecutive vertex
///   (minimapFieldOutline's output qualifies). A violated precondition gives an unspecified
///   result (no throw, no crash).
[[nodiscard]] std::optional<OverviewScreenSegment> clipSegmentToConvexPolygon(
    OverviewScreenPoint a, OverviewScreenPoint b, std::span<OverviewScreenPoint const> clip);

/// \brief Whether the world rectangle [x0_mm, x1_mm] x [y0_mm, y1_mm] lies inside `field`'s
///   minimap outline, so it needs no clipping.
/// \detail Rectangle field: all four corners pass `boundsContain`. Circle field: all four corners
///   lie within `radius_mm * cos(pi / k_minimap_circle_segments)` of the centre (edges
///   inclusive) -- the inscribed polygon's inradius, so a true answer means the rectangle is
///   inside the drawn polygon. A false answer does not mean disjoint. Pure.
/// \pre x0_mm <= x1_mm && y0_mm <= y1_mm; `field` well-formed.
[[nodiscard]] bool minimapCellInsideField(PlayBoundsMm const& field, double x0_mm, double y0_mm,
                                          double x1_mm, double y1_mm);

/// \brief The symbol scale for a view: `clamp(min(width, height) / k_overview_reference_px,
///   k_overview_symbol_scale_min, k_overview_symbol_scale_max)`, so a 180 px element draws at 1.
[[nodiscard]] float overviewSymbolScale(OverviewView const& view);

/// \brief Screen half-extent of an agent's overview symbol: the capsule's real radius at the
///   view's scale (`suit::describe(suit).radius * view.pixels_per_mm`), but never below half a
///   readable lowercase letter (`k_overview_em_per_font * font_size_px / 2`).
/// \detail The two terms are combined with `max`, so whichever is larger wins: at whole-map/large
///   `range` views the true-scale term is tiny and the readable floor wins; as `range` shrinks (or
///   the element grows) the true-scale term overtakes it and the disc reads at the capsule's actual
///   footprint. `view.pixels_per_mm == 0` degenerates to the floor alone.
/// \pre `font_size_px > 0`; `view.pixels_per_mm >= 0`; `suit` is one of the three suit::SuitType
///   values (not `k_count`).
[[nodiscard]] float overviewAgentRadiusPx(suit::SuitType suit, OverviewView const& view,
                                          float font_size_px);

/// \brief The minimap heading tick direction for one agent, as a unit (x, y) in WORLD space -- the
///   caller must carry it through the same world -> screen mapping `overviewToScreen` uses
///   (overviewDirectionToScreen: rotation and y flip) before treating it as a screen-space offset.
///   Pure.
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

/// \brief The four overview symbol shapes.
enum class OverviewSymbolShape : std::uint8_t { k_triangle, k_disc, k_rounded_square, k_ring };

/// \brief `k_ring` when `sparse` (suit not known well enough to show), else light ->
///   `k_triangle`, medium -> `k_disc`, heavy -> `k_rounded_square`. Pure.
/// \pre `suit` is one of the three suit::SuitType values (not `k_count`).
[[nodiscard]] OverviewSymbolShape overviewSymbolShape(suit::SuitType suit, bool sparse);

/// \brief Points of a disc or ring outline -- engineering choice (sagitta 0.43 px at 50 px).
inline constexpr int k_overview_symbol_circle_segments = 24;
/// \brief Rounded square corner radius as a fraction of the half-side -- engineering choice.
inline constexpr float k_overview_square_corner_fraction = 0.35f;
/// \brief Arc segments per rounded corner (5 points each) -- engineering choice.
inline constexpr int k_overview_square_corner_segments = 4;
/// \brief Dark rim around a filled symbol, px before the symbol scale -- engineering choice.
inline constexpr float k_overview_symbol_rim_px = 1.0f;

/// \brief The outline of `shape` with half-extent `radius_px`, as screen offsets from the symbol
///   centre (screen y down), convex, clockwise on screen (positive shoelace sum), no point
///   repeated.
/// \detail `k_disc`/`k_ring`: `k_overview_symbol_circle_segments` points, point i at
///   `radius_px * (cos a, sin a)`, `a = 2 pi i / k_overview_symbol_circle_segments`.
///   `k_rounded_square`: axis-aligned, `forward` ignored; half-side `radius_px`, corner radius `c
///   = k_overview_square_corner_fraction * radius_px`; `4 * (k_overview_square_corner_segments +
///   1)` points, each corner an arc of radius c about `(±(radius_px - c), ±(radius_px - c))`;
///   every point has `|x| <= radius_px` and `|y| <= radius_px`, and both bounds are reached on
///   both axes. `k_triangle`: with `f` = `forward` normalised ((0, -1), screen up, when `forward`
///   has length 0) and `p = (-f.y, f.x)`: the three points `f * radius_px` (tip),
///   `-f * radius_px + p * radius_px` and `-f * radius_px - p * radius_px`, in clockwise order.
///   Pure.
/// \pre radius_px > 0.
[[nodiscard]] std::vector<OverviewScreenPoint> overviewSymbolOutline(OverviewSymbolShape shape,
                                                                     float radius_px,
                                                                     OverviewScreenPoint forward);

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

/// \brief How long a spot ping runs (2 s).
inline constexpr std::int64_t k_spot_ping_duration_ns = 2'000'000'000;
/// \brief The ping ring's world radius at age 0 (100 m).
inline constexpr double k_spot_ping_radius_mm = 100'000.0;
/// \brief One on/off cycle of the spotted symbol's pulse (2 Hz).
inline constexpr std::int64_t k_spot_ping_pulse_period_ns = 500'000'000;

/// \brief Whether a ping of `age_ns` is running: `0 <= age_ns < k_spot_ping_duration_ns`. Pure.
[[nodiscard]] bool spotPingActive(std::int64_t age_ns);

/// \brief The ping ring's screen radius: `max(symbol_radius_px, k_spot_ping_radius_mm * (1 - f) *
///   pixels_per_mm)` with `f = clamp(age_ns / k_spot_ping_duration_ns, 0, 1)` -- 100 m at the
///   view's scale at age 0 (a negative age counts as 0), shrinking linearly, never inside the
///   target's symbol, exactly `symbol_radius_px` from the duration on. Non-increasing in
///   `age_ns`. Pure.
/// \pre pixels_per_mm >= 0; symbol_radius_px >= 0.
[[nodiscard]] float spotPingRadiusPx(std::int64_t age_ns, double pixels_per_mm,
                                     float symbol_radius_px);

/// \brief Whether the spotted symbol shows the ping colour now: `spotPingActive(age_ns)` and
///   `age_ns % k_spot_ping_pulse_period_ns < k_spot_ping_pulse_period_ns / 2` -- on first, 4
///   on-phases over the duration. Pure.
[[nodiscard]] bool spotPingPulseOn(std::int64_t age_ns);

}  // namespace unbound::render
