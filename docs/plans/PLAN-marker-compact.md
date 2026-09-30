# PLAN-marker-compact: the marker turret is a flat box with a small ball inside its shield

Status: ready
High pair: no
Backlog source: none; developer request in the planning session 2026-09-30: "maker size shall be drastically reduced to flat box (30x30x20)cm with the ball of 5cm radius ontop and INSIDE the square shield (right now it rides ONTOP of it)".
Concept sources: csvs/unbound - weapons - public summary.csv row "(marker), has target laser, marks enemies (one at a time) within certain range".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The marker is a 0.5 x 0.5 x 1 m mast with a 12 cm emitter ball that pokes through the top of its shield box. It becomes a 30 x 30 x 20 cm box with a 5 cm-radius emitter ball resting on its top face, and the square shield shell encloses box and ball. A small, fragile gadget should look like one.

## Scope

- In: marker solid half extents (150, 150, 100) mm.
- In: emitter ball radius 50 mm as one game constant; `markerEmitterPoint` is the ball's centre, one radius above the top face (the laser origin moves with it).
- In: the drawn model: box, ball at the emitter point in the team colour, no barrel.
- In: the marker's shield shell box encloses the box and the whole ball.
- Out: marker range, hit points, turn rates, target choice, beam look (PLAN-laser-beam-glow), the protector, the 2D backend beyond what follows from the solid's size, deployables blocking the laser.

## Current state

- `src/unbound/physics/deployable.hpp`: `deployableHalfExtents(k_marker_turret)` = (250, 250, 500); `markerEmitterPoint` = top-face centre; `markerAimDirection`.
- `src/unbound/physics/deployable_step.cpp`: `stepMarker` casts from `markerEmitterPoint`; `deployPlacement`/`placedDeployable` read `deployableHalfExtents`.
- `src/unbound/render/entity_effects.cpp` `addDeployableModel` `k_marker_turret`: box, sphere of `k_marker_emitter_draw_radius_mm` (120) at the top face, a 300 mm barrel box (`k_marker_barrel_*`, `render/entity_visual_tuning.hpp`).
- `src/unbound/render/renderer3d_impl.cpp` (placed-deployable pass): non-protector shield shell = box of `half_extents + k_deployable_shield_shell_inflate_mm` (150, `render/visuals.hpp`) at the deployable's centre.
- `src/unbound/pose/arm_pose.hpp` `heldPlaceablePose` and `app/preview_overlays.cpp` read the same physics functions and follow automatically.
- ISSUES: "Arm-aim-aids leftovers" (d) "the mast reads as a squat box in a navy shell with the emitter hiding the barrel".

## Design

- `unbound/game/deployable.hpp`: `k_marker_emitter_radius_mm = 50.0 * mm` (developer 2026-09-30), beside the mine constants.
- `physics/deployable.hpp`: half extents and `markerEmitterPoint` as in the API sketch. Sim change, intended: the marker's solid and its ray origin. `stepMarker` code is unchanged.
- `render/entity_effects.hpp/.cpp`: `addDeployableModel` marker case draws the box and `addSphere(emitter, k_marker_emitter_radius_mm, markerTeamColor(team_id))` with `emitter = frame.center + frame.up * (deployable.half_extents.z + k_marker_emitter_radius_mm)`; the barrel draw and `k_marker_emitter_draw_radius_mm`, `k_marker_barrel_length_mm`, `k_marker_barrel_half_width_mm` are deleted. New pure helper `deployableShieldShellBox` (below); `renderer3d_impl.cpp` draws its result for every non-protector deployable instead of computing the box inline.
- `:entity_effects` already depends on `//unbound/game:deployable` and `:visuals` (the inflate constant); `entity_effects_test` adds `:visuals` and `//unbound/game:deployable` to its deps if it names them.
- `kernel_identity_test` seeds a marker turret: expect `k_kernel_identity_hash` to change; re-pin it and name this plan in the commit message.
- Numbers: 300 x 300 x 200 mm and 50 mm from the developer's request; shell inflate unchanged (150 mm).

### Public API sketch

