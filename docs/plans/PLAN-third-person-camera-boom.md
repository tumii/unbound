# PLAN-third-person-camera-boom: a third-person camera that never enters rock or structures

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-11.md ("clipping in third person (looks in/through walls, e.g.: screenshot_20261113_230113.png)"). The developer added: "this is easily reproducible on any wall/geometry, the camera always penetrates it and sometimes one sees only the inside of a structure => we need a proper camera dolly that does not clip the camera into walls/objects" (rabbit_hole, NW, a shoulder port; AMD/Linux and NVIDIA/Windows).
Concept sources: none (presentation only).
Owner of the plan: planner + developer.

## Goal

In third person, in the side-view chase camera and in a spectator's third-person follow, the camera stops in front of terrain, region walls and structures instead of entering them. Today you see the inside of the rock or of a structure whenever you stand near a wall. Where the only clear spot is inside the framed body, the camera goes there and that body's suit is not drawn.

## Scope

- In: a new camera boom (`render3d::resolveCameraBoom`, `render3d::cameraPointClear`) that keeps a clearance on every side and tests the map's structures. `updateThirdPersonCamera` and `updateChaseCamera` use it. This covers the ego's third-person ports, the chase camera, and the spectator's third-person follow (`shell/follow_camera_pose.cpp` calls `updateThirdPersonCamera`).
- In: `render::cameraInsideSuit`. The 3D renderer skips a suit's body mesh and its shield and overcharge shells while the active camera is inside that suit's inflated capsule (the ego and every other drawn agent).
- Out: easing the boom back out after a pull-in. ISSUE 26-09-13-00 (a) stays open; that is the follow-up plan.
- Out: the first-person eye (`firstPersonCameraPositionMm` keeps `resolveSpringArm` unchanged), deployables as obstacles, the near plane and depth clip/clamp (`PLAN-view-through-geometry` B), and computing only the active camera each frame (all three are still updated every frame, see Blast radius).

## Current state (code at `e62529a`)

- `src/unbound/render/camera_arm.hpp/.cpp` (`:camera_arm`, deps `:camera3d`, `//src/unbound/world:volume_sample`): `resolveSpringArm(map, pivot, desired, min_distance_mm, clearance_mm, step_mm)`. It marches from `pivot` to `desired` in `step_mm` and bisects 20 times (`k_camera_arm_refine_iterations`). A sample is clear iff, in its own column, `p.z` keeps `clearance_mm` from every `solidIntervals` bound. So the clearance is vertical only: a region wall or a steep face is a hard stop with no lateral margin, and the arm ends on the wall plane. It never returns a point closer than `min_distance_mm` to the pivot, even inside solid. When the pivot itself is not clear it returns `pivot + dir * min_mm`. Structures are not queried.
- `src/unbound/render/view_cameras.cpp` `updateThirdPersonCamera`: pivot `ego + (0, 0, height_mm)`, desired `pivot - heading * dolly + right * side`, arm `resolveSpringArm(..., k_camera_arm_min_distance_mm = 1000, k_camera_arm_clearance_mm = 250, k_camera_arm_step_mm = 250)`. `updateChaseCamera`: pivot `ego + (0, 0, k_chase_height_mm = 1800)`, desired `pivot + cam_side * dolly`, same arm, then looks at `ego + (0, 0, k_chase_look_height_mm = 900)`. `firstPersonCameraPositionMm` calls `resolveSpringArm(map, pivot, eye, 0, 30, 50)`.
- Third-person ports (`src/unbound/config/game_config.hpp` defaults; `render/renderer_api.hpp` `ThirdPersonRig`): height = suit height + `height_above_head_mm`. Port 1: 3 m back, +0.6 m, side 0. Ports 2 and 3: 2.5 m back, -0.2 m, side ∓1 m. The wheel scales the distance by [0.4, 4.0] (`k_third_dolly_scale_min/max`).
- Suits (`unbound/common/suit/suits.hpp`): light H 1800 r 300, medium H 2000 r 500, heavy H 2200 r 700.
- `src/unbound/render/renderer3d_impl.cpp`: the active camera `cam` is chosen at about line 532. The ego is drawn in the block `if (!view_first && s.ego_has_body)` (about line 1684): `addSuitBody`, contact shadow, shield shell `addTranslucentCapsule`, overcharge `addOutlineCapsule`, ski dish, thrusters, and so on. Other agents are drawn in the loop just above it (about lines 1605–1660) with the same calls. A followed agent in first person is skipped whole by `insideFollowCamera`.
- Structures: `world/structure_contains.hpp` `structureContainsPoint`, `world/structure_bounds.hpp` `structureBounds` (conservative AABB). Map volume: `world/volume_sample.hpp` `pointInSolidColumn`.
- Issues: ISSUE 26-09-13-00 (`\todo` on `resolveSpringArm`); its item (a) stays open. ISSUE 26-07-31-02 (collision and volume-query cost) is linked on the same declaration.

