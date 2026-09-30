# PLAN-laser-beam-glow: the targeting laser glows and leaves the (smaller) wrist box

Status: ready
High pair: no
Backlog source: none; developer request in the planning session 2026-09-30: "targetting laser needs to glow brightly (and start at the wrist box (which can be scaled down)."
Concept sources: csvs/unbound - armors - public summary.csv row "targeting laser, wrist mounted on left arm, thus also available at any time, even when holding any weapon"; csvs/unbound - gunplay.csv row "targeting-laser, also always available, lot of uses".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The laser beam is a 2 px unlit line that vanishes against the grid and at range, and in first person it starts 0.6 m in front of the wrist box instead of at it. The beam becomes an emissive (blooming) draw, starts on the wrist box's front face in every view, and the wrist box shrinks to half size so it stops being the loudest object in first person. Closes ISSUES "Wrist-laser leftovers" (c) beam width/glow and wrist-box loudness.

## Scope

- In: every `MarkerBeam` (ego, other agents, marker turrets) is drawn with an emissive glow.
- In: a wrist-anchored beam (`wrist_agent` set) is drawn from its start point, without the first-person push-out.
- In: `wristLaserBox` half extents halved on every axis; it stays on the forearm surface with its front face one hand radius behind the wrist.
- Out: beam width (`k_marker_beam_target_px` stays 2.0), beam colour rules, the 2D backend drawing beams (ISSUES "Wrist-laser leftovers" (a)), glow on the wrist box itself, third-person occlusion by the own body.

## Current state

- `src/unbound/render/entity_effects.hpp/.cpp`: `addMarkerBeam` draws opaque cylinder segments with `glow = 0`; when `start_mm` is nearer than `k_grapple_line_min_camera_distance_mm` (600 mm, `render/visuals.hpp`) to the camera it starts `min(600, length / 2)` along the beam. `wristAnchoredBeam` already moves the start to `wristLaserPoint` of the drawn agent.
- `src/unbound/render/glow_tuning.hpp`: per-element `GlowLevel` constants; `render/glow.hpp` `glowForAlpha`. `:entity_effects` already depends on `:glow` and `:glow_tuning`.
- `src/unbound/pose/human_arm_pose.hpp`: `wristLaserBox` (half extents `(r*3/5, r*2/5, r)`, `r` = `arm_radius`), `wristLaserPoint`. Drawn by `addWristLaserBox` (3D) and `renderer.cpp` (2D) from that one function.
- STATUS: search "wrist laser". ISSUES: "Wrist-laser leftovers" (c).

## Design

- Modules: `render` (`glow_tuning.hpp`, `entity_effects.hpp/.cpp`), `pose` (`human_arm_pose.hpp`). No new target, no new edge.
- `glow_tuning.hpp`: `inline constexpr GlowLevel k_glow_marker_beam = GlowLevel::k_flash;` with the comment "A laser beam (wrist laser or marker turret). Flash, not bright: the beam is 2 px wide, so it needs the strongest peak to leave a visible halo (developer 2026-09-30: 'glow brightly')." Engineering choice, tuned in playtest.
- `addMarkerBeam` passes `glowForAlpha(k_glow_marker_beam, 1.0f)` as the `glow` of every `addOrientedCylinder` call.
- New pure helper `markerBeamStartOffsetMm` (below) replaces the inline push-out; `addMarkerBeam` uses it for its first segment's start.
- `wristLaserBox`: half extents `(r*3/10, r/5, r/2)` (right, up, forward), centre `W - a*(h_r + r/2) + up*(f + r/5)` with the symbols of the existing Doxygen. `wristLaserPoint` is unchanged in code (front face centre).
- Numbers: halving is the developer's "can be scaled down" (engineering factor 1/2); glow level as above.

### Public API sketch