```cpp
// unbound/game/deployable.hpp
/// \brief Radius of the marker turret's emitter ball, which rests on the top face of its box
///   (developer 2026-09-30: "ball of 5cm radius ontop").
inline constexpr MilliMeterF64 k_marker_emitter_radius_mm = 50.0 * mm;

// src/unbound/physics/deployable.hpp
/// \brief The solid half extents each kind is created with: mine {300, 300, 50} mm, protector
///   {500, 500, 500} mm, marker {150, 150, 100} mm (a flat 30 x 30 x 20 cm box; its emitter ball
///   sits on top and is not part of the solid), box {0, 0, 0} (the caller decides). Pure.
[[nodiscard]] constexpr Vec3<ExactLength> deployableHalfExtents(DeployableKind kind);

/// \brief The marker turret's laser emitter: the centre of its emitter ball, `center + (0, 0,
///   half_extents.z + k_marker_emitter_radius_mm)` (the ball rests on the top face). Pure.
[[nodiscard]] inline Vec3<Length> markerEmitterPoint(DeployableState const& turret);

// src/unbound/render/entity_effects.hpp
/// \brief An axis-aligned-in-yaw box: centre and half extents (right, forward, up order of the
///   deployable's own `half_extents` x, y, z), in mm.
struct ShieldShellBox {
    unbound::render3d::Vec3 center_mm;
    unbound::render3d::Vec3 half_extents_mm;
};

/// \brief The translucent shield shell box of a box-shaped deployable (every kind but the
///   protector, whose shell is a capsule).
/// \pre `deployable.kind != DeployableKind::k_protector_turret`.
/// \detail With `h = deployable.half_extents` (mm) and `i =
///   k_deployable_shield_shell_inflate_mm`: for `k_box` and `k_mine`, centre `deployable.center`
///   and half extents `(h.x + i, h.y + i, h.z + i)` (as drawn before). For `k_marker_turret`,
///   with `r = k_marker_emitter_radius_mm`: centre `deployable.center + (0, 0, r)` and half
///   extents `(h.x + i, h.y + i, h.z + r + i)`, so the shell's bottom stays `i` below the solid's
///   bottom face and its top is `i` above the top of the emitter ball: the solid and the whole
///   ball lie strictly inside it. Pure.
[[nodiscard]] ShieldShellBox deployableShieldShellBox(unbound::DeployableState const& deployable);
```

`addDeployableModel`'s Doxygen, marker bullet: "`k_marker_turret`: that box; an emitter sphere of `k_marker_emitter_radius_mm` in `markerTeamColor(team_id)` at `frame.center + frame.up * (deployable.half_extents.z + k_marker_emitter_radius_mm)` (`markerEmitterPoint` for a placed turret). No barrel: the beam shows the aim."

## Acceptance criteria

1. A placed marker's `half_extents` are (150, 150, 100) mm; its bottom face rests where `deployPlacement` puts it (unchanged rule).
2. `markerEmitterPoint` is `k_marker_emitter_radius_mm` above the top face centre; `stepMarker`'s rays and the drawn turret beam start there.
3. The drawn ball's centre equals `markerEmitterPoint` and its radius equals `k_marker_emitter_radius_mm`; no barrel is drawn; no second radius constant exists in render.
4. `deployableShieldShellBox` of a marker strictly contains the solid box and every point of the ball; for `k_box` and `k_mine` it equals the box drawn before.
5. The held marker (placing pose) shows the same small model.
6. A marker on a flat floor still marks a hostile agent in line of sight within `Marker::range` (the existing `stepMarker` contract holds from the new origin).
7. `tools/run_tests.sh` green with `k_kernel_identity_hash` re-pinned if it changed.

## Test contract

- `deployableHalfExtents` (`physics/deployable_test.cc`): marker is wider than tall and smaller than the protector on every axis; do not pin the numbers beyond "30 x 30 x 20 cm" being the documented contract (one assertion on the documented extents is allowed).
- `markerEmitterPoint`: for a turret at an arbitrary centre and half height, the point is the top-face centre raised by `k_marker_emitter_radius_mm`; translation invariant.
- `stepMarker` (`physics/deployable_step_test.cc`): existing tests keep their relations; rays originate at `markerEmitterPoint`. Add: on a flat floor a hostile agent standing in range and in view is marked.
- `deployableShieldShellBox` (`render/entity_effects_test.cc`): classes `k_box`, `k_mine`, `k_marker_turret`; marker containment of the eight solid corners and of the ball's top, bottom and four side extreme points; shell bottom equals the non-marker rule's bottom. Precondition violation (protector) is undefined, not tested.
- Smoke: `stepWorld` with an agent placing a marker (arm item marker, throw held and released) on a flat floor and a hostile agent 20 m in front: after the turn time the deployable's `marked_agent` is the hostile agent.
- Do not test: the shell inflate value, colours, draw calls.

## Playtest steps

1. Any suit, arm item marker, place one on flat ground. Correct: a low flat box with a small team-coloured ball on it; when hit, the square shield shell encloses the ball. Wrong: the ball sticks out of the shell, or a barrel is still drawn. Over-corrected: the turret is hard to find at 20 m; report, the fix would be an emissive ball, not a bigger box.
2. `game_mode = tdm`, enemy bots, marker on rolling terrain: check how often a low emitter (25 cm above ground) loses sight behind terrain bumps compared with before; report if it rarely marks.
3. Shoot it: it still dies as fast as before.

## Sequencing

1. `unbound/game/deployable.hpp` constant.
2. `physics/deployable.hpp` half extents and emitter point with Doxygen; fix the physics tests' expectations; re-pin the kernel hash. Green tree.
3. `render`: `deployableShieldShellBox`, its use in `renderer3d_impl.cpp`, the marker model, delete the three tuning constants. Green tree.
4. Art-critic pictures: placed marker with and without shield shell, held marker, 720p and 1080p.

Touches `render/entity_effects.hpp/.cpp` (`addDeployableModel`), as PLAN-laser-beam-glow and PLAN-sidearm-models do in other functions: merge one after the other. Shares `k_kernel_identity_hash` with PLAN-laser-ballistic-aim (and PLAN-flag-unearth-cost if its hash moves): re-pin after each rebase.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