## Measured: probe `generated/probe/camera-boom-1/` (BASE `e62529a`, sanity passed)

The sweep covered rabbit_hole, skatepark, cave, drop, testbed and tutorial, with 3 suits, 3 default ports and 8 camera yaws. Poses were start poses and walks pressed into walls (`runScripted`), 562 k evaluations. The candidate is exactly the rule in the API sketch below (stencil 250 mm, step 250 mm, base 900 mm).

| map | today: camera in solid (of evals) | today: pivot blocked | candidate: in solid | candidate: camera near or in own body | candidate max µs/call |
|---|---|---|---|---|---|
| cave | 3245 / 103 k (3.1 %) | 2936 | 0 | 3.0 % | 21 |
| testbed | 11012 / 138 k (8.0 %) | 8709 | 0 | 7.7 % | 19 |
| skatepark | 1496 / 105 k | 0 | 0 | 1.7 % | 64 |
| tutorial | 1659 / 72 k (411 in structures) | 0 | 0 | 3.3 % | 24 |
| rabbit_hole | 78 / 73 k | 20 | 0 | 0.2 % | 17 |
| drop | 952 / 71 k (all structures) | 0 | 192 (light only) | 0.9 % | 7 |

- Today the arm costs ≤ 4.6 µs. Its failures come from the pivot sitting in rock (it then jumps 1 m into it), from the 1 m minimum, and from structures, which are never tested.
- Every candidate result that is not 250 mm clear is the base itself (count of "not clear" = count of "near body", row by row): the leg could not leave the base. The 192 drop/light hits are 8 poses × 8 yaws × 3 ports in which the light body's own axis overlaps a structure. That is a body state, not a boom outcome, and the hide rule covers it.
- On open ground the candidate returned the desired point exactly (`SANITY open`).

## Design

Module: `render` only (`:camera_arm`, `:view_cameras`, `:view_tuning`, `:backend_3d`). New edge: `:camera_arm` → `//src/unbound/world:structure_bounds` and `//src/unbound/world:structure_contains`. Both fall under the allowed `render:camera_arm -> world` (scripts/dependency_rules.txt line 194). No sim, wire, config or key change.

### The boom

1. `cameraPointClear(map, p, c)`: none of the 15 stencil points lies in solid. The stencil is `p`, `p ± c` on each axis, and `p + (±1, ±1, ±1) · c/√3`. Solid means `pointInSolidColumn(map, q)` or `structureContainsPoint(s, q)` for any `s` in `map.structures`.
2. `resolveCameraBoom(map, base, pivot, desired, c, step)`:
   - Leg 1 runs from `base` to `pivot` and gives `p1`.
   - Leg 2 runs from `p1` to `p1 == pivot ? desired : p1 + (desired - pivot)`. When the pivot is blocked, the arm is translated down with it, so a low ceiling lowers the camera instead of collapsing it.
   - A leg from `a` to `b`: if `a` is not clear, return `a`. Otherwise march samples at `step, 2·step, …` and finally `b` itself. At the first sample that is not clear, bisect between the last clear sample and it `k_camera_arm_refine_iterations` times and return the last clear point. If every sample is clear, return `b` exactly.
   - There is no minimum distance.
   - Implementation notes (not contract): compute `structureBounds` once per call for the structures whose bounds, padded by `c`, overlap the AABB of {base, pivot, desired, base + desired − pivot}, and test only those. Checking each point against those bounds first is enough.
