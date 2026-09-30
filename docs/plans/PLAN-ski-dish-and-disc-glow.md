# PLAN-ski-dish-and-disc-glow: the ski dish morphs instead of snapping; discs glow flat

Status: ready
High pair: no
Backlog source: the developer's request of 2026-10-01 in the planning conversation: "the ski dish (glowing shield) should not instantly change form/direction but have some transition phase, it can be snappy, but is shall not be instant. the discs look rather round now with the glow, can we make the glow stronger in the radial direction so the disc shape is clearer? (same for shurikens, obv.)"
Concept sources: none changed.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

Two presentation fixes, render-only; the simulation, the wire and replays are untouched.
- The ski dish blends between its round (omni) and long (directional) shapes, and its long axis turns toward a new steer direction over a short time. Today both snap in one frame.
- A disc or shuriken in flight glows as a flat plate: its bloom spreads in the disc's own plane, so edge-on it reads as a line and face-on as a ring, instead of a round blob.

## Scope

- In:
  - `render/ski_dish.hpp`: `SkiDishShape`, `approachSkiDishShape`, `skiDishPose(state, map, shape)`, the hold entry remembers the shown shape. Both backends get it through `resolveSkiDish`.
  - `render/disc_pose.hpp`: `discHaloPose`. The 3D renderer draws the halo plate and uses the disc glow levels (`render/glow_tuning.hpp`).
- Out:
  - The dish's `up` (tilt) still follows the ground every frame, unblended: blending it would let the terrain cut the dish on bumps.
  - The dish's appearance (first skiing frame) and fade-out are unchanged.
  - The 2D backend has no bloom; its disc drawing is unchanged.
  - No change to other projectiles' glow.

## Current state

- `src/unbound/render/ski_dish.hpp` / `.cpp`:
  - `skiDishPose(state, map)`: shape from `body.ski_axis` (directional: long = 3r, short = 1r along the axis projected into the dish plane; omni: 2r, long axis = world +x projected) plus the terrain lift;
  - `SkiDishHoldEntry {last_skiing, ski_axis, seen}`;
  - `resolveSkiDish(hold, state, map, now)` (hold and fade);
  - `pruneSkiDishHold`.
  - Callers: `render/entity_effects.cpp` `addSkiDish` (3D, `frame_tick`), `render/renderer.cpp` l. ~1577 (2D).
- `src/unbound/render/ski_dish_tuning.hpp`: `k_ski_dish_*` constants.
- Pattern to copy: `animation/body_motion_drive.hpp` `approachBodyMotion` (share `-expm1(-elapsed/τ)`, `k_body_motion_snap_ns` = 1 s gap snaps).
- `src/unbound/render/disc_pose.hpp`: `DiscPose {center_mm, axis, radius_mm, half_thickness_mm}`, `discPose(p)`.
- `src/unbound/render/renderer3d_impl.cpp` l. ~1390-1445:
  - the disc head is `add_cylinder(head, axis, max(radius, floor), half_thickness, color)` at `head_glow` = `k_glow_projectile_head` (bright);
  - `drawTracer` (l. ~1337) draws the streak at `k_glow_projectile_tracer` (bright) with the disc's radius, so a bright round streak trails every disc.
- `src/unbound/render/glow_tuning.hpp`: `GlowLevel`, per-element levels. `entity_renderer` has `addTranslucentOrientedCylinder(center, axis, radius, half_length, color, glow)`.
- `modelling/weapon/round_size.hpp`: `isDiscLikeProjectile(kind)` is true for `k_disc` (disc and shuriken launchers both fire it).

## Design

### Ski dish shape transition

