# PLAN-ski-board-visuals: ski disc board, landing preparation, wall-lock lean, steadying jets, first-person tilt

Status: ready
High pair: no
Backlog source: none on disk. The developer's planning request of 2026-10-01, verbatim:
> Generate a plan to improve the visual fidelity of skiing.
> The current bowl shall be replaced by a disc shape (two half bowls) that span the 10cm skiing cushion. Directional forming like before, giving a board shape.
> Animation wise, the body shall prepare to skii 1m before it actually lands if ski button is pressed and velocity points towards the ground.
> For attached skiing, the body shall be leaned 45 degree towards that wall, feet standing on a skiing disc that has the same roll angle and is else shaped forwards along the wall.
> Make sure steadying jets fire down, orthogonal to the disc-board, i.e. apply force upwards into the wall.
> Visual tiling shall be an option for 1st person where can set how much of the roll in percent shall be used in ego view, default to 33 percent.

("Visual tiling" means camera *tilting*: a roll of the first-person view.)

Concept sources:
- `csvs/unbound - movement.csv` row 19: `general,"puts you perpendicular to floor/wall, camera roll/pitch only influenced very little"`;
- row 22: `on wall: forward + ski,"wallrun/-slide (accelerate up to normal run speed, slide above)"`;
- `csvs/unbound - hud.csv` row 13: `artificial horizon,"visualizing your feet's roll and pitch angles (since your view is not affected by that (apart from disableable/scalable (by default very slight) tilting)"`.

Developer decisions taken in planning (2026-10-01), referenced below as P1–P3. The first draft of this plan had a 45° whole-body lean; the developer rejected it because the drawn feet stood about a metre outside the hit capsule ("a huge discrepancy between hit-capsule and visual is a no-go").
- **P1**: a ski lock leans the **body slightly**, `k_ski_lock_body_lean` = 10° toward the face about the existing shoulder pivot. The **feet roll further** at the ankles, `k_ski_lock_foot_lean` = 45° from world up toward the face, and the board stands under them at that same tilt. The body is still leaned, and promise D already broke at 1° in D22's probe, so promises B and D (gun clear of the body, right hand reaches the grip) are **exempt while locked**; `structure_supported` keeps D22. The drawn body must stay close to the hit capsule: the drawn sole point and head joint stay within the capsule radius of its axis, for every suit.
- **P2**: the first-person tilt takes its percentage of the **board (feet) roll** of a lock: 45° looking along the wall, about 15° of view roll at 33 %. This follows hud.csv row 13, where view tilting relates to "your feet's roll". The flight lean never rolls the view.
- **P3**: the steadying jets exhaust **orthogonal to the board**, along its down normal: down and away from the wall. The reaction pushes the suit up and into the wall. Every pod (pack and shins) uses the board's axis, not the body's.

Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Skiing should read as standing on a board: a thin lens-shaped disc that fills the 10 cm hover cushion, a body that drops into its ski crouch just before touchdown, and on a wall lock a body leaning into the wall on a tilted board with visibly firing steadying jets. In first person, a scalable view roll (default a third of the lean) makes the wall-run felt without taking away aim stability. This is presentation fidelity for the 3D path of TARGET.md item 5 (first/third-person play); the simulation only gains two presentation flags.

## Scope

In:
1. The ski dish becomes a **lens**: two mirrored spherical caps sharing one rim. Its top is at the feet and its bottom just above the ridden surface, so it spans the ski cushion. Its outline is unchanged: round 2r when omnidirectional, a 3r × 1r board along the steer axis when directional. This applies in 3D and in the 2D profile.
2. **Landing preparation**: the sim sets `AgentBody::ski_preparing` while ski is held, the field is not yet acting, a ski surface is within 1 m and the velocity points into it. The body then takes its ski pose (crouch, no flight lean) before touchdown, on every viewer.
3. **Lock pose** (P1): while `ski_locked`, the body leans 10° toward the face and the feet roll to 45° from world up toward it (a new foot rotation in `BodyMotion`). The disc stands under the drawn feet with the feet's up as its axis and its long axis along the ski heading. The drawn sole and head stay within the capsule radius.
4. **Steadying jets** (P3): the sim sets `AgentBody::ski_lock_assisting` on ticks where the lock assist added speed. Every viewer then draws the thruster pods firing along the board's down normal (down and away from the wall), so the push is up and into the wall.
5. **First-person tilt** (P2): `Camera3D` gains a roll. The ego's first-person camera rolls by `first_person_tilt_percent` % (graphics config, 0–100, default 33, live) of the smoothed board roll of a lock.
6. Scene viewer: an `attach:<ms>` action and a `--tilt-percent N` flag, plus two scene scripts, so the art critic can photograph landing and wall lock.

Out (do not add; follow-ups listed at the end):
- Renaming `SkiDish*` / `ski_dish.*` to "disc". The names stay; the Doxygen says "lens".
- Showing the disc during landing preparation. The disc still follows `skiing` and its hold-and-fade.
- Tilt for a spectator's first-person follow (`app/follow_camera_pose.cpp`), for the third-person, chase and override cameras, and for the 2D view.
- Any lean in 2D (TARGET: the 2D view is capsule-only). The 2D lens always spans the cushion.
- Blending the disc between the leaned and the cushion pose when a lock ends. It snaps; see playtest.
- Moving the first-person eye with the leaned head. The eye stays at `firstPersonEyeHeightMm` above the feet.
- Any change to ski physics, energy, lock rules, or the thruster aim model (`thrusterAim`).

## Current state

- **Dish**: `src/unbound/render/ski_dish.hpp`/`.cpp` (target `//src/unbound/render:ski_dish`).
  - `skiDishPose` places a single open spherical cap with its lowest point at the feet (`body.position`) and its rim `k_ski_dish_height_mm` (200 mm) higher, axis `ski_normal`, with a terrain lift that only runs when the axis came from the ground sample.
  - `resolveSkiDish` / `SkiDishHold` / `approachSkiDishShape` hold, fade and blend it.
  - `skiDishSliceProfile` feeds the 2D profile (`render/renderer.cpp` `drawSkiDishProfile`, file-local).
  - Tuning lives in `render/ski_dish_tuning.hpp` (leaf; `entity_renderer` builds the unit cap mesh from `k_ski_dish_mesh_height`).
  - 3D draw: `render/entity_effects.hpp` `addSkiDish` → `EntityRenderer::addTranslucentDish(bottom, up, long_axis, long_r, short_r, height, color, glow)`.
  - ISSUES "Ski-remodel leftovers" (g) records that the rim covers the soles edge-on ("ankle-deep") and that the terrain lift no longer runs while skiing; this plan replaces both.
