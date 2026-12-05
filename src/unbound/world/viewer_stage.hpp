/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/world/map_data.hpp"
#include "unbound/structure/layer_style.hpp"

namespace unbound {

/// The pillar's top above the ground at the origin (mm).
inline constexpr double k_stage_pillar_height_mm = 1000.0;
/// The pillar's radius as a share of the heavy suit's capsule radius.
inline constexpr double k_stage_pillar_radius_share = 11.0 / 10.0;
/// How far the pillar's bottom sits below the ground at the origin (mm).
inline constexpr double k_stage_pillar_sink_mm = 500.0;
/// The stage's width and depth (m), centred on the origin.
inline constexpr double k_stage_extent_m = 1000.0;
/// The stage's terrain cell size (m).
inline constexpr double k_stage_cell_m = 5.0;
/// The hills' fill colour (moss green).
inline constexpr LayerRgba k_stage_ground_color{0.33f, 0.42f, 0.20f, 1.0f};
/// The pillar's fill colour (bright neutral grey).
inline constexpr LayerRgba k_stage_pillar_color{0.82f, 0.82f, 0.82f, 1.0f};
/// The stage's sky colour (dark neutral grey).
inline constexpr LayerRgba k_stage_sky_color{0.16f, 0.16f, 0.16f, 1.0f};

/// \brief The stage ground height (mm) at (`x_mm`, `y_mm`): `600 (cos(2 pi x / 80000) cos(2 pi y
///   / 64000) - 1) + 200 (cos(2 pi (x + y) / 37000) - 1)`; 0 at the origin, in [-1600, 0]
///   everywhere, symmetric under (x, y) -> (-x, -y). Pure.
[[nodiscard]] double stageGroundHeightMm(double x_mm, double y_mm);

/// \brief The viewers' stage: moss-green rolling hills `width_m = depth_m = 1000` (5 m cells,
///   201 x 201 points, centred on the origin, heights `stageGroundHeightMm` at the grid points,
///   the unit normals of its analytic gradient, fill `k_stage_ground_color`, grid and height-line
///   alpha 0), one grey cylinder (`k_frustum`, both radii `11/10 * suit::describe(k_heavy).radius`,
///   axis through the origin, from z = -500 to z = 1000 mm, fill `k_stage_pillar_color`, grid and
///   outline alpha 0), and `sky_color` = `k_stage_sky_color`. No regions, zones, spawn zones or
///   objectives; no play bounds (the whole extent); region index built.
///   Grid point (i, j) stands at x = -500 m + 5 m * i, y = -500 m + 5 m * j (row-major, j outer);
///   its stored height is `stageGroundHeightMm` there. Between grid points the ground is the
///   map's usual interpolation of those samples (`sampleGround`), so it can differ from
///   `stageGroundHeightMm` off the grid points.
///   `spawnSurfaceHeight(map, 0, 0)` is 1000 mm; away from the pillar it is the ground.
///   Deterministic (two calls are equal), pure.
[[nodiscard]] GameMap viewerStageMap();

}  // namespace unbound
