# PLAN-first-person-eye-clear: the first-person camera stays out of the map volume

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-11.md ("clipping with near terrain and looking through walls … looking through walls is the same on amd/linux"). Developer in the planning session: it happens pressing into a wall, and on `cave` standing inside at the border looking through the ceiling.
Concept sources: none.
Owner of the plan: planner + developer.

First of two parts. This one removes the measured cause; what it does not explain (the NVIDIA-only cutoff, and any see-through at a wall this cause does not cover) stays in `PLAN-view-through-geometry` (draft).

## Goal

The first-person view never looks out from inside rock.
Where a ceiling comes down to the floor or a layer forms a steep face, the simulation stops only the body's centre column, so the eye, which sits up to 0.33 m ahead of the body's axis, can end up inside the map volume and see through it from behind. The camera is pulled back along the eye's own offset until it is in the open; the simulation's eye does not move.

## Scope

- In: the first-person camera position (own view and the spectator's first-person follow) is the eye point when that is clear of the map volume, else the furthest clear point between the body's axis and the eye.
- Out:
  - The simulation's eye point (`lookEyeOffset`, `eyePoint`): unchanged, so lasers, aim and rounds do not move and the kernel hashes stay.
  - Structures: a structure holds the capsule at its radius and the eye stays inside the capsule (measured below); the arm does not query them.
  - The near plane, depth clip, depth bias, third-person and chase cameras.
  - Making the capsule collide with layer faces (a simulation change).

## Current state

Read at `a52f466` (code unchanged at `4aa7cf4`).

- `render/view_cameras.cpp` `firstPersonEyeOffsetMm(suit, yaw, pitch)`: `(f cos yaw, f sin yaw, u)` with `(f, u) = lookEyeOffset(suit, pitch)`; `updateFirstPersonCamera(camera, ego_pos, suit, yaw, pitch)` puts the camera at `ego_pos` plus that offset, with no query of the map. Callers: `render/renderer3d_impl.cpp` lines 345 (seed) and 502 (every frame, `*m_map` at hand), `shell/follow_camera_pose.cpp` line 28 (`followCameraPose`, which already takes `GameMap const& map`).
- `render/camera_arm.hpp` `resolveSpringArm(map, pivot, desired, min_distance_mm, clearance_mm, step_mm)`: the furthest point from `pivot` towards `desired` that is clear of the map's solid intervals (`world/volume_sample.hpp` `solidIntervals`: layers and regions, no structures), `clearance_mm` padding floors and ceilings only, bisection-refined; returns `desired` when nothing blocks and `pivot + dir * min` when the pivot itself is not clear. `render:view_cameras` already depends on it (the third-person and chase cameras).
- Contact: `physics/volume_contact.cpp` `classifyVolumeContact` and `pinchDepth` judge the column under the body's centre (footprint samples only choose the bearing face); region boundaries and structures push the capsule out by its radius.
- The scene is drawn with depth clamp (no pipeline sets `enable_depth_clip`), so a face in front of the camera is never cut by the near plane; a camera behind a face sees through it (terrain culls nothing, ceilings and region walls cull one side).
- STATUS "Rendering 3D" (cameras). Related issue, not closed: `26-09-07-00` (ego first-person view polish).

### Probes

`generated/probe/playtest-1111-1/` (BASE `a52f466`, sanity passed), `== A1 eye ==` and `== A2 press ==`:

| | light | medium | heavy |
|---|---|---|---|
| Capsule radius, height | 300, 1800 mm | 500, 2000 mm | 700, 2200 mm |
| Eye forward of the axis: looking level / largest (pitch -75 degrees and below) | 83 / 285 mm | 85 / 309 mm | 87 / 329 mm |
| Eye behind the axis looking straight up | 156 mm | 171 mm | 182 mm |
| Eye height: lowest / highest over all pitches | 1445 / 1699 mm | 1605 / 1874 mm | 1759 / 2050 mm |
| Eye to capsule surface, least | 14.8 mm | 191 mm | 371 mm |
| Gap to a box wall the suit walks into | 0 mm | 0 mm | 0 mm |

`generated/probe/eye-solid-1/` (BASE `4aa7cf4`, sanity passed: a medium suit walked into a box stops at exactly its radius with its eye free). Each suit walked from 9 x 9 start columns on every standable floor in 8 headings for 3 s on `cave`, `skatepark`, `rabbit_hole` and `drop`; the eye point at pitch 0, -45 and -89 degrees was tested against the map volume and every structure whenever the suit was nearly at rest:

- `rabbit_hole`: in 4 of 10 runs that ended pressed, for the light and for the medium suit each, the eye was inside the map volume at pitch -45 and -89 degrees, 10 to 40 mm deep along the heading, with the capsule's front at mid-height free (the solid is above: a roof coming down). The medium suit, in runs that touched only briefly, had its eye 40 mm deep at pitch 0 with the capsule's mid-height front in the volume too (a steep layer face); the deepest pull-back needed anywhere was 270 mm.
- Never inside a structure. The point on the body's axis at eye height was free in every run on every map. The heavy suit had no event.
- `cave`, `skatepark`, `drop`: no event, on 4 to 12 pressed runs per map and suit. The sweep is thin: it shows the fault exists and what kind it is, not how often it occurs or that the 23:02 playtest shots are this fault.

Poses with the eye in the volume, for the smoke test (rabbit_hole, feet in mm, heading yaw): light (-22489, 7452, -499) yaw 45 degrees at pitch -45; medium (-22544, 7024, -648) yaw 45 degrees at pitch -45; medium (7926, 8186, -2303) yaw 45 degrees at pitch 0.

## Design

- `render/view_cameras.{hpp,cpp}`: new `firstPersonCameraPositionMm`; `updateFirstPersonCamera` takes the map and uses it. `firstPersonEyeOffsetMm` is unchanged (it stays the statement of the simulation's eye, which `animation/flag_pose.hpp`, `shell/follow_camera_pose_test.cc` and `app/look_pitch_smoke_test.cc` read).
- `render/renderer3d_impl.cpp`: both calls pass the map (`map` in the constructor, `*m_map` per frame). `shell/follow_camera_pose.cpp`: passes its `map`.
- No new dependency edge (`render:view_cameras` -> `render:camera_arm` -> `world:volume_sample` exists). Render thread only.
- Rule: pivot = the body's axis at the eye's height, `ego_pos + (0, 0, o.z)`; desired = `ego_pos + o`, with `o = firstPersonEyeOffsetMm(...)`; position = `resolveSpringArm(map, pivot, desired, 0, k_first_person_eye_clearance_mm, k_first_person_eye_step_mm).position`.
- Numbers, both in `view_cameras.hpp`, engineering:
  - `k_first_person_eye_clearance_mm = 30`: daylight kept under a ceiling. It must stay below the least headroom over the pivot, so the pivot is clear wherever the centre column fits the body: suit height minus highest eye height is 101 mm (light), 126 mm (medium), 150 mm (heavy).
  - `k_first_person_eye_step_mm = 50`: the arm is at most 329 mm long, so at most 7 marching samples plus the 20 bisection steps; no layer face is thinner than a step.
- The camera's yaw, pitch, near and far planes and the roll rule are as before.

### Public API sketch

```cpp
// render/view_cameras.hpp

/// \brief Daylight the first-person camera keeps from a floor or ceiling of the map volume, mm
///   (engineering; below every suit's height minus its highest eye height).
inline constexpr double k_first_person_eye_clearance_mm = 30.0;
/// \brief Marching step of the first-person camera's arm, mm (engineering).
inline constexpr double k_first_person_eye_step_mm = 50.0;

/// \brief Where the first-person camera stands for a body with its feet at `ego_pos`: the eye
///   point `ego_pos + firstPersonEyeOffsetMm(suit_type, heading_yaw, view_pitch)` when the way
///   to it is clear of the map volume, else the furthest clear point towards it.
/// \pre as `firstPersonEyeOffsetMm`; `map` as `render3d::resolveSpringArm` needs it.
/// \detail With `o` that offset, `pivot = ego_pos + (0, 0, o.z)` (the body's axis at the eye's
///   height) and `eye = ego_pos + o`, the result is `render3d::resolveSpringArm(map, pivot, eye,
///   0, k_first_person_eye_clearance_mm, k_first_person_eye_step_mm).position`. So: it lies on
///   the segment from `pivot` to `eye`, at the eye's height; it is exactly `eye` when no
///   marching sample of that segment is nearer than the clearance to a floor or ceiling of the
///   map's solid intervals or inside them; otherwise it is the last clear point before the first
///   blocked sample (bisection-refined), and `pivot` itself when `pivot` is not clear.
///   Structures are not queried. On a map whose volume the segment never meets (open ground)
///   the result equals `eye` bit for bit. Pure.
[[nodiscard]] unbound::render3d::Vec3 firstPersonCameraPositionMm(
    unbound::GameMap const& map, unbound::render3d::Vec3 const& ego_pos,
    unbound::suit::SuitType suit_type, double heading_yaw, double view_pitch);

/// \brief Positions the first-person camera at `firstPersonCameraPositionMm(map, ego_pos,
///   suit_type, heading_yaw, view_pitch)`, looking along (`heading_yaw`, `view_pitch`). No dolly.
/// \pre as `firstPersonCameraPositionMm`.
/// \detail (unchanged) Leaves `camera->vertical_fov` untouched; sets near/far to
///   k_chase_near_mm / k_chase_far_mm and `camera->roll = 0`.
void updateFirstPersonCamera(unbound::render3d::Camera3D* camera,
                             unbound::render3d::Vec3 const& ego_pos,
                             unbound::suit::SuitType suit_type, double heading_yaw,
                             double view_pitch, unbound::GameMap const& map);
```

```cpp
// shell/follow_camera_pose.hpp, followCameraPose's Doxygen, the k_first sentence becomes:
///   `k_first`: at `render::firstPersonCameraPositionMm(map, anchor, agent.spawn.suit_type,
///   look.yaw_rad, look.pitch_rad)`, oriented (`look`).
```

### Blast radius

- `//src/unbound/render:view_cameras`: 21 dependents. `//src/unbound/shell:follow_camera_pose`: 11. `renderer3d_impl.cpp` is a source of `render:backend_3d`.
- 5 changed files (`view_cameras.hpp`, `view_cameras.cpp`, `renderer3d_impl.cpp`, `follow_camera_pose.hpp`, `follow_camera_pose.cpp`), 2 modules, about 50 coder turns. The signature change of `updateFirstPersonCamera` breaks its three test callers (`render/view_cameras_test.cc`), the tester's.

### Derived data

None in the simulation: kernel hashes, snapshots and replays untouched. Scene-viewer first-person shots are unchanged wherever the eye is in the open (bit-identical position). Cost: up to 27 `solidIntervals` queries per frame for the one first-person camera (ISSUE 26-07-31-02 tracks query cost; the third-person arm already does more).

## Acceptance criteria

1. `updateFirstPersonCamera` has the map parameter and no caller computes a first-person camera position without the map (`grep -rn "updateFirstPersonCamera" src tools tests` shows the three call sites passing one).
2. For each suit, on a flat map without ceilings, `firstPersonCameraPositionMm` equals `ego_pos + firstPersonEyeOffsetMm(...)` exactly for every yaw and pitch.
3. For each suit, under a ceiling that leaves the body's height at the centre column and comes down ahead so that the eye point is inside it, the returned point is outside the map volume, at the eye's height and on the segment from the axis to the eye.
4. On the baked `rabbit_hole` map, at the three poses listed under Probes, `pointInSolidColumn` is true for the eye point and false for `firstPersonCameraPositionMm`.
5. `followCameraPose(..., k_first, ...)` returns the same position as `firstPersonCameraPositionMm` for the blended anchor.
6. `kernel_identity_test` passes without re-pinning; `tools/run_tests.sh` passes.

## Test contract

`firstPersonCameraPositionMm`:
- Classes: eye clear (open ground; under a high ceiling); eye inside a descending ceiling; eye inside a steep layer face; eye clear but within the clearance of a ceiling (pulled back until the clearance holds); pivot itself not clear (result is the pivot); pitch looking up, where the offset points backwards (the arm then runs backwards from the axis).
- Boundaries: a ceiling exactly the clearance above the eye's height counts as blocked or clear as `resolveSpringArm` documents; one millimetre either side behaves accordingly.
- Relations: the result's z equals the eye's z; its plan distance from the axis is between 0 and the eye's; for a clear eye it is the eye bit for bit; a structure enclosing the eye changes nothing.
- For each suit; yaw at several headings (the result rotates with the heading on a symmetric map).

`updateFirstPersonCamera`: position as above, yaw, pitch, roll 0, near and far unchanged, `vertical_fov` untouched.

`followCameraPose`: `k_first` equals the function above; the other views unchanged.

Smoke: criterion 4, asserting first that the eye point is in the volume at each pose (so a changed map shows as a failed premise, not a pass).

Do not test: 30 and 50 as literals, the number of marching samples, the probe's pull-back depths.

## Playtest steps

- P-REN-74 3D first person, light then medium, `fov_deg` 90 and 110. (a) `rabbit_hole`: walk into the places where the tunnel roof or a trench roof comes down to the floor, and into the cavern's steep sides; look down, level and up while pressing forward. (b) `cave`: stand inside at the border where the ceiling meets the floor and look up along it. Correct: the rock always fills the view; the view may sit a few centimetres back from where it was and the own collar may show when looking straight down. Wrong: sky, the map's underside or the far side of a wall seen through the rock. Over-corrected: the view visibly jumping back and forth while walking along a roof line. (c) Say whether the wall of the 11-11 playtest shots (23:02) still shows through; if it does, note map, spot and suit for `PLAN-view-through-geometry`.

## Sequencing

1. `view_cameras.hpp` / `.cpp`: the two constants, `firstPersonCameraPositionMm`, `updateFirstPersonCamera` with the map; in the same commit the three call sites (`renderer3d_impl.cpp` twice, `follow_camera_pose.cpp`) and `follow_camera_pose.hpp`'s sentence, since the signature change does not build without them.

One step. Parallel with every other open plan (no shared file).

## Out of scope / follow-ups

- `PLAN-view-through-geometry` (draft): the NVIDIA-only cutoff of near geometry, and any wall that still shows through after this plan.
- The simulation's eye can be inside rock at the same places (laser and aim rays start there); `26-09-28-20` and `26-11-04-00` are its neighbours. Not planned.
- A capsule that collides with layer faces would remove the cause; it is a contact rewrite.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief` and `\pre`.
- [x] Numbers: clearance 30 mm against headroom 101 / 126 / 150 mm (1800 - 1699, 2000 - 1874, 2200 - 2050); arm at most 329 mm, 7 samples of 50 mm.
- [x] "Current state" cited from code read for this plan.
- [x] Two probes with path, BASE and passed sanity lines; the sweep's thin coverage is stated; derived data listed.
- [x] P-REN-74 is free; issue IDs exist; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover the "In" scope line, for each suit.
- [x] Open questions empty.
