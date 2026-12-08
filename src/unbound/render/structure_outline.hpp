/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "src/unbound/render/detail_level.hpp"

// The screen-space edge rule of the structure outline: which pixel of the outline surfaces (a
// structure-only position and normal target) carries a line. structure.frag implements the same
// rule on the GPU; this is its written definition. Pure.
namespace unbound::render3d {

/// \brief Smallest angle (degrees) between two surfaces' normals that draws an outline between
/// them.
inline constexpr double k_outline_crease_deg = 15.0;
/// \brief A step off the plane draws once it exceeds this many neighbour distances on screen.
inline constexpr float k_outline_step_px = 1.0f;
/// \brief Steps up to this size (mm) never draw, at any distance.
inline constexpr float k_outline_min_step_mm = 2.0f;
/// \brief How many times the distance spread of two samples one neighbour distance from a shared
///   edge may be exceeded before two surfaces no longer count as meeting in an inner corner.
inline constexpr float k_outline_concave_reach = 2.0f;
/// \brief The smallest cosine between a surface's normal and the direction to the camera that
///   outlineSurfacesMeetConcave reckons with; a more grazing surface counts as this.
inline constexpr float k_outline_min_facing = 0.05f;
/// \brief The target height (px) at which outlines are one pixel wide.
inline constexpr std::uint32_t k_outline_reference_height_px = 720;

/// \brief One G-buffer texel of the outline surfaces.
/// \detail `offset_mm` is the surface point minus the camera position (world mm); `normal` is the
///   unit smooth normal turned to face the camera. `covered` false means no structure at that
///   texel.
struct OutlineSample {
    bool covered = false;
    std::array<float, 3> offset_mm{};
    std::array<float, 3> normal{};
};

/// \brief The neighbour distance and line width (px) for a render target `height_px` tall.
/// \detail `max(1, floor(height_px / k_outline_reference_height_px + 0.5))`: 1 below 1080, 2 at
///   1080 to 1799, 3 at 1800 to 2519. Pure.
[[nodiscard]] int outlineRadiusPx(std::uint32_t height_px);

/// \brief The size (mm) of one pixel at `distance_mm` from the camera.
/// \detail `scale.ortho_px_per_mm > 0`: `1 / ortho_px_per_mm`, whatever the distance. Else
///   `scale.px_per_radian > 0`: `max(distance_mm, 1) / px_per_radian`. Else (unset scale): 0. Pure.
[[nodiscard]] float outlineFootprintMm(DetailScale const& scale, float distance_mm);

/// \brief Whether two covered samples continue one surface (no outline between them).
/// \pre `p.covered` and `q.covered`; normals unit length; `radius_px >= 1`, `footprint_mm >= 0`.
/// \detail True iff `dot(p.normal, q.normal) >= cos(k_outline_crease_deg)` AND
///   `max(|dot(p.normal, q.offset_mm - p.offset_mm)|, |dot(q.normal, p.offset_mm - q.offset_mm)|)
///   <= max(k_outline_min_step_mm, k_outline_step_px * radius_px * footprint_mm)`. Symmetric in p
///   and q. Pure.
[[nodiscard]] bool outlineSurfacesJoin(OutlineSample const& p, OutlineSample const& q,
                                       float footprint_mm, int radius_px);

/// \brief Whether two covered samples that do not join lie on two surfaces meeting in a concave
///   (inner) corner between them, as a floor and the wall standing on it.
/// \pre `p.covered` and `q.covered`; normals unit length; `radius_px >= 1`, `footprint_mm >= 0`.
/// \detail True iff each sample lies on the camera's side of the other's plane,
///   `dot(q.normal, p.offset_mm - q.offset_mm) > 0` and `dot(p.normal, q.offset_mm - p.offset_mm)
///   > 0`, AND their distances from the camera differ by no more than two samples `radius_px`
///   pixels from the shared edge can: `abs(|p.offset_mm| - |q.offset_mm|) <=
///   k_outline_concave_reach * radius_px * footprint_mm * (grazing(p) + grazing(q))`, with
///   `grazing(s) = sqrt(1 - f * f) / f` and `f = clamp(dot(s.normal, -s.offset_mm) /
///   max(|s.offset_mm|, 1), k_outline_min_facing, 1)`. An outer corner has both dot products
///   negative. A surface in front of another usually has one of each sign, but a near-horizontal
///   top in front of a set-back surface rising above the top's plane (a ledge before a wall) has
///   both positive; then only the distance clause excludes it, and only when the gap exceeds the
///   reach. Symmetric in p and q. Pure.
[[nodiscard]] bool outlineSurfacesMeetConcave(OutlineSample const& p, OutlineSample const& q,
                                              float footprint_mm, int radius_px);

/// \brief Whether the outline draws at sample `p`, given its four neighbours `radius_px` pixels
///   away (+x, -x, +y, -y in any order) and the four samples `beyond` them, `2 * radius_px` pixels
///   away in the same directions and the same order.
/// \pre Normals of covered samples unit length; `radius_px >= 1`, `footprint_mm >= 0`.
/// \detail False when `p` is not covered. Otherwise true iff some neighbour q with its beyond
///   sample b gives a line. q gives no line when b is covered and
///   `outlineSurfacesJoin(p, b, footprint_mm, radius_px)`: p's surface continues past q, so q is a
///   crack or a sliver no wider than `radius_px` pixels, not an edge. Otherwise q gives a line
///   when it is not covered, or when `!outlineSurfacesJoin(p, q, footprint_mm, radius_px)` and p
///   is on the drawing side: with `outlineSurfacesMeetConcave(p, q, footprint_mm, radius_px)` the
///   farther one, `|p.offset_mm| >= |q.offset_mm|`, else (an outer corner, or one surface in front
///   of another) the nearer one, `|p.offset_mm| <= |q.offset_mm|`; on a tie both sides draw.
///   Either choice puts the line on the sample whose distance is closer to the shared edge's, so
///   along an edge the line is one unbroken run `radius_px` wide, in an inner corner as on an
///   outer one. A caller passes `p` itself for a neighbour outside the target and an uncovered
///   sample for a beyond sample outside it. structure.frag implements exactly this rule. Pure.
[[nodiscard]] bool outlineEdgeAt(OutlineSample const& p,
                                 std::span<OutlineSample const, 4> neighbours,
                                 std::span<OutlineSample const, 4> beyond, float footprint_mm,
                                 int radius_px);

/// \brief `outlineEdgeAt` with every beyond sample uncovered: no neighbour is taken for a crack.
/// \pre As the five-argument overload.
/// \todo ISSUE 26-11-28-03 Screen-space outline: slivers and tiny steps still draw stray pixels
[[nodiscard]] bool outlineEdgeAt(OutlineSample const& p,
                                 std::span<OutlineSample const, 4> neighbours, float footprint_mm,
                                 int radius_px);

}  // namespace unbound::render3d