- **Ski field**: `src/unbound/physics/ski_field.hpp`.
  - `skiSurface(map, solids, feet, volume, up)` finds the nearest surface within `k_ski_range` (500 mm), measuring distance from the capsule surface to the surface.
  - `skiLockAssist` gives the lock's automatic jets.
  - `physics_world.cpp` ~1218 computes `ski1 = skiSurface(...)` at the end feet when `ski_held`; ~872–885 computes `lock_assist_applied` (runs only when `lock && ski_steered && !jetting`).
  - The lock assist **does not set `body.jetting`**, so today no pod fires while locked.
  - Constants live in `physics/constants.hpp` (`k_ski_layer` = 100 mm, `k_ski_range`).
- **State/wire**:
  - `AgentBody` lives in `physics/state.hpp`. `ski_held` exists only in `PlayerControls` and is not replicated.
  - The body codec is `sync/serialization.cpp` `putBody`/`getBody`, with `k_snapshot_format_version = 60` in `sync/serialization.hpp`.
  - `physics/kernel_identity_test.cc` pins `k_kernel_identity_hash` over the serialized state.
- **Body motion**: `src/unbound/animation/body_motion.hpp` (`BodyMotion`, `torsoSkeletonPose`) and `body_motion_drive.hpp` (`bodyMotionTarget`, `approachBodyMotion`, `resolveBodyMotion`, `crouchDrop`, the promises A–E file comment).
  - `root_pitch`/`root_roll` pivot the whole body about `P0 = feet + (0, 0, shoulder_up)`.
  - The flight lean applies only when airborne. The file comment's last paragraph records D22: a lean onto an attached face was removed because 1° already broke promise D.
  - `animation/weapon_clearance_test.cc` `expectAttachedPromises` (~line 951) pins A/B/D with `ski_locked` set on half its cases.
  - STATUS/PLAYTEST §GC, §GW.
- **Render rules**: no render target may depend on `physics:sim` (`scripts/check_structural_deps.sh` assertion 5). The 1 m lookahead must therefore run in the sim, and the renderer reads a flag.
- **Thrusters**: `render/entity_effects.hpp` `addThrusters` (GPU drawing, not unit-tested). It takes the wanted exhaust from `-debug.thrust_accel` (straight down below `k_thruster_min_thrust_mm_per_s2`) and fires pods only while `state.body.jetting && aim.fires`.
- **Cameras**:
  - `render/camera3d.hpp` `Camera3D` has yaw and pitch only. `cameraBasis` feeds `viewMatrix`, `screenRay` and `worldToScreen`.
  - `render/view_cameras.hpp` `updateFirstPersonCamera(camera, ego_pos, eye_height_mm, heading_yaw, view_pitch)` is called by `render/renderer3d_impl.cpp` `drawFrame` (~376, before `resolveBodyMotions(s)` at ~415) and at construction (~233), and by `app/follow_camera_pose.cpp`.
- **Config**:
  - `config/game_config.hpp` / `game_config_fields.cpp`: graphics fields such as `glow_percent` (`IntField`, live via `app/config_menu.cpp` `fieldAppliesLive`).
  - `render/renderer_api.hpp` `FrameScene::glow_percent` / `body_motion` are copied from config in `app/main.cpp` (~4502).
- **Scene viewer**:
  - `tools/scene_viewer/scene_script.hpp` `SceneAction::Kind` (no attach) and `parseSceneArgs` flags.
  - `--box <mm>` / `--box-yaw` place a box structure. PLAYTEST §GW notes the wall lock was never photographed.

## Design

Dependency direction:
- **No new package edge.** `physics` gains a function, a constant and two state fields.
- `animation:body_motion` / `:body_motion_drive` read the new state fields (already on `physics:types`).
- `render:ski_dish` gains pure functions on `Vec3d`. It stays on `core`, `physics:types`, `world` and `common:suit`.
- `render:entity_effects` already depends on `animation` (`BodyMotion`, `torsoSkeletonPose`).
- `render:view_cameras` gains a pure function on doubles.
- `config` gains a field; `app` copies it.
- Run `python3 scripts/unused_deps.py --check` and `scripts/check_structural_deps.sh` after each step.

Threads: everything new in render runs on the render/main thread inside the existing per-frame resolve. The sim flags are written by `step()` on the physics thread like every other body field.

Wire: snapshot format **60 → 61**. Two `bool`s are appended to the body codec after `ski_locked`, and `k_kernel_identity_hash` is updated in the same commit, whose message names "snapshot format 61: AgentBody::ski_preparing, ski_lock_assisting". No back-compat reader (GUIDELINES).

Config: new graphics key `first_person_tilt_percent`, an integer in [0, 100], default 33, applied live, not advanced. No KEYS.md change.

### Numbers

| Constant | Value | Lives in | Source |
|---|---|---|---|
| `k_ski_prepare_range` | 1000 mm | `physics/constants.hpp` | developer request: "prepare to ski 1m before it actually lands" |
| `k_ski_lock_body_lean` | 10° | `animation/body_motion_drive.hpp` | developer 2026-10-01 (P1): "just slightly lean"; the largest whole degree that keeps every suit's drawn sole within its capsule radius (`shoulder_up · sin 10°`: light 255 mm < 300, medium 281 < 500, heavy 309 < 700) |
| `k_ski_lock_foot_lean` | 45° | `animation/body_motion_drive.hpp` | developer request: "45 degree … disc that has the same roll angle"; P1: "more foot lean than body lean" |
| `k_ski_disc_surface_gap_mm` | 10.0 | `render/ski_dish_tuning.hpp` | engineering: the ski layer's ±10 mm hover band (ISSUES ski-remodel (e)), so the lens rides just above the surface it spans and never z-fights it |
| disc thickness | `k_ski_layer` − `k_ski_disc_surface_gap_mm` (90 mm) | computed in `ski_dish.cpp` | developer request: "span the 10cm skiing cushion" |
| `first_person_tilt_percent` default | 33 | `config/game_config.hpp` | developer request: "default to 33 percent"; concept hud.csv row 13 "by default very slight" |

Notes on the numbers:
- **Thickness**: two halves of `thickness / 2` each, each the unit cap of `k_ski_dish_mesh_height` scaled.
- **Deleted**: `k_ski_dish_height_mm` and `k_ski_dish_ground_clearance_mm`, together with the terrain lift.
- **Unchanged**: `k_ski_dish_omni_radius_scale` (2), `k_ski_dish_long_radius_scale` (3), `k_ski_dish_short_radius_scale` (1), `k_ski_dish_alpha` (the look of the whole lens), the hold/fade and the shape blend.

### Geometry decided (P1, P3)

Let `w` be the unit horizontal direction **into** the face (`-ski_normal` with z dropped, normalized). Two lean up vectors follow from it:
- body: `u = cos(k_ski_lock_body_lean)·(0,0,1) + sin(k_ski_lock_body_lean)·w`;
- feet and board: `b = cos(k_ski_lock_foot_lean)·(0,0,1) + sin(k_ski_lock_foot_lean)·w`.