3. Base: `ego + (0, 0, k_camera_boom_base_height_mm)`, 900 mm. For every suit the base stencil lies inside the suit's capsule. The capsule axis segment is [r, H − r] = light [300, 1500], medium [500, 1500], heavy [700, 1500], and the radius r ≥ 300 > 250. The lowest stencil point (650) sits 50 mm below the heavy segment's start, inside its 700 mm hemisphere. So for a body that the physics keeps free of solid, the base is clear.
4. `updateThirdPersonCamera`: pivot and desired as today; position = `resolveCameraBoom(map, base, pivot, desired, k_camera_arm_clearance_mm, k_camera_arm_step_mm)`. `updateChaseCamera` does the same with its own pivot and desired; its look target is unchanged.
5. `k_camera_arm_min_distance_mm` is removed from `view_tuning.hpp` (it has no other user), together with its bullet in the spring-arm comment block. Rewrite that comment for the boom: clearance on every side; 250 mm is above the near rectangle's corner reach at hfov ≤ 120° for aspects ≥ 4:3. That reach is 100 · √(1 + tan²60° + (tan60°/aspect)²): 238 mm at 4:3, 222 at 16:9, 213 at 3440×1440.

### Hiding the framed body

`cameraInsideSuit(camera, feet, r, H)`: true iff the distance from `camera` to the segment `feet + (0,0,r)` … `feet + (0,0,H − r)` is less than `r + k_camera_suit_hide_margin_mm` (150 mm, engineering: the shield shell and armour plates stand out of the capsule). In `renderer3d_impl.cpp`, for the ego (inside the existing third-person block) and for every agent in the agent loop, `addSuitBody`, the shield shell and the overcharge outline are skipped when `cameraInsideSuit(cam.position, feet, describe(suit).radius, describe(suit).height)` holds. Everything else still draws: contact shadow, ski dish, thrusters, weapons, arm, held items, grapple line and buckler.

On open ground no default port at any wheel scale hides the body. The nearest case is ports 2/3 at scale 0.4: 1 m back and 1 m to the side, so 1414 mm horizontally from the axis, more than heavy's 700 + 150. Port 1 at 0.4 is 1.2 m back. The chase camera's minimum is 2 m.

### Public API sketch

`src/unbound/render/camera_arm.hpp` (namespace `unbound::render3d`):

```cpp
/// \brief Whether a camera at `p` (world mm) keeps `clearance_mm` from the map's solid volume and
///   its structures, tested at 15 points: `p`, `p ± clearance_mm` along x, y and z, and the eight
///   points `p + (±1, ±1, ±1) * clearance_mm / sqrt(3)`.
/// \pre clearance_mm >= 0; `map` passes `validateLayerOrder` (as pointInSolidColumn needs).
/// \detail False iff any of the 15 points lies inside the map volume (`pointInSolidColumn`,
///   bounds inclusive) or inside any of `map.structures` (`structureContainsPoint`, surface
///   inclusive). With clearance_mm == 0 the 15 points coincide and this is "p is not solid".
///   Deployables are not tested. Pure.
[[nodiscard]] bool cameraPointClear(GameMap const& map, Vec3 const& p, double clearance_mm);

/// \brief Where a third-person or chase camera stands: the boom from `base` (a point inside the
///   framed body) up to `pivot`, then out along `desired - pivot`, stopped before the first point
///   that is not `cameraPointClear(map, ·, clearance_mm)`.
/// \pre clearance_mm >= 0; step_mm > 0 (values below 1 are treated as 1); `map` as
///   cameraPointClear.
/// \detail Leg 1 runs from `base` to `pivot` and gives `p1`. Leg 2 runs from `p1` to `desired`
///   when `p1 == pivot`, else from `p1` to `p1 + (desired - pivot)`. A leg from `a` to `b`:
///   if `a` is not clear the leg returns `a`; otherwise it tests the samples
///   `a + dir * k * step_mm` (k = 1, 2, …, while shorter than |b - a|) and then `b`. At the first
///   sample that is not clear it bisects `k_camera_arm_refine_iterations` times between the last
///   clear distance and that sample and returns the last clear point found; if all are clear it
///   returns `b` exactly. A leg of length below 1e-6 mm returns `a`. So:
///   (1) when every tested point is clear, the result equals `desired` bit for bit;
///   (2) the result is `cameraPointClear` unless `base` is not clear, in which case it is `base`;
///   (3) the result lies on leg 1 or on leg 2;
///   (4) there is no minimum distance: the result may be `base` itself.
///   Pure.
/// \todo ISSUE 26-09-13-00 Fix chase camera upslope collapse and weapon occlusion
[[nodiscard]] Vec3 resolveCameraBoom(GameMap const& map, Vec3 const& base, Vec3 const& pivot,
                                     Vec3 const& desired, double clearance_mm, double step_mm);
```