- `SkiDishShape {Vec3d long_axis; double long_radius_mm; double short_radius_mm;}`: the part of a `SkiDishPose` that blends.
- `k_ski_dish_shape_time_constant_ns = 50'000'000` (50 ms: about 95 % in 150 ms, "snappy, not instant", developer 2026-10-01; engineering value, judged in play) and `k_ski_dish_shape_snap_ns = 1'000'000'000` (a longer gap snaps, as `k_body_motion_snap_ns`). Both go in `ski_dish_tuning.hpp`.
- `approachSkiDishShape(shown, target, up, elapsed_ns)`:
  - `share = -expm1(-elapsed/τ)`;
  - radii: `shown + (target - shown)·share`;
  - axis: both axes projected into the plane ⊥ `up` and normalized; the target axis is negated when its dot with the shown axis is < 0 (an ellipse axis has no sign); the result is the shown axis rotated about `up` toward the target by `share` of the angle between them (slerp in the plane).
  - `elapsed_ns <= 0` returns `shown` (axis re-projected). `elapsed_ns >= k_ski_dish_shape_snap_ns` returns `target`.
  - A degenerate projection (shown axis parallel to `up`) returns `target`.
- Omni target direction: an omni dish has no direction, so the target's `long_axis` is the **shown** axis when an entry has one (the circle keeps the ellipse's orientation while it rounds out). Only a fresh dish uses world +x.
- `skiDishPose(state, map, shape)`: as `skiDishPose(state, map)` but with `shape`'s axis (projected into the plane ⊥ the computed `up`, normalized; its own directional/omni rule when degenerate) and radii; the terrain lift is computed from these radii. The two-argument form keeps its contract and equals the three-argument form with the shape it would compute.
- `SkiDishHoldEntry` gains `std::optional<SkiDishShape> shown` and `TickPoint last_resolved`.
- `resolveSkiDish`:
  - compute the target pose as today (live or held axis);
  - if the entry already has `shown` and `now >= last_resolved`: shape = `approachSkiDishShape(*shown, target shape (omni: shown axis), target.up, now - last_resolved)`; otherwise shape = the target's;
  - draw `skiDishPose(..., shape)`; store `shown = shape`, `last_resolved = now`;
  - on a clock reset (`now < last_resolved`) the shape snaps.
  - The first skiing frame of a fresh entry draws the target shape (no growth from nothing).

### Disc halo