`bodyMotionTarget` expresses `u` exactly in the body's heading basis `h`:
- `root_roll = asin(clamp(dot(u, h.right), -1, 1))`;
- `root_pitch = atan2(dot(u, h.horizontal), u.z)`.

With `torsoSkeletonPose`'s pitch-then-roll, the root (pelvis) `up` is then exactly `u` for every view heading: looking along the wall gives a pure roll, looking at the wall a pure forward pitch.

The feet get their own rotation **relative to the root** (new `BodyMotion::foot_pitch`, `foot_roll`; same pitch-then-roll convention, about the root's `right` and then the pitched `forward`, at each foot's own joint). With `T` the root axes of the target, the rotation is:
- `foot_roll = asin(clamp(dot(b, T.right), -1, 1))`;
- `foot_pitch = atan2(dot(b, T.forward), dot(b, T.up))`.

So each drawn foot's `up` is exactly `b`. Only the foot bones turn: thighs, shins and every origin are unchanged by the foot rotation.

The pivot stays `P0` (shoulder point on the capsule axis), so the drawn sole moves out from the face by `shoulder_up·sin 10°`: light 255 mm, medium 281 mm, heavy 309 mm. That is inside every capsule radius (300/500/700), so the drawn body stays close to the hit capsule (criterion 9). The head joint moves toward the face by a few centimetres.

The disc of a lock sits under the drawn feet:
- its top is at `bodySoleFrame(...).origin` and its axis is that frame's `up` (= `b` once settled);
- its long axis is the dish's own (the ski heading) projected off `b`. The ski heading is horizontal along the face, so it is already perpendicular to `b`.

The wall-side edge of the board stays clear of the face: the sole is ≥ 255 mm on the far side of the axis, and the board's half-width toward the face is `r·cos 45°`.

The steadying exhaust is `-b`, the board's down normal, for every pod. The flame points down and away from the wall, and the reaction pushes the suit along `b`, up and into the wall (P3).

The first-person tilt reads the board's roll in the heading basis, `board_roll = asin(clamp(dot(b, h.right), -1, 1))` (P2).

### Public API sketch

#### `physics/ski_field.hpp`

```cpp
/// \brief As `skiSurface`, with `range` in place of `k_ski_range` everywhere: the candidate gate
///   (`distance <= range`), the structure query's inflation (`radius + range`, distance
///   `range - penetration`) and the region cylinder (`radius + range`, distance
///   `range - penetration`).
/// \pre `range > 0`; `up` unit; `volume` the agent's capsule.
/// \detail The overhang rule, the distance floor at 0 and the tie-breaks are `skiSurface`'s.
///   `skiSurface(map, solids, feet, volume, up)` returns exactly
///   `skiSurfaceWithin(map, solids, feet, volume, up, k_ski_range)` (same fields, bit for bit).
///   A surface at distance `d` from the capsule is found for every `range >= d` and not for
///   `range < d`. Its reported `distance` and `normal` do not depend on `range` (terrain
///   exactly, structures and regions within 1e-6 mm and 1e-9). Pure.
[[nodiscard]] SkiSurface skiSurfaceWithin(GameMap const& map,
                                          std::span<StructurePrimitive const> solids,
                                          Vec3<Length> const& feet, Capsule const& volume,
                                          Vec3<double> const& up, Length range);
```

`skiSurface` becomes a one-line call of `skiSurfaceWithin(..., k_ski_range)`. Its Doxygen gains "equals `skiSurfaceWithin` at `k_ski_range`".

#### `physics/constants.hpp`

```cpp
/// The distance (capsule surface to surface, as `skiSurfaceWithin`) within which a falling skier
/// takes its ski pose ahead of landing (`AgentBody::ski_preparing`); developer 2026-10-01: "prepare
/// to ski 1m before it actually lands".
inline constexpr Length k_ski_prepare_range = 1000.0 * mm;
```

#### `physics/state.hpp`, `AgentBody`

Both fields go after `ski_locked`, in this order:

