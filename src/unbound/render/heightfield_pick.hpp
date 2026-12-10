/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <limits>

#include "src/unbound/render/camera3d.hpp"

// Ray/heightfield picking for the 3D render path. The respawn "map select"
// view casts a screen ray (camera3d's screenRay) at the terrain to turn a
// mouse pixel into a world point on the ground -- the 3D counterpart of the
// 2D birdsEyeScreenToWorld.
//
// Pure math over the GameMap heightfield (via world/sampleGround); no SDL, no
// GPU, no mp-units -- exercised entirely by gtest. Render-layer untyped
// convention: everything is plain-double millimetres (camera3d.hpp).

namespace unbound {
struct GameMap;
}  // namespace unbound

namespace unbound::render3d {

/// \brief Result of a ray/heightfield raymarch. `point` is meaningful only when `hit` is true.
struct HeightfieldHit {
    Vec3 point;        // world millimetres
    bool hit = false;  // false => the ray never crossed below the terrain
};

/// \brief Bisection refinement steps taken once the marching step has bracketed the first surface
///   crossing; each halves the residual interval along the ray, so 20 steps drive a 0.5 m coarse
///   step down to sub-micrometre along the ray.
inline constexpr int k_heightfield_refine_iterations = 20;

/// \brief Slack in mm added to a ground top bound before the march compares a sample against it,
///   covering the rounding of the double corner blend in `sampleGround`.
inline constexpr double k_heightfield_top_slack_mm = 1.0;

/// \brief The highest finite corner height of layer 0 of `map`'s heightfield in mm: when no
///   corner is infinite, no `sampleGround` height, on the map or off it (edge-clamped), lies above
///   it by more than rounding.
/// \detail Non-finite corners are skipped. A NaN corner is harmless (a sample that blends one
///   never counts as a crossing); with a +infinity corner the result does not bound the ground
///   near it (`loadMap` rejects non-finite heights, so a loaded map never has one). A map without
///   layers or without a finite layer-0 corner returns +infinity, which bounds nothing.
[[nodiscard]] double heightfieldTopMm(GameMap const& map);

/// \brief Raymarches `ray` against layer 0 of `map`'s heightfield and returns the first point
///   where the ray crosses from above the terrain to at/below it.
/// \detail The ray is walked in `step_mm` increments out to `max_distance_mm`. On the first step
///   whose endpoint is at/below the ground the crossing is bracketed in the previous step interval
///   and refined by bisection (k_heightfield_refine_iterations). `step_mm` must be small relative
///   to the terrain's vertical feature size so a step cannot tunnel through a hill; the caller
///   picks it from the map scale. Below-terrain start (ray origin already at or under the ground):
///   there is no "first crossing" to march to, so the origin itself is returned as the hit. A
///   spawn pick from a camera buried under the terrain is degenerate; clamping to the origin is
///   well-defined and keeps callers branch-free. A ray pointing away from (or never reaching) the
///   terrain returns `hit == false`. `ground_top_mm` (normally `heightfieldTopMm(map)`, computed
///   once per map) only saves work and never changes the result: samples higher than it plus
///   k_heightfield_top_slack_mm cannot cross, so a rising ray stops marching once above it, and a
///   descending ray starting above it skips the samples before its first one at or below it when
///   `step_mm` is a whole number of millimetres (whole-millimetre steps add up exactly, so the
///   samples taken are the same).
/// \pre `ground_top_mm` is +infinity, or no layer-0 corner of `map` is infinite and
///   `ground_top_mm` is no lower than `heightfieldTopMm(map)`.
/// \todo ISSUE 26-07-31-00 Fix aim and pick raymarch (layer 0)
[[nodiscard]] HeightfieldHit intersectRayWithHeightfield(
    Ray const& ray, GameMap const& map, double max_distance_mm, double step_mm,
    double ground_top_mm = std::numeric_limits<double>::infinity());

/// \brief The aim point of `ray` over `map`: `intersectRayWithHeightfield(ray, map,
///   max_distance_mm, step_mm).point` when that hits, else the point `max_distance_mm` from
///   `ray.origin` along the normalized `ray.direction`. The crosshair pick-or-far-point rule.
///   `ground_top_mm` is passed through to `intersectRayWithHeightfield`.
/// \pre `ray.direction` is non-zero; `max_distance_mm > 0`; `ground_top_mm` is no lower than
///   `heightfieldTopMm(map)`.
[[nodiscard]] Vec3 heightfieldHitOrFarPoint(
    Ray const& ray, GameMap const& map, double max_distance_mm, double step_mm,
    double ground_top_mm = std::numeric_limits<double>::infinity());

}  // namespace unbound::render3d