`resolveSpringArm` keeps its signature and behaviour. Its `\brief` and the header comment say that it serves the first-person eye only. The ISSUE 26-09-13-00 `\todo` moves to `resolveCameraBoom`; ISSUE 26-07-31-02 stays on `resolveSpringArm` and is also added to `resolveCameraBoom`.

`src/unbound/render/view_cameras.hpp` (namespace `unbound::render`):

```cpp
/// \brief Height above the feet of the boom's base for the third-person and chase cameras, mm
///   (engineering: inside every suit's capsule together with a k_camera_arm_clearance_mm stencil,
///   so the base is clear wherever the body is).
inline constexpr double k_camera_boom_base_height_mm = 900.0;

/// \brief How far outside a suit's capsule the camera still counts as inside it, mm
///   (engineering: covers the shield shell and the armour plates).
inline constexpr double k_camera_suit_hide_margin_mm = 150.0;

/// \brief Whether `camera_mm` lies inside the capsule of a suit standing with its feet at
///   `feet_mm`, inflated by k_camera_suit_hide_margin_mm.
/// \pre radius_mm > 0; height_mm >= 2 * radius_mm.
/// \detail True iff the distance from `camera_mm` to the segment from `feet_mm + (0, 0,
///   radius_mm)` to `feet_mm + (0, 0, height_mm - radius_mm)` is strictly less than
///   `radius_mm + k_camera_suit_hide_margin_mm`. The 3D renderer skips that suit's body mesh and
///   shield and overcharge shells while this holds for the active camera. Pure.
[[nodiscard]] bool cameraInsideSuit(unbound::render3d::Vec3 const& camera_mm,
                                    unbound::render3d::Vec3 const& feet_mm, double radius_mm,
                                    double height_mm);

/// (changed) updateChaseCamera \detail: "... `map` resolves render3d::resolveCameraBoom from the
///   base `ego_pos + (0, 0, k_camera_boom_base_height_mm)` over the pivot `ego_pos + (0, 0,
///   k_chase_height_mm)` to `pivot + side * dolly_distance_mm`, with k_camera_arm_clearance_mm
///   and k_camera_arm_step_mm. The look target is unchanged."
/// (changed) updateThirdPersonCamera \detail: "... the position is render3d::resolveCameraBoom
///   from the base `ego_pos + (0, 0, k_camera_boom_base_height_mm)` over the pivot to the
///   desired eye, with k_camera_arm_clearance_mm and k_camera_arm_step_mm; on an open map (every
///   boom point clear) the eye is exactly the desired point. The arm stays horizontal ..."
```

### Blast radius

| header | target | rdeps |
|---|---|---|
| `render/camera_arm.hpp` | `//src/unbound/render:camera_arm` | 24 |
| `render/view_cameras.hpp` | `//src/unbound/render:view_cameras` | 22 |
| `render/view_tuning.hpp` | `//src/unbound/render:view_tuning` | 31 |

No header that the whole tree includes. Changed files: `camera_arm.hpp/.cpp`, `view_cameras.hpp/.cpp`, `view_tuning.hpp`, `renderer3d_impl.cpp`, `render/BUILD.bazel`; 7 files in one module, about 50–70 coder turns.

Cost per frame: the renderer updates the chase and third-person cameras every frame (`renderer3d_impl.cpp` about lines 491–501), so that is two booms per frame, ≤ 2 × 64 µs on the worst probed map. That is about 1.3 % of a 10 ms frame and is accepted. Updating only the active camera is a follow-up.

### Derived data

None: no map, snapshot, kernel hash, layout or hold table changes. The existing tests that rely on the 1 m minimum or on `resolveSpringArm` for third person are the tester's: `render/camera_arm_test.cc` keeps testing `resolveSpringArm`, and `view_cameras_test.cc`'s flat-map third-person tests still hold (open map, case (1)).

## Acceptance criteria

1. `resolveCameraBoom` and `cameraPointClear` exist in `render/camera_arm.hpp` with the Doxygen above. `updateThirdPersonCamera` and `updateChaseCamera` call `resolveCameraBoom` with base `ego_pos + (0, 0, k_camera_boom_base_height_mm)`. No caller of `resolveSpringArm` remains outside `firstPersonCameraPositionMm`.
2. `k_camera_arm_min_distance_mm` no longer exists (`grep -rn k_camera_arm_min_distance_mm src` is empty).
3. For every suit, every default port (`GameConfig{}`), wheel scales 0.4, 1 and 4, and yaws in steps of 45°, on a flat open map the third-person position equals the desired point. For every suit, `cameraInsideSuit` of that position and the feet is false.
4. On the baked `testbed`, `cave` and `tutorial` maps, at the probe poses listed in the test contract, the third-person and chase positions are `cameraPointClear(map, ·, k_camera_arm_clearance_mm)` for every suit and default port.
5. `renderer3d_impl.cpp` skips `addSuitBody`, the shield shell and the overcharge outline for the ego and for any other agent exactly when `cameraInsideSuit(cam.position, …)` holds for that agent. Every other draw of that agent is unchanged (readable in the diff).
6. `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.

## Test contract

`cameraPointClear` (hand-built maps, as in `camera_arm_test.cc`'s fixtures):
- Flat floor at z = 0: clear at z = c + 1 mm above the floor; not clear at z = c − 1 mm, for c = 250 and c = 0 (c = 0 means 1 mm above clear and 1 mm below not clear).
- A region wall (vertical face) at x = 0 with rock at x < 0: clear at x = c + 1, not clear at x = c − 1. This is the lateral case the old arm lacked.
- A box structure: not clear 1 mm outside its face at c = 250, clear at c + 1 from the face, and not clear at its centre for c = 0.
- Diagonal points: a point whose axis neighbours are all clear but a cube-corner direction meets a structure edge at distance c is not clear (one case).

`resolveCameraBoom`:
- Open map (every point clear): returns `desired` bit for bit, also when `pivot` is above `base` and `desired` is off to the side.
- Wall between pivot and desired: the result lies on leg 2, is clear, and moves away from the pivot by less than |desired − pivot|. One step_mm earlier than the result, or further along it, the point is not clear (within the bisection resolution).
- Ceiling below the pivot (`base` clear, `pivot` in rock): the result lies on leg 2 translated down. The result's z is below the ceiling minus c, and its horizontal offset from `base` equals that of `desired − pivot` when nothing else blocks.
- `base` not clear (a structure through the base): returns `base`.
- Wall right behind `base` (closer than c past the base): the result is within one step of `base`. There is no 1 m minimum.
- Zero-length legs (`base == pivot == desired`): returns `base`.
- step_mm < 1 is treated as 1 (it terminates). Only a precondition violation of step_mm ≤ 0 is undefined, so do not test that.

`cameraInsideSuit`:
- On the axis: true. At horizontal distance r + 150 − 1 at mid height: true; at r + 150 + 1: false.
- Above the head: at `feet + (0, 0, H - r + r + 150 - 1)` true, at `… + 1` false. Below the feet the same holds mirrored.
- Every suit from the suit table.

Smoke (baked maps, `data = ["//maps:all_fpsmaps"]`; poses are the probe's EVENT poses, feet in mm, where today's camera ends in solid):
- testbed: light at (7777, −36000, 341) yaw 0 and at (0, −36000, 549) yaw 45°, 90° and 135°, port 1.
- cave: light at (−123360, −120000, 952), port 1, yaws 0° to 315°.
- tutorial: light at (−3299, −215910, 1241), ports 2 and 3, yaws 45°, 90°, 270° and 315° (a structure).
- At each one, `updateThirdPersonCamera` gives a position that is `cameraPointClear(map, ·, k_camera_arm_clearance_mm)` or equals the base. Do the same for `updateChaseCamera` with `Slice{}` at the same feet.

Do not test: the values 250, 900 or 150 themselves, the stencil's exact layout beyond the documented points, the timing, or which structures the broad phase keeps.

## Playtest steps

P-REN-76 Third-person camera against walls and structures (`./play --host`, `bots 0`, 3D, every suit, ports 1, 2 and 3 (`third_*` keys), wheel in and out):
- rabbit_hole: stand in each tunnel mouth at the NW and walk along the tunnel walls. In the cavern, back into a steep side.
- cave: stand at the border where the ceiling meets the floor and turn round.
- tutorial: stand against the booth walls and the hall walls; walk past pillars and door frames.
- drop and skatepark: stand next to and under structures, back against a pipe.
- Correct: the view never shows the inside of rock or of a structure, the far side of a wall, or sky through the ground. Near a wall the camera comes in close. Pressed into a corner it may sit in the own body, and then the suit is not drawn while the weapon, thrusters and shadow still are.
- Wrong: rock or structure interior on screen; the suit's inside visible (polygons from behind); the camera stuck 1 m into a wall.
- Over-corrected: the camera pulled in to the body on open ground or under an open sky; the body vanishing at the normal port distances; a pole or thin post you walk past pulling the camera in for longer than the moment it is between you and the camera.
- Also judge (input for the easing follow-up): how much the instant snap-out after a pull-in bothers you.

## Sequencing

1. `render/camera_arm.hpp/.cpp` and `render/BUILD.bazel` (`:camera_arm` gains `//src/unbound/world:structure_bounds`, `//src/unbound/world:structure_contains`): add `cameraPointClear` and `resolveCameraBoom`; update `resolveSpringArm`'s comment and the `\todo` links. Builds on its own: no caller changes yet.
2. `render/view_cameras.hpp/.cpp`: add `k_camera_boom_base_height_mm`, `k_camera_suit_hide_margin_mm` and `cameraInsideSuit`; switch `updateThirdPersonCamera` and `updateChaseCamera` to the boom; update their Doxygen. `render/view_tuning.hpp`: remove `k_camera_arm_min_distance_mm` and rewrite the spring-arm comment block for the boom. The step builds green; the old `view_cameras_test` stays valid (open maps).
3. `render/renderer3d_impl.cpp`: the `cameraInsideSuit` gate on `addSuitBody` and the shield and overcharge shells, for the ego block and the agent loop.

The plan touches no file that the open plans touch, except `renderer3d_impl.cpp` (any render plan); that file gets two small hunks.

## Out of scope / follow-ups

- Easing the boom back out after a pull-in (ISSUE 26-09-13-00 (a)); the playtest's last line collects the input for it.
- Update only the active camera per frame (saves the second boom).
- Deployables as boom obstacles.
- The light body overlapping a structure on drop (probe: 8 poses, light suit only). If P-REN-76 shows a light suit standing inside a drop structure, file it as a physics issue.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (base inside every capsule; open-ground hide margins per port and wheel scale; near-rectangle reach).
- [x] Every "Current state" claim is cited from code read at `e62529a`.
- [x] Probe `generated/probe/camera-boom-1/` (BASE `e62529a`), sanity passed (walk x_final 500, as in eye-solid-1).
- [x] P-REN-76 is free; ISSUE 26-09-13-00 and 26-07-31-02 exist; no scene shots.
- [x] No new dependency edge outside the allowed `render:camera_arm -> world`.
- [x] Blast radius filled in; 7 files, one module.
- [x] No simulation change.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