```cpp
/// Presentation: whether this tick's step() ended preparing to land on skis -- `ski_held` this
///   tick, `skiing` false at the end of it, and `skiSurfaceWithin(map, solids, end feet, capsule,
///   skiUp(state), k_ski_prepare_range)` found a surface whose outward normal the end-of-tick
///   velocity points against (`dot(velocity, normal) < 0`, strictly). False on every other tick
///   (ski not held, skiing, nothing within range, moving along or away from the surface).
///   Replicated so every viewer poses the body. Never read by the sim.
bool ski_preparing = false;
/// Presentation: whether this tick's lock assist (the automatic jets of a ski lock,
///   `skiLockAssist` with the funded share) added speed, `applied > 0`. False whenever the
///   assist did not run (not locked, no steering, or jets held: `jetting`) and when it ran with
///   nothing to add (no downward drift, or no energy: funded share 0). Replicated so every viewer
///   draws the steadying jets. Never read by the sim.
bool ski_lock_assisting = false;
```

`physics_world.hpp`'s `step()` Doxygen gains a final numbered rule that states both assignments with the same wording. Implementation:
- After `ski1`/`skiing_out` (~1218), compute `skiSurfaceWithin(..., k_ski_prepare_range)` only when `ski_held && !skiing_out`, and test `dot` against `new_v` as finally written to `out.body.velocity`.
- Set `ski_lock_assisting = lock_assist_applied > 0`.

#### `sync/serialization.hpp`

`k_snapshot_format_version = 61`. The body codec appends `ski_preparing` and then `ski_lock_assisting` (`putBool` / `r.boolean()`) after `ski_locked`.

#### `animation/body_motion.hpp`

`BodyMotion` gains three **last** members, after `stride_lift`, so existing designated initializers keep their order:

```cpp
    /// The feet's pitch relative to the root, radians, about the root's `right`, positive tipping
    /// the foot's toe down (the root pitch's sign); 0 at rest. Turns each foot bone about its own
    /// joint (`torsoSkeletonPose`).
    double foot_pitch = 0.0;
    /// The feet's roll relative to the root, radians, about the foot-pitched `forward`, positive
    /// rolling right (the root roll's sign); 0 at rest. Turns each foot bone about its own joint.
    double foot_roll = 0.0;
    /// The world roll of the drawn board (the feet's up) of a ski lock in the body's heading
    /// basis, radians, positive right; 0 when not locked. No pose reads it; the first-person tilt
    /// does (render/view_cameras.hpp `firstPersonTiltRad`). Smoothed like every other field.
    double board_roll = 0.0;
```

`torsoSkeletonPose` change. Its legs paragraph "The foot's axes are `T`'s" becomes: "The foot's axes are `T`'s pitched by `foot_pitch` about `T.right`, then rolled by `foot_roll` about the pitched `forward` (both feet alike). Foot origins are unchanged by them, and so are thighs, shins and every other bone." Also:
- the "legs re-posed when" trigger does not include the foot angles (they only turn the foot axes);
- the exactness statements gain "with `foot_pitch == foot_roll == 0` the feet have exactly the axes they have today";
- frames stay orthonormal and right-handed.

```cpp
/// \brief Where the drawn feet stand and which way their soles face: the right foot bone's axes of
///   `torsoSkeletonPose(state, aim_dir, motion)`, with the origin at the rest feet point moved by
///   the root transform.
/// \pre as `torsoSkeletonPose`.
/// \detail Axes: exactly the right foot bone's axes of `torsoSkeletonPose(state, aim_dir, motion)`
///   (the rest pelvis axes pitched by `root_pitch`, rolled by `root_roll`, then pitched by
///   `foot_pitch` and rolled by `foot_roll`; the left foot has the same axes). Origin: `P0 -
///   T.up * shoulder_up`, with `T` the root axes (pitch and roll only), `P0 =
///   state.body.position + (0, 0, shoulder_up)` and `shoulder_up` from
///   `suitGeometry(state.suit_type).body_proportions` -- the point `state.body.position` maps to
///   under the root transform. With all four angles 0 the origin is `state.body.position`
///   (1e-9 mm) and `up` is `(0, 0, 1)`. The origin depends on `motion` only through `root_pitch`
///   and `root_roll`; the axes only through those and `foot_pitch`, `foot_roll` (not drop, torso,
///   head, stride or `board_roll`). Translating `state.body.position` translates the origin. Pure.
[[nodiscard]] inline BoneFrame bodySoleFrame(PlayerState const& state, Vec3<double> const& aim_dir,
                                             BodyMotion const& motion);
```

`approachBodyMotion` blends `foot_pitch`, `foot_roll` and `board_roll` with the same share as every other field, and its Doxygen lists them.

#### `animation/body_motion_drive.hpp`

```cpp
/// \brief How far a ski lock leans the body toward its face, radians (10 degrees; developer
///   2026-10-01, PLAN-ski-board-visuals P1: "just slightly lean"). The largest whole degree that
///   keeps every suit's drawn sole within its capsule radius (promise F). The lock is exempt from
///   promises B and D (file comment).
inline constexpr double k_ski_lock_body_lean = 10.0 * k_body_motion_degree;

/// \brief How far a ski lock rolls the feet and the board toward its face from world up, radians
///   (45 degrees; developer 2026-10-01, P1: "more foot lean than body lean").
inline constexpr double k_ski_lock_foot_lean = 45.0 * k_body_motion_degree;

/// \brief World up tipped `lean` toward the face `state` is locked onto, or empty when not locked.
/// \pre `0 <= lean < pi / 2`.
/// \detail With `n = state.body.ski_normal` and `n_h = (n.x, n.y, 0)`: when `body.ski_locked` and
///   `|n_h| > 1e-6`, returns `cos(lean) * (0, 0, 1) + sin(lean) * w` with `w = -n_h / |n_h|`
///   (unit; its horizontal part points into the face; angle to world up exactly `lean`).
///   Otherwise (not locked, or a locked state whose normal has no horizontal part -- the sim
///   never produces that, a lock face is steeper than 60 degrees) empty. Pure.
[[nodiscard]] inline std::optional<Vec3<double>> skiLockLeanUp(PlayerState const& state,
                                                               double lean);
```

`bodyMotionTarget`'s Doxygen and code change. Only these lines differ from today:
- **Locked** (`u = skiLockLeanUp(state, k_ski_lock_body_lean)` and `b = skiLockLeanUp(state, k_ski_lock_foot_lean)` have values):
  - `root_roll = asin(clamp(dot(u, h.right), -1, 1))`, `root_pitch = atan2(dot(u, h.horizontal), u.z)`;
  - with `T` the root axes these give (the heading basis pitched then rolled): `foot_roll = asin(clamp(dot(b, T.right), -1, 1))`, `foot_pitch = atan2(dot(b, T.forward), dot(b, T.up))`;
  - `board_roll = asin(clamp(dot(b, h.right), -1, 1))`; no flight lean.
  - Consequences (stated in the Doxygen), for every heading and pitch of `aim`, with `F = bodySoleFrame(state, aim.frame, target)`: the pelvis `up` of `torsoSkeletonPose(state, aim.frame, target)` equals `u` within 1e-9, `F.up` equals `b` within 1e-9, and `board_roll` is `b`'s roll in the heading basis.
- **Preparing** (`body.ski_preparing`, not locked): `root_pitch = root_roll = 0` (no flight lean even when airborne).
- **Otherwise**: the flight lean rule as today (airborne only); `foot_pitch = foot_roll = board_roll = 0`.
- `drop = crouchDrop(suit)` when `body.skiing || body.ski_preparing`. The walking rule, `torso_pitch` and `head_pitch` (which still adds `root_pitch`) are unchanged.
- "Depends on `state` only through …" gains `body.ski_locked`, `body.ski_normal` and `body.ski_preparing`.

The promises file comment changes:
- **B/D exemption**: the sentence "A and B hold as well with `body.structure_supported` or `body.ski_locked` set …" becomes "with `body.structure_supported` set …". A new sentence adds: "A ski lock leans the body `k_ski_lock_body_lean` and the feet `k_ski_lock_foot_lean` toward its face (P1, developer 2026-10-01). The held gun stays on the shot line, so while `body.ski_locked` promises B and D are not made: a hand may leave its grip and a gun may enter the body."
- **D22 paragraph**: keep it, reworded to say it now applies to `structure_supported` only.
- **New promise F (the drawn body stays at the hit capsule)**: under the lock target, for every suit, view yaw, view pitch −45..+45 and any horizontal `ski_normal`, both `bodySoleFrame(...).origin` and the head bone's origin of `torsoSkeletonPose` lie within the suit's capsule radius of the capsule axis. Their horizontal distance from `body.position` is below `describe(suit).radius`.

#### `render/ski_dish_tuning.hpp`

```cpp
/// The gap kept between the disc's bottom and the ridden surface, mm: the ski layer's +-10 mm
/// hover band, so the lens spans the cushion without dipping into the surface. Engineering.
inline constexpr double k_ski_disc_surface_gap_mm = 10.0;
```

`k_ski_dish_height_mm` and `k_ski_dish_ground_clearance_mm` are deleted. The `k_ski_dish_mesh_height` comment becomes "the rim height of one half of the lens (rim radius 1)".

#### `render/ski_dish.hpp`

`SkiDishPose` keeps its fields; its doc becomes:

```cpp
/// \brief A ski disc in world mm: a lens of two mirrored caps sharing one rim (the old dish name
///   is kept). `bottom_mm` is the lower cap's lowest point, `up` the lens axis, `height_mm` the
///   whole thickness: the top (upper cap's highest point) is `bottom_mm + up * height_mm` and the
///   shared rim lies in the plane through `bottom_mm + up * height_mm / 2` perpendicular to `up`,
///   an ellipse of `long_radius_mm` along `long_axis` and `short_radius_mm` across it.
struct SkiDishPose { /* bottom_mm, up, long_axis, long_radius_mm, short_radius_mm, height_mm */ };
```

`skiDishPose(state, map)` Doxygen, replacing the old placement and the whole terrain-lift bullet:
- `height_mm = toMillimetersF64(k_ski_layer) - k_ski_disc_surface_gap_mm`.
- `bottom_mm = feet - up * height_mm`, so the top is exactly the feet (`body.position`, 1e-9 mm).
- `up` is chosen as today (`ski_normal`, else the near ground sample, else `(0, 0, 1)`).
- Directional and omnidirectional `long_axis` and radii are as today.
- There is no terrain lift: on concave terrain the lens may cut the surface.

The three-argument `skiDishPose(state, map, shape)` gets the same placement and keeps its blend rules. `skiDishSliceProfile` is unchanged in formula; `height_mm` is documented as the full lens thickness.

```cpp
/// \brief Where a leaning body's drawn feet stand and which way their soles face
///   (animation/body_motion.hpp `bodySoleFrame`'s origin and `up`), for a disc that follows the
///   feet on a ski lock.
struct SkiDiscLean {
    Vec3d sole_mm;
    Vec3d up;
};

/// \brief `pose` moved under a leaning body: the same lens with its top on `lean.sole_mm` and its
///   axis `lean.up`.
/// \pre `lean.up` unit; `pose` a skiDishPose result (unit `up`, unit `long_axis`
///   perpendicular to it, positive radii and height).
/// \detail Result: `up = lean.up`; `long_axis` = `pose.long_axis` minus its component along
///   `lean.up`, normalized; when that is shorter than 1e-6, world +x projected off `lean.up` and
///   normalized (world +y if that is degenerate too, as the omnidirectional rule);
///   `long_radius_mm`, `short_radius_mm`, `height_mm` = `pose`'s; `bottom_mm = lean.sole_mm -
///   lean.up * height_mm`. With `lean = {pose.bottom_mm + pose.up * pose.height_mm, pose.up}`
///   the result equals `pose` (1e-9). Pure.
[[nodiscard]] SkiDishPose leanedSkiDish(SkiDishPose const& pose, SkiDiscLean const& lean);

/// \brief The alpha each of the lens's two halves is drawn with in 3D so that both together, seen
///   through, cover like one layer of `alpha`: `1 - sqrt(1 - clamp(alpha, 0, 1))`.
/// \detail `(1 - h)^2 == 1 - alpha` for `alpha` in [0, 1] (1e-6); 0 maps to 0, 1 to 1;
///   strictly increasing; below `alpha` for `0 < alpha < 1`. Pure.
[[nodiscard]] float skiDiscHalfAlpha(float alpha);
```

#### `render/entity_effects.hpp`

```cpp
/// \brief The ski disc of `state` (render/ski_dish.hpp resolveSkiDish over `hold`, `map` and
///   `now`), moved by leanedSkiDish when `lean` has a value, drawn as two halves with
///   EntityRenderer::addTranslucentDish in `effect_color` at skiDiscHalfAlpha(resolved alpha):
///   the lower cap at (bottom_mm, up, long_axis, long_r, short_r, height_mm / 2) and the upper cap
///   at (bottom_mm + up * height_mm, -up, long_axis, long_r, short_r, height_mm / 2). Nothing when
///   resolveSkiDish returns nullopt.
void addSkiDish(unbound::render3d::EntityRenderer& entity_renderer, SkiDishHold& hold,
                unbound::PlayerState const& state, unbound::GameMap const& map,
                unbound::TickPoint now, SDL_FColor effect_color,
                std::optional<SkiDiscLean> const& lean);

/// \brief What a suit's thrusters want this frame: the world exhaust direction and whether they
///   are lit.
struct ThrusterDemand {
    unbound::Vec3<double> exhaust;  ///< unit, world
    bool lit = false;
};

/// \brief The thruster demand of `state`, whose drawn board (feet) faces `board_up`.
/// \pre `board_up` unit.
/// \detail By case, first match:
///   - `state.body.jetting`: lit; exhaust `-normalized(debug.thrust_accel)` when its magnitude
///     exceeds `k_thruster_min_thrust_mm_per_s2`, else `(0, 0, -1)` (today's rule).
///   - `state.body.ski_lock_assisting` (the steadying jets of a ski lock): lit; exhaust
///     `-board_up` -- orthogonal to the board, pointing down and away from the face, so the
///     reaction pushes the suit along `board_up`, up and into the face (P3).
///   - otherwise: not lit; exhaust `(0, 0, -1)`.
///   Pure.
[[nodiscard]] ThrusterDemand thrusterDemand(unbound::PlayerState const& state,
                                            unbound::PlayerDebugInfo const& debug,
                                            unbound::Vec3<double> const& board_up);
```

`addThrusters` keeps its signature. Its Doxygen and body change:
- the wanted world exhaust is `thrusterDemand(state, debug, torso.bones[k_right_foot].up).exhaust`, with `torso` the `torsoSkeletonPose` it already builds; the foot's up is the board's (`bodySoleFrame`'s axes);
- every pod (pack and shins) maps that one world exhaust into its own bone's axes, as today;
- a pod fires when `demand.lit && aim.fires` (was `state.body.jetting && aim.fires`).

The flame, outlet, dash flash and backfire rules are unchanged.

#### `render/camera3d.hpp`

```cpp
    double roll = 0.0;  // radians about the view forward, positive tilts the view's up toward its right
```

`cameraBasis` Doxygen: "`forward` from yaw and pitch, as before. With `r0`, `u0` the roll-free right and up of today, `right = r0 cos(roll) - u0 sin(roll)` and `up = u0 cos(roll) + r0 sin(roll)`. Still orthonormal and right-handed (`right × up = -forward`). `roll == 0` gives exactly today's basis." `viewMatrix`, `screenRay` and `worldToScreen` follow through `cameraBasis`. The centre ray (`screenRay` at the viewport centre) does not depend on `roll`.

#### `render/view_cameras.hpp`

```cpp
/// \brief The first-person camera roll for an ego whose smoothed board roll is `board_roll_rad`
///   (animation/body_motion.hpp BodyMotion::board_roll):
///   `board_roll_rad * clamp(tilt_percent, 0, 100) / 100`.
/// \detail 0 at 0 percent or a zero board roll; equal to `board_roll_rad` at 100; same sign as
///   `board_roll_rad`; out-of-range percentages clamp. Pure.
[[nodiscard]] double firstPersonTiltRad(double board_roll_rad, int tilt_percent);
```

`updateFirstPersonCamera` keeps its signature and additionally sets `camera->roll = 0` (documented). It is the frame's roll-free placement, and the tilt is applied after the body motion resolves:
- In `Renderer3d::drawFrame`, after `resolveBodyMotions(s)`, set `m_first.roll = firstPersonTiltRad(heldBodyMotion(m_body_motion_hold, s.ego.agent_id).board_roll, s.first_person_tilt_percent)`, and set `m_active.roll` to the same value when the active camera is the ego's first-person camera (`!map_select && !s.camera_override && !s.follow_active && s.view_mode == ViewMode::k_first`).
- In every other case `m_active.roll` stays 0.
- The crosshair pick before it is unaffected: the centre ray is roll-free.

#### Config and scene

- `config/game_config.hpp`: `int first_person_tilt_percent = 33;` with a comment block like `glow_percent`'s.
- `game_config_fields.cpp`: `{"first_person_tilt_percent", ConfigSection::k_graphics, IntField{&GameConfig::first_person_tilt_percent, 0, 100}}`, not in `k_advanced_keys`.
- `app/config_menu.cpp` `fieldAppliesLive`: add the key, and add it to the Doxygen list in `config_menu.hpp`.
- `render/renderer_api.hpp` `FrameScene`: `int first_person_tilt_percent = 33;`, documented like `glow_percent`.
- `app/main.cpp`: copy it next to `scene.body_motion` (~4502).

#### Backends

- 3D (`renderer3d_impl.cpp` ~1286, ~1344): pass `lean` to `addSkiDish` as `SkiDiscLean{origin, up}` of `bodySoleFrame(state, aim.frame, motionOf(id))` when `s.body_motion && state.body.ski_locked`, using the same aim the body is posed with (`egoAim(s)` / `agentAim(s, agent.state)`); otherwise `std::nullopt`.
- 2D (`renderer.cpp` `drawSkiDishProfile`): draw the lens profile as two caps. The lower cap is anchored at the profile's bottom: the feet moved by `-(up_along, up_z) * height_mm` in the slice's (along, z) plane, with rim height `height_mm / 2`. The upper cap is the mirror (axis negated), anchored at the feet. Both use the dish alpha unchanged: in 2D the halves do not overlap.

#### Scene viewer (`tools/scene_viewer/scene_script.hpp`/`.cpp`, `scene_runner`)

- `SceneAction::Kind::k_attach`, token `attach:<ms>` (held, same form as `ski:<ms>`). It sets `PlayerControls::attach_held` while active.
- `--tilt-percent N` (integer in [0, 100], else `"invalid --tilt-percent '<v>'"`, default 33) is copied into `FrameScene::first_person_tilt_percent`.
- Both are documented in `parseSceneArgs`' Doxygen like `--glow-percent`.

## Acceptance criteria

1. `skiSurface` returns bit-identical results to before. The step-1 commit leaves `k_kernel_identity_hash` unchanged, and `skiSurfaceWithin` meets its Doxygen for terrain, structure and region surfaces.
2. `ski_preparing` is true exactly on the ticks its Doxygen names, for each suit. A skier falling with ski held toward a flat floor has it false above `k_ski_prepare_range`, true within it before touchdown, and false once `skiing` is set. It is false without ski held, and false when moving away from or parallel to the surface.
3. `ski_lock_assisting` is true exactly when the lock assist added speed. It is false with jets held during a lock and false at 0 energy.
4. Snapshot format is 61. Both fields round-trip through the snapshot. `k_kernel_identity_hash` is updated in exactly one commit that names the change.
5. `bodyMotionTarget`:
   - preparing: crouch drop and zero root pitch/roll even at high horizontal speed;
   - locked: the pelvis up equals `skiLockLeanUp(state, k_ski_lock_body_lean)` and `bodySoleFrame(...).up` equals `skiLockLeanUp(state, k_ski_lock_foot_lean)` (1e-9) for every view heading and pitch; `board_roll` is the latter's roll in the heading basis;
   - not locked: `foot_pitch == foot_roll == board_roll == 0`;
   - every other state: unchanged (existing tests green).
6. `bodySoleFrame`, `skiLockLeanUp` and the foot rule of `torsoSkeletonPose` meet their Doxygen for every suit. With zero foot angles every existing skeleton test passes unchanged.
7. The body-motion promises comment and `weapon_clearance_test.cc`'s attached test cover `structure_supported` only. Promises A–E for non-locked states stay pinned and green.
8. Every suit's skiing disc is a lens: top at the feet, thickness `k_ski_layer − k_ski_disc_surface_gap_mm`, bottom along `-up`. Outline radii are as before (omni 2r round, directional 3r × 1r along the steer axis). The old terrain-lift tests are removed.
9. Promise F holds: for every suit, under the lock target, the drawn sole point and the head bone origin stay within the capsule radius of the capsule axis, so there is no visible gap between the drawn body and the hit capsule.
10. `leanedSkiDish` and `skiDiscHalfAlpha` meet their Doxygen.
11. `thrusterDemand` meets its Doxygen. In 3D a locked, assisting suit draws lit pods along the board's down normal, down and away from the wall, i.e. orthogonal to its tilted disc, so the push is into the wall (art critic).
12. `Camera3D::roll` meets the `cameraBasis` contract. With roll 0 every existing camera test passes unchanged.
13. `firstPersonTiltRad` meets its Doxygen. Only the ego's own first-person view rolls; third person, chase, override, map-select and spectator follow never roll.
14. `first_person_tilt_percent`: graphics section, range [0, 100], default 33, round-trips through the config text, applies live, shown without "advanced".
15. Scene viewer: `attach:<ms>` holds `attach_held` and `--tilt-percent` parses as specified (scene_script tests).
16. Photographs (art critic), each at 1280×720 and 1920×1080, for light, medium and heavy:
    - the lens spanning the cushion on flat ground (side and top views);
    - the crouch taken before touchdown;
    - a wall lock in third person with the body leaning slightly into the wall, the feet rolled further onto the 45° board, lit pods exhausting away from the wall and down, the drawn body over its hit capsule, and no part of the body inside the wall;
    - a first-person lock at 33 % and at 0 %.
17. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `scripts/check_structural_deps.sh` are green after every step.

## Test contract

General rule:
- Do not pin `k_ski_prepare_range`, `k_ski_disc_surface_gap_mm`, `k_ski_dish_*` radii scales, `k_ski_dish_alpha`, the 33 default or the exact lean beyond its documented relations.
- Use the constants by name in relations ("thickness equals `k_ski_layer − k_ski_disc_surface_gap_mm`", "angle to world up equals `k_ski_lock_foot_lean`").
- Do not test internals (`lock_assist_applied`, file-local helpers), GPU draw calls, or `drawSkiDishProfile`.

- **`skiSurfaceWithin`** (`physics/ski_field_test.cc`):
  - Classes: flat terrain below the feet at distance d (`d < range`, `d == range`, `d > range`), a structure face beside the capsule, a region boundary, nothing in range.
  - Assertions: found iff `d <= range`; distance and normal are independent of range (two ranges both ≥ d); `skiSurface == skiSurfaceWithin(k_ski_range)` field for field on the existing fixtures.
  - `range <= 0` is a violated precondition, undefined: do not test.
- **`step()` flags** (`physics/ski_step_test.cc`, through `step`/`stepWorld`):
  - `ski_preparing`, for each suit:
    - falling toward a flat floor with ski held, from above `k_ski_prepare_range` down to touchdown: false while the capsule-to-floor distance exceeds the range, true between range and touchdown, false on and after the first `skiing` tick;
    - same drop without ski: never true;
    - rising (positive vertical velocity) within range with ski held: false;
    - horizontal flight at constant height within range (velocity parallel to the floor, `dot == 0`): false.
  - `ski_lock_assisting`: reuse the lock setup of `app/ski_lock_smoke_test.cc` / `ski_step_test.cc`:
    - true on held ticks of a lock with energy;
    - false while jets are held in the lock;
    - false with energy 0 (no regen while locked, so it stays 0);
    - false whenever `ski_locked` is false.
- **Serialization** (`sync/serialization_test.cc`): both fields round-trip true and false independently. `k_snapshot_format_version` is used by name, never as a literal.
- **`skiLockLeanUp`**:
  - not locked → empty;
  - locked with each horizontal axis normal and a 70°-steep normal, for `lean` = 0, `k_ski_lock_body_lean` and `k_ski_lock_foot_lean` → unit vector, angle to `(0,0,1)` equals `lean` (1e-9), horizontal part parallel to `-n_h` (for `lean > 0`);
  - locked with `ski_normal = (0,0,1)` → empty.
- **`bodySoleFrame`**:
  - zero motion → origin = feet, up = +z, axes = right foot axes of `torsoSkeletonPose`;
  - any root and foot angles → axes equal that foot frame (1e-12), origin = `P0 - T.up·shoulder_up` with `T.up` the pelvis up, `|origin - P0| == shoulder_up`;
  - foot angles change the axes only, never the origin;
  - drop, torso, head, stride and `board_roll` change nothing; translation moves the origin only.
- **`torsoSkeletonPose` foot rule**: foot angles turn only the two foot bones' axes (right-handed, orthonormal, both feet alike), never any origin and never any other bone. Zero foot angles reproduce today's pose exactly.
- **`bodyMotionTarget` / `approachBodyMotion`**:
  - Locked, 8 headings 45° apart × pitches −45/0/+45 × each suit:
    - the pelvis up equals `skiLockLeanUp(state, k_ski_lock_body_lean)` and `bodySoleFrame(state, aim.frame, target).up` equals `skiLockLeanUp(state, k_ski_lock_foot_lean)` (1e-9);
    - the board's angle to world up exceeds the pelvis's;
    - `board_roll == asin(dot(b, h.right))`;
    - drop = `crouchDrop`.
  - Preparing (airborne, 20 m/s sideways): `root_pitch == root_roll == 0`, drop = `crouchDrop`.
  - Airborne without preparing: as before (flight lean nonzero).
  - Not locked: `foot_pitch == foot_roll == board_roll == 0`.
  - `approachBodyMotion` blends `foot_pitch`, `foot_roll` and `board_roll` between current and target with the shared share.
- **Promise F** (`animation/weapon_clearance_test.cc` or a body-motion test): as stated in the API sketch, every suit, 8 yaws, pitches −45..+45 in 15° steps, the four horizontal axis normals.
- **Existing tests the coder edits to keep the tree green** (behavioural, not new contract):
  - `expectAttachedPromises` drops the `ski_locked` cases (P1);
  - `ski_dish_test.cc` loses the terrain-lift and `k_ski_dish_height_mm` / `k_ski_dish_ground_clearance_mm` assertions;
  - the kernel identity hash.
- **`skiDishPose`**, each suit:
  - top = feet (1e-9 mm);
  - `height_mm == k_ski_layer − k_ski_disc_surface_gap_mm` (as mm);
  - bottom = feet − up·height;
  - `up` = `ski_normal` when set, ground normal when near, +z otherwise (existing classes);
  - omni and directional radii relations as before;
  - on a sloped surface (ski_normal tilted) the bottom lies along `-ski_normal` from the feet.
  - The three-argument form has the same placement.
- **`leanedSkiDish`**:
  - identity lean returns the pose;
  - a 45° lean: top at `sole_mm`, `up` = lean up, `long_axis ⟂ up` and unit, radii and height kept;
  - `long_axis` parallel to the lean up → falls back to the +x/+y rule.
- **`skiDiscHalfAlpha`**: `(1−h)² == 1−a` over a grid in [0,1]; 0→0, 1→1; monotone; out-of-range input clamps.
- **`thrusterDemand`**:
  - jetting with thrust → `-normalized(thrust)`, lit;
  - jetting with tiny thrust → `(0,0,-1)`, lit;
  - assisting, not jetting → `-board_up`, lit (for a 45° board leaning into a face, the exhaust points downward and away from the face);
  - jetting and assisting → the jetting rule;
  - neither → not lit.
- **`cameraBasis`**:
  - roll 0 equals the roll-free basis exactly;
  - roll r: forward unchanged, right and up rotated per the formula, orthonormal, right-handed;
  - `screenRay` at the viewport centre is independent of roll;
  - a point on the roll-free right axis projects above the centre at roll +π/2 (follows from the basis).
- **`firstPersonTiltRad`**: 0 %, 33 %, 100 %, −5 % (clamps to 0), 150 % (clamps to 100), negative roll keeps its sign.
- **Config** (`config/game_config_test.cc`, `app/config_menu_test.cc`): the key parses within range, rejects out-of-range per the existing `IntField` behaviour, round-trips, is graphics, live and not advanced.
- **Scene script** (`tools/scene_viewer/scene_script_test.cc`): `attach:500@100` parses to `k_attach` with duration and start; `--tilt-percent 0|100` is accepted; `--tilt-percent 101|x` is rejected with the documented message.
- **Smoke** (new `src/unbound/app/ski_board_smoke_test.cc`, through `stepWorld` and the pure render/animation functions the app uses), on the lock fixture of `ski_lock_smoke_test.cc`:
  1. A light falling with ski held onto the floor: `ski_preparing` turns on before `skiing`, and `bodyMotionTarget` gives the crouch drop on those ticks.
  2. Once skiing, `skiDishPose` puts the lens top at the feet.
  3. Then the side-key lock on the ramp face: once `ski_locked`, `ski_lock_assisting` is set on a held tick. `bodySoleFrame(target).up` makes `k_ski_lock_foot_lean` with world up and leans into the face, and the sole lies within the capsule radius of the axis. `leanedSkiDish(skiDishPose(...), lean)` has that up and its top on the sole. `thrusterDemand(...).exhaust == -up`, with its horizontal part pointing away from the face. `firstPersonTiltRad(target.board_roll, 33)` equals a third of `board_roll` (by relation).

## Playtest steps

Settings: `./play`, map with a vertical wall (any map with a structure wall or a trough), each suit in turn, `graphics` `body_motion = on`, `first_person_tilt_percent = 33`.

1. **Lens on flat ground.** Ski (hold ski) across flat ground in third person, then look at the board from the side and from above.
   - Correct: a thin translucent lens between the soles and the ground, round when no key is held and a long board along the heading with a direction key held. The soles are visible on top of it.
   - Wrong: the soles are hidden in a bowl ("ankle-deep"), the lens floats a hand above the ground, or it is opaque.
   - Over-corrected: the lens is so thin it disappears edge-on.
2. **Landing preparation.** Jump or jet up about 5 m, hold ski while falling.
   - Correct: the body drops into its crouch and straightens out of the flight lean just before touchdown (about 1 m), so it lands already crouched.
   - Wrong: the crouch only after landing, or crouching while still high above the ground or while rising.
3. **Wall lock lean, third person.** Ski at a steep wall, attach (side key toward the wall), run along it.
   - Correct: the body leans slightly (10°) into the wall and stays over its hit capsule. The feet roll much further onto a board tilted 45° toward the wall, long along the wall. The pack and shin jets fire down and away from the wall (orthogonal to the board), visibly pressing the suit up and into the wall while holding height. They go out when you jet manually (the normal jet flames take over) or when energy runs out.
   - Wrong: an upright body, a board flat against the wall, no jets, jets pointing into the wall, or any part of the suit inside the wall.
   - Also wrong: the drawn legs or board visibly beside the hit capsule. Check by shooting the legs from another client: hits must land where the legs are drawn.
   - Judge: do the rolled ankles under a nearly upright body read as carving, or as broken ankles? Is the snap of the board back to the wall cushion when the lock ends acceptable?
4. **Hands while locked (P1).** Same as 3 with the pistol, then the chaingun.
   - Expected and accepted: the hands may leave the grip or the gun may touch the body while locked.
   - Report it if it looks broken rather than strained.
5. **First-person tilt.** First person, lock on a wall looking along it.
   - Correct at 33 %: the horizon rolls about 15° toward the wall, smoothly over about a third of a second, and back when the lock ends.
   - Turn to look at the wall: the roll fades to 0.
   - Set `first_person_tilt_percent = 0` live in the settings: no roll. At 100: a 45° roll (the board's).
   - Strafing in the air never rolls the view.
   - Wrong: roll in third person, roll while flying, a jump in roll, or the crosshair leaving the centre.
6. **Remote view.** Host plus a joined client: on the other screen, a remote skier's landing crouch, lock lean and steadying jets show the same as on the owner's screen.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own. Steps 4 and 6 can run in either order after 3. Step 7 is independent of 4–6.

1. **physics: `skiSurfaceWithin`.** Add it to `ski_field.hpp`/`.cpp`, make `skiSurface` delegate, add `k_ski_prepare_range` to `constants.hpp`. Kernel hash unchanged (proves criterion 1).
2. **physics + sync: the two flags.** Add the `AgentBody` fields, the `step()` assignments and Doxygen (`physics_world.hpp`), the body codec, `k_snapshot_format_version = 61`, and the kernel hash in this commit, named in the message. Keep `scripts/check_structural_deps.sh` green.
3. **animation: lean, preparation, sole frame.**
   - Add `BodyMotion::foot_pitch`, `foot_roll`, `board_roll` (last members) and their blend in `approachBodyMotion`, the foot rule in `torsoSkeletonPose`, `bodySoleFrame`, `k_ski_lock_body_lean`, `k_ski_lock_foot_lean`, `skiLockLeanUp`, and the `bodyMotionTarget` rules.
   - Update the promises comment (B/D lock exemption, D22 reworded, promise F).
   - Edit `weapon_clearance_test.cc`'s attached test to `structure_supported` only.
4. **render: the lens.**
   - `ski_dish_tuning.hpp` (delete two constants, add the gap); `ski_dish.hpp`/`.cpp` placement, no lift, `SkiDiscLean`, `leanedSkiDish`, `skiDiscHalfAlpha`. Remove the stale lift tests in `ski_dish_test.cc`.
   - `entity_effects` `addSkiDish` gets two halves and the `lean` parameter. The 3D call sites pass the lean from `bodySoleFrame` (landed in step 3).
   - Update the 2D `drawSkiDishProfile` lens and the `entity_renderer.hpp` dish Doxygen.
5. **render: steadying jets.** Add `ThrusterDemand`/`thrusterDemand` and use it in `addThrusters`.
6. **camera tilt.** `Camera3D::roll` and `cameraBasis`; `firstPersonTiltRad`; `updateFirstPersonCamera` resets roll; `drawFrame` applies the tilt after `resolveBodyMotions`. Config key, `fieldAppliesLive`, `FrameScene` field, `main.cpp` copy.
7. **scene viewer.** `attach:<ms>`, `--tilt-percent`, and two scripts under `tools/scene_viewer/scenes/`, run for `light`, `medium`, `heavy` at `1280x720` and `1920x1080`:
   - `ski_board_a_landing.sh`: drop map, `--spawn air`, ski held from the start, side and top cameras, shots while falling through ~2 m, ~1 m and ~0.5 m above the floor, at touchdown, gliding omni, then gliding with `move:f`.
   - `ski_board_b_wall_lock.sh`: `--box` beside the spawn as the wall, ski + attach + `move:f` along its face (see `app/ski_lock_smoke_test.cc` for inputs that reach a lock). Third-person behind and side shots of the settled lean and lit pods; first-person shots at `--tilt-percent 33` and `0`.
   - Each header states correct and wrong like the existing scenes, plus "shift times if the lock or landing is not reached".

Parallel with other plans: steps 1–2 touch `physics_world.cpp`, `state.hpp` and the snapshot format, so they cannot run beside another plan that edits those or bumps the format. Steps 4–7 touch render, animation, config and scene viewer files only.

## Out of scope / follow-ups

- Rename `SkiDish*` → `SkiDisc*` (pure churn, separate housekeeping).
- Spectator first-person follow tilt (`CameraPose` has no roll).
- A disc that already shows during landing preparation.
- Blend the disc between leaned and cushion pose at lock end; move the first-person eye with the leaned head.
- `addThrusters` takes its heading from `view_yaw` while the body uses the aim's heading (ISSUES body-motion (f), pre-existing).
- HUD artificial horizon (hud.csv row 13; ISSUES "HUD layout follow-ups").

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (render stays off `physics:sim`; the lookahead runs in `step()`).
- [x] Simulation invariants in GUIDELINES.md hold: `step()` stays pure; the two new fields are booleans derived from existing fixed-point state; no wall-clock.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