- `glow_tuning.hpp`:
  - `k_glow_disc_body = GlowLevel::k_faint` (the plate's bulk no longer blooms to a ball);
  - `k_glow_disc_halo = GlowLevel::k_bright`;
  - `k_glow_disc_tracer = GlowLevel::k_faint` (the round streak behind a disc stops dominating).
  - Engineering starting values, judged in play and by the art critic.
- `disc_pose.hpp`:
  - `k_disc_halo_radius_scale = 1.6`, `k_disc_halo_half_thickness_fraction = 0.25` (of the disc's half thickness), `k_disc_halo_alpha = 0.4f` (engineering);
  - `discHaloPose(disc)`: same centre and axis, `radius_mm = k_disc_halo_radius_scale · disc.radius_mm`, `half_thickness_mm = k_disc_halo_half_thickness_fraction · disc.half_thickness_mm`.
- `renderer3d_impl.cpp`, disc branch:
  - draw the disc body as today at `k_glow_disc_body`;
  - add `addTranslucentOrientedCylinder(head, axis, discHaloPose(disc).radius_mm scaled by the same pixel floor ratio, halo half thickness, color with alpha k_disc_halo_alpha · fade, glowForAlpha(k_glow_disc_halo, k_disc_halo_alpha))`;
  - in `drawTracer`, use `k_glow_disc_tracer` when `isDiscLikeProjectile(kind)`, else `k_glow_projectile_tracer`.
  - "Scaled by the same floor ratio" means: when the pixel floor enlarges the disc radius (`max(radius, head_floor)`), the halo radius is `k_disc_halo_radius_scale` times that floored radius.

### Public API sketch

```cpp
// render/ski_dish_tuning.hpp
/// Time constant of the dish's shape blend (radii and long axis), ns: 50 ms, snappy but not
/// instant (developer 2026-10-01). Engineering.
inline constexpr std::int64_t k_ski_dish_shape_time_constant_ns = 50'000'000;
/// A presentation-time gap longer than this snaps the dish shape to its target, ns.
inline constexpr std::int64_t k_ski_dish_shape_snap_ns = 1'000'000'000;

// render/ski_dish.hpp
/// \brief The blendable part of a dish: its long axis (unit, in the dish plane) and radii.
struct SkiDishShape {
    Vec3d long_axis;
    double long_radius_mm = 0.0;
    double short_radius_mm = 0.0;
};

/// \brief `shown` moved toward `target` over `elapsed_ns` of presentation time, in the plane
///   perpendicular to `up`.
/// \pre `up` is a unit vector; both radii of both shapes are positive.
/// \detail share = -expm1(-elapsed_ns / k_ski_dish_shape_time_constant_ns). Radii: shown +
///   (target - shown) * share. Axis: both axes projected into the plane perpendicular to `up`
///   and normalized; the target axis is negated when its dot with the shown axis is negative; the
///   result is the shown axis rotated about `up` toward it by share times the angle between them
///   (unit, perpendicular to `up`). elapsed_ns <= 0 returns `shown` with its axis projected;
///   elapsed_ns >= k_ski_dish_shape_snap_ns returns `target` with its axis projected; a shown
///   axis parallel to `up` returns `target`. Every radius stays between its shown and target
///   value; the angle to the (sign-aligned) target axis never grows; two steps of a and b equal
///   one step of a + b (1e-9 relative) below the snap gap. Pure.
[[nodiscard]] SkiDishShape approachSkiDishShape(SkiDishShape const& shown,
                                                SkiDishShape const& target, Vec3d const& up,
                                                std::int64_t elapsed_ns);

/// \brief As skiDishPose(state, map), with the long axis and radii taken from `shape` instead of
///   the ski axis: long_axis = shape.long_axis projected into the plane perpendicular to the
///   computed `up` and normalized (the two-argument form's axis rule when that is degenerate);
///   the terrain lift is computed for these radii. nullopt when `state.body.skiing` is false.
///   skiDishPose(state, map) equals this with the shape it computes itself. Pure.
/// \pre shape radii positive.
[[nodiscard]] std::optional<SkiDishPose> skiDishPose(PlayerState const& state, GameMap const& map,
                                                     SkiDishShape const& shape);

/// SkiDishHoldEntry gains:
///   std::optional<SkiDishShape> shown;  ///< the shape drawn last, empty before the first draw
///   TickPoint last_resolved{};          ///< the `now` of that draw

/// resolveSkiDish \detail gains: "The drawn shape blends: with the entry's `shown` set and now >=
///   last_resolved, the pose is skiDishPose(..., approachSkiDishShape(shown, target, target.up,
///   now - last_resolved)), where `target` is the shape the case above computes -- except that
///   an omni target (equal radii) takes `shown`'s long axis. Otherwise (a fresh entry, or now <
///   last_resolved) the target shape is drawn as is. Then shown = the drawn shape, last_resolved
///   = now. Hold/fade alpha, appearance and erasure are unchanged."

// render/disc_pose.hpp
inline constexpr double k_disc_halo_radius_scale = 1.6;             ///< engineering
inline constexpr double k_disc_halo_half_thickness_fraction = 0.25;  ///< of the disc's; engineering
inline constexpr float k_disc_halo_alpha = 0.4f;                     ///< engineering

/// \brief The glowing plate drawn around a flying disc: `disc`'s centre and axis, radius
///   k_disc_halo_radius_scale * disc.radius_mm, half thickness
///   k_disc_halo_half_thickness_fraction * disc.half_thickness_mm. Pure.
[[nodiscard]] DiscPose discHaloPose(DiscPose const& disc);

// render/glow_tuning.hpp
/// The body of a flying disc/shuriken: faint, so its bulk does not bloom into a ball.
inline constexpr GlowLevel k_glow_disc_body = GlowLevel::k_faint;
/// The plate around a flying disc: bright, so the bloom spreads in the disc's plane.
inline constexpr GlowLevel k_glow_disc_halo = GlowLevel::k_bright;
/// The streak behind a disc: faint, so a round trail does not dominate the flat plate.
inline constexpr GlowLevel k_glow_disc_tracer = GlowLevel::k_faint;
```

## Acceptance criteria

1. Switching from omni to directional skiing, the drawn dish's long radius passes through intermediate values over several frames (not one) and has reached the target within about 150 ms of presentation time. The same holds for directional to omni and for a steer-direction change of 90°, for every suit.
2. A dish shown for the first time appears at its target shape at once, and a released ski key still fades it within hold + fade.
3. The dish's tilt still follows the ground every frame, and the terrain-lift guarantee of `skiDishPose` holds for the blended radii.
4. Both backends (3D dish, 2D slice profile) show the transition.
5. In 3D, a disc (disc launcher S/M/L) and a shuriken seen edge-on show a glow wider than it is thick. Face-on they show a ring of glow reaching past the disc's rim. Judged by the art critic at 720p and 1080p, `glow_percent` 100 and 200.
6. Other projectiles look as before.

## Test contract

- `approachSkiDishShape`:
  - classes: elapsed ≤ 0, small, ≥ snap; axes 0°, 45°, 90°, 135° apart (135° must turn the short way, through the sign flip); radii growing and shrinking; shown axis parallel to `up`.
  - Assert: the betweenness of radii, a non-increasing axis angle, unit length ⊥ `up`, and composition (a then b equals a + b).
- `skiDishPose(state, map, shape)`:
  - equals `skiDishPose(state, map)` when `shape` is the one that computes;
  - a shape axis given out of plane is projected;
  - the lift guarantee on the flat and sloped fixtures used by the existing ski-dish tests.
- `resolveSkiDish`:
  - skiing frames at t, t+10 ms, … with the ski axis switching from zero (omni) to non-zero (directional) at one frame: the drawn `long_radius_mm` rises strictly over the next frames and equals the directional target by t + `k_ski_dish_shape_snap_ns` at the latest; the same with the time running backwards (snaps);
  - a fresh entry draws the target shape.
- `discHaloPose`: centre and axis equal the disc's; the radius and half-thickness relations to the disc's (stated with the constants' names, not numbers).
- Smoke: `scene_viewer` screenshots (art critic):
  - a light skiing with `ski_down` toggled on and off and a heading change;
  - a disc and a shuriken in flight seen side-on and from above, at 1280×720 and 1920×1080.
- Do not test: the 50 ms constant's value, the halo scale values, glow levels.

## Playtest steps

1. Local, any map, 3D third person. Ski and toggle between omnidirectional and directional skiing, then steer left and right hard.
   - Correct: the dish morphs and swings over a blink, crisp but visibly continuous.
   - Wrong: it snaps as today.
   - Over-corrected: it lags the steer noticeably, like a slow rubber band.
2. Fire discs (disc S/M/L) and shurikens past you and at a wall, `glow_percent` 100, then 200.
   - Correct: in flight each reads as a flat plate with a thin glowing rim; edge-on a bright line.
   - Wrong: a round glowing ball.
   - Over-corrected: the halo hides the disc or looks like a separate object.

## Sequencing

1. `SkiDishShape`, `approachSkiDishShape`, constants, tests (builds alone).
2. Three-argument `skiDishPose` (the two-argument form forwards to it), tests.
3. `SkiDishHoldEntry` fields and `resolveSkiDish` blending, tests; both backends compile unchanged (same call).
4. `discHaloPose`, glow constants, tests.
5. `renderer3d_impl.cpp` disc branch and tracer glow; scene-viewer screenshots for the art critic.

Runs in parallel with every other 2026-10-01 plan (render-only files).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (developer's "snappy"; engineering values named).
- [x] No new dependency edge (`renderer3d_impl` already reads `modelling:weapon`'s round size).
- [x] Simulation invariants hold (render only).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