```cpp
// render/entity_effects.hpp
/// \brief How far along `beam` (from `start_mm` toward `end_mm`, in mm) its drawn part starts.
/// \detail 0 when `beam.wrist_agent` is set (a wrist laser starts on its box, in every view). For
///   a beam without `wrist_agent`: `min(k_grapple_line_min_camera_distance_mm, length / 2)` when
///   `start_mm` is closer than `k_grapple_line_min_camera_distance_mm` to `camera_pos_mm`, else 0
///   (`length` = `|end_mm - start_mm|`). Never negative, never above `length / 2`. Pure.
[[nodiscard]] double markerBeamStartOffsetMm(unbound::MarkerBeam const& beam,
                                             unbound::render3d::Vec3 const& camera_pos_mm);

/// \brief Draws `beam` as an unbroken chain of opaque, emissive cylinders in `beam.color` from
///   `markerBeamStartOffsetMm(beam, camera_pos_mm)` along the beam to `end_mm`, each with glow
///   `glowForAlpha(k_glow_marker_beam, 1.0f)`; nothing when start and end coincide.
/// \detail Segment lengths and radii as before (unchanged text of the existing \detail from
///   "consecutive segments each span" on).
/// \pre `viewport_px_per_radian > 0`.
void addMarkerBeam(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::MarkerBeam const& beam, unbound::render3d::Vec3 const& camera_pos_mm,
                   double viewport_px_per_radian);

// pose/human_arm_pose.hpp
/// \brief The laser box on `state`'s left forearm, built into the suit and drawn for every agent.
/// \pre as `humanArmPoses`.
/// \detail Axes as before (`forward = a = unit(W - E)`, `up` world up made orthogonal to `a`,
///   fallback the heading's right; unit, orthogonal, `up == cross(right, forward)`). With `r` the
///   suit's `arm_radius`, `h_r` its hand radius and `f` its forearm capsule radius: half extents
///   `(r * 3/10, r / 5, r / 2)` (right, up, forward), centre `W - a * (h_r + r / 2) + up * (f +
///   r / 5)`. So its bottom face lies on the forearm capsule's surface along `up` and its front
///   face is one hand radius behind the wrist centre, as before; every half extent is half of
///   the PLAN-wrist-laser box. Heading covariance and translation as before. Pure.
[[nodiscard]] inline WeaponBoxPose wristLaserBox(PlayerState const& state, WeaponAim const& aim,
                                                 TickPoint now);
```

## Acceptance criteria

1. `addMarkerBeam` passes a glow equal to `glowForAlpha(k_glow_marker_beam, 1.0f)` for every segment; with `glow_percent = 0` the beam draws as today (the renderer's existing `emissive = false` path).
2. `markerBeamStartOffsetMm` is 0 for every beam with `wrist_agent` set, at any camera distance.
3. A turret beam (no `wrist_agent`) keeps the existing push-out rule.
4. `wristLaserBox` half extents are `(r*3/10, r/5, r/2)` for each of the three suits; its front face centre is `W - a * h_r`; its bottom face touches the forearm capsule surface.
5. `wristLaserPoint` equals the box's front face centre for each suit (unchanged relation).
6. Both backends draw the smaller box (they read `wristLaserBox`; no second size constant exists).
7. `bazel build //...`, `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` state unchanged from main.

## Test contract

- `markerBeamStartOffsetMm` (`render/entity_effects_test.cc`): classes wrist beam near camera, wrist beam far, turret beam near (start closer than the minimum distance: offset equals the minimum distance when the beam is longer than twice that, `length / 2` when shorter), turret beam far (0), zero-length beam (0). Boundary: start exactly at the minimum camera distance gives 0.
- `wristLaserBox` (`pose/human_arm_pose_test.cc`): per suit and over the existing aim sweep: half extents as ratios of `arm_radius`; front face centre one hand radius behind the wrist along the forearm; bottom face on the forearm surface; axes orthonormal; the existing heading and translation tests stay.
- Smoke: `wristAnchoredBeam` followed by `markerBeamStartOffsetMm` for the ego in a first-person-like camera (camera at `eyePoint`): offset 0 and start equal to `wristLaserPoint`.
- Do not test: the glow level's value, the 1/2 factor as a literal beyond the ratios above, segment counts, pixel output.

## Playtest steps

1. Heavy with the large weapon equipped (laser always on), first person, 1080p and 720p, `glow_percent = 100`. Correct: the beam leaves the small box on the left forearm and has a visible coloured halo along its whole length, still readable at 100 m against the grid. Wrong: a gap between box and beam, or a flat line without halo. Over-corrected: the halo washes out the crosshair area or the target's silhouette; then lower `k_glow_marker_beam` to `k_bright`.
2. Third person, V held on a light suit: the beam starts at the left forearm box; the box is visibly smaller than the hand.
3. Place a marker turret: its beam glows the same way.
4. `glow_percent = 0`: beam visible, no halo.

## Sequencing

1. `glow_tuning.hpp` constant; `markerBeamStartOffsetMm` declaration and definition; `addMarkerBeam` uses both. Builds alone.
2. `wristLaserBox` sizes and Doxygen. Builds alone.
3. Art-critic pictures: first and third person, heavy and light, laser on, 720p and 1080p.

Touches `render/entity_effects.hpp/.cpp` (functions `addMarkerBeam`, new helper), also edited by PLAN-marker-compact (`addDeployableModel`) and PLAN-sidearm-models (`addWeaponPart`): different functions, merge one after the other. No sim file, no kernel hash.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
