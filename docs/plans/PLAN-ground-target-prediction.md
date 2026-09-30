# PLAN-ground-target-prediction: a running target's predicted path is visible

Status: ready
High pair: no
Backlog source: none; developer request in the planning session 2026-09-30: "marker laser prediction: is it active, shouldn't I see the trajectory preview of the enemy? could not see it." Answer in the same session: the targets were on the ground (standing or running); runners shall get a tube, a standing target still shows none.
Concept sources: csvs/unbound - weapons - public summary.csv row "(marker), has target laser, marks enemies (one at a time) within certain range"; csvs/unbound - gunplay.csv row "targeting-laser, also always available, lot of uses".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The prediction is wired and runs, but it assumes a remote agent holds no movement key, so a target running on the ground is predicted to brake to a stop inside its own body and no tube is visible. A grounded, moving target is now assumed to keep running in the direction it moves, so the laser and the marker turret show where a runner will be.

## Scope

- In: `inferHeldControls` takes the movement constraint and sets movement keys for a grounded, non-skiing agent moving faster than a threshold.
- In: both call sites in `app/preview_overlays.cpp` pass `inputs.constraint`; Doxygen of `buildPreviewOverlays` names the new call.
- Out: airborne direction keys (still unknown, unchanged), any indicator for a standing target, tube colour/alpha/width, the 2D backend, the ego's own path.

## Current state

- `src/unbound/preview/trajectory.hpp/.cpp`: `inferHeldControls(PlayerState const&)` copies jet/ski/attach and the look, every move key false. `predictTrajectory` runs the real `step()`.
- `src/unbound/app/preview_overlays.cpp`: `buildLaserPart` (tube 2) and `buildMarkerPart` (marker tubes; leading centres inside the body are dropped, fewer than 2 left means no tube).
- Movement convention, `physics/physics_world.cpp` `walk_direction_for`: clamped, `move_right` runs along `+slice.direction`, `move_left` against it, forward/back ignored; free heading, with `h = yawFromQuantum(view_yaw)`: forward `(cos h, sin h, 0)`, right `(sin h, -cos h, 0)`.
- ISSUES: "Trajectory-preview leftovers", "Arm-aim-aids leftovers" (d) "a standing marked enemy shows only the beam (D11)".

## Design

- Files: `preview/trajectory.hpp/.cpp`, `preview/trajectory_test.cc`, `app/preview_overlays.hpp/.cpp`, `app/preview_overlays_test.cc`. `preview` already depends on `physics:types` (`MovementConstraint`). No new edge.
- The one-argument overload is removed (no default argument); every caller passes the constraint.
- Constants in `trajectory.hpp`: `k_infer_run_min_speed_mm_s = 1000` (engineering: below walking pace a target counts as standing); sector half-width `sin(22.5 deg)` for the eight-way split.

### Public API sketch

```cpp
// preview/trajectory.hpp
/// \brief Horizontal speed (mm/s) from which a grounded agent is assumed to keep running
///   (`inferHeldControls`). Engineering choice.
inline constexpr double k_infer_run_min_speed_mm_s = 1000.0;

/// \brief The controls an agent is assumed to hold when its input is unknown (a remote agent).
/// \detail Always: jet_held = body.jetting, ski_held = body.skiing, attach_held =
///   body.structure_supported || body.wall_supported, view_yaw / view_pitch = look, thrust_z 0,
///   aim_target empty, laser_held false, tick 0.
///   Movement keys are all false unless the agent runs: `body.grounded`, not `body.skiing`, and
///   horizontal speed `|v.xy| >= k_infer_run_min_speed_mm_s` (`v = body.velocity`). For a runner:
///   - `constraint.clamped()`: with `x = dot(v.xy, slice.direction.xy)`: `move_right` iff
///     `x > 0`, `move_left` iff `x < 0`; forward/back false. (`x == 0` sets neither.)
///   - free heading: with `h = yawFromQuantum(look.view_yaw)`, `f = dot(v.xy, (cos h, sin h))`,
///     `r = dot(v.xy, (sin h, -cos h))` and `c = sin(22.5 deg) * |v.xy|`: `move_forward` iff
///     `f > c`, `move_back` iff `f < -c`, `move_right` iff `r > c`, `move_left` iff `r < -c`. So
///     one or two keys are set (the eight-way direction nearest the velocity), never opposite
///     ones together.
///   An airborne, skiing or slower agent gets no movement key (direction keys are not observable
///   in the state; an airborne strafer's path is wrong by design). Pure.
[[nodiscard]] PlayerControls inferHeldControls(PlayerState const& state,
                                               MovementConstraint const& constraint);
```

`buildPreviewOverlays`' Doxygen: both occurrences of `inferHeldControls(agent)` become `inferHeldControls(agent, constraint)`.

## Acceptance criteria

1. A grounded agent running faster than the threshold gets the movement keys of its travel direction, in clamped and in free-heading sessions, for each suit.
2. A standing, slow, airborne or skiing agent gets exactly the controls it gets today.
3. The lasered-agent tube and the marker tube of a runner end farther from the agent than its own body length (the tube is visible), for each suit; a standing target still yields no marker tube.
4. No caller of the removed one-argument overload remains.
5. `tools/run_tests.sh` green; no sim file changes; dependency check unchanged.

## Test contract

`inferHeldControls` (`preview/trajectory_test.cc`):
- Classes: default state; airborne with horizontal velocity; grounded below the threshold; grounded at the threshold (runs); grounded skiing above it (no move keys, `ski_held`); grounded runner, clamped, velocity along and against the slice direction, and across it (`x == 0`: none); grounded runner, free heading, velocity at 0, 45, 90, 135, 180, 225, 270, 315 degrees relative to the view yaw (the expected one or two keys each) and at a non-zero view yaw (the keys follow the yaw, not the world axes).
- Boundaries: velocity exactly on a sector edge is not pinned (either neighbour is acceptable); assert only that opposite keys are never set together.
- Unchanged fields: jet, ski, attach, look, `thrust_z`, `aim_target`, `tick` as documented.
- `buildPreviewOverlays` (`app/preview_overlays_test.cc`): existing tube expectations use the two-argument call with the scene's constraint. New: a grounded runner lasered by the ego gets a tube whose last centre is farther from its first than the suit's height; a marker-marked runner gets a tube (at least 2 centres after the body trim); a marked standing agent gets none.
- Smoke: `PreviewOverlayCache::update` over a frame with a marker turret marking a runner on the viewer's team: one marker tube.
- Do not test: the threshold's value, tube lengths as numbers, the predicted positions themselves (they are `step()`'s).

## Playtest steps

1. Local play with a second client or a moving bot, heavy with the large weapon (laser always on) or V: laser an enemy running across open ground. Correct: a translucent tube leads from the enemy along its running direction for about 2 s of travel. Wrong: no tube (old behaviour). Over-corrected: a standing enemy shows a tube, or a runner who stops keeps one for more than a moment.
2. Place a marker turret (team mode, you on its team), enemy runs through its view: the turret's tube shows ahead of the enemy.
3. Laser a jetting enemy: arc as before.
Note for the developer: a bot that stands still shows no tube by decision; test against something that moves.

## Sequencing

1. `trajectory.hpp/.cpp`: new signature, remove the old one, update the two call sites in `preview_overlays.cpp` and the tests' calls in the same commit (the tree does not build between them).
2. Doxygen in `preview_overlays.hpp`.

Disjoint from every other 2026-09-30 plan; can run in parallel.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
