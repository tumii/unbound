# PLAN-steady-aim-frame: no flips when looking straight down, no viewmodel wobble when looking down on the move

Status: ready
High pair: no
Backlog source: docs/backlog/side-fixes.md:
> * looking straight down glitches (directions seem unclear)
> * looking slightly down while moving uphill also gives stutter of viewmodel -> maybe add some slerp to smoothen things out?

Concept sources: none (presentation and aim model).
Owner of the plan: planner + developer.

Scheduling: after PLAN-dev-time-scale (both edit `buildFrameScene`'s agent interpolation); in parallel with PLAN-suit-pack-and-arms; before PLAN-weapon-models (which re-derives insets under the firing pose this plan changes).

## Goal

Both symptoms have one cause, so they get one fix instead of a slerp that would hide it. Every pose, and the sim's firing point, builds the suit's heading from the aim frame `normalize(aim target - eye)`.
- **Looking straight down:** the aim point sits almost under the eye. The frame's horizontal part is tiny, and its direction depends on where the aim point is relative to the eye rather than on where the player looks. As the player moves, the body, arms and weapons swing to face that noise, up to a full turn.
- **Looking slightly down on the move:** the renderer blends the body position between ticks, while the aim point stays at the tick's value. The drawn frame therefore swings back and forth within each tick. A near aim point (looking down at a slope ahead) makes the angle large, which is the stutter.

After this plan (developer 2026-09-29: "the guns shall always follow the aim; first and third person the same"):
- Below 75° of elevation the frame is exactly today's (eye to aim point), so mount and gun follow the aim.
- Between 75° and 85° its heading blends smoothly to the view yaw, and its elevation is capped at 89°.
- The drawn aim point moves with the drawn body within a tick.

Poses remain functions of state alone, so every view (first person, third person, other players) draws the same pose.

## Scope

- In:
  1. `weaponAim` keeps `frame = normalize(target - eye)` below 75° of elevation; from 75° to 85° its horizontal heading blends (smoothstep) from the target's azimuth to the view yaw, fully the view yaw from 85°; elevation capped at ±89°. The sim reads the same function (firing point), so steep aims are a small deliberate sim change; every aim below 75° is bit-identical to today.
  2. `buildFrameScene` shifts each agent's `look.aim_target` by the same offset its position blend applies.
- Out: the camera (first person is already clamped to ±89°, `render::k_first_pitch_limit`); third-person camera limits; round directions (`roundDirection` still aims at the target); any slerp or other stateful render smoothing.

## Current state

- `src/unbound/physics/weapon_pose.hpp` `weaponAim(state, target, view_dir)`: `frame = normalize(target - eyePoint(state))` when farther than `k_degenerate_aim_from_spawn_mm`, else `view_dir`. `weaponAimOf` feeds it `effectiveAimTarget` and `aimDirFromViewAngles`. `detail::headingBasis(aim_dir)` takes the horizontal part of the frame, falling back to world `+x` when it is below 1e-6 in length.
- Every pose (`pose/*`) and `firingPoint`/`firingWeaponPose` take the heading from `aim.frame`.
- `src/unbound/app/frame_scene.cpp` `interpolate_agent` lerps `body.position` only; `look.aim_target` stays the tick's.
- `render/view_tuning.hpp` `k_first_pitch_limit = 1.5533` rad (~89°).

## Design

- `weaponAim(state, target, view_dir)`, with `d = target - eyePoint(state)`:
  - When `|d| <= k_degenerate_aim_from_spawn_mm`: `frame = view_dir` exactly (today's rule).
  - Otherwise, with `e = atan2(d.z, |d.xy|)`:
    - `|e| <= k_aim_frame_blend_start` (75°): `frame = normalize(d)` exactly, today's value bit for bit.
    - Else: `a_t` = the azimuth of `d.xy` (the view yaw when `|d.xy| < 1e-9 mm`), `a_v = yawFromQuantum(state.look.view_yaw)`, `w = smoothstep((|e| - 75°) / (85° - 75°))` clamped to [0, 1] (`smoothstep(x) = 3x² - 2x³`); azimuth `a = a_t + w * wrap(a_v - a_t)` (the shorter arc, `wrap` into (-π, π]); `frame = aimDirFromYawPitch(a, clamp(e, -89°, +89°))`.
  - `target` is stored unchanged.
- Constants in `physics/sim_constants.hpp`: `k_aim_frame_blend_start = 75°`, `k_aim_frame_blend_end = 85°` (engineering: the heading noise matters only near vertical; the band keeps the transition smooth), `k_aim_frame_max_elevation = 89°` (the first-person pitch limit; a static_assert in `render` pins `k_first_pitch_limit` to it).
- Consequences for the Doxygen:
  - The gun always points at the target (`roundDirection`, unchanged) and, below 75°, the mount follows the target direction exactly as today in every view.
  - Only in the steep band does the heading lean toward the view yaw. At and beyond 85° it is the view yaw, so `headingBasis(frame)` never takes its fallback and never flips.
  - First person (target on the view ray): the target azimuth already equals the view yaw, so the blend changes nothing but the elevation cap.
- `interpolate_agent` (frame_scene.cpp): after `position = lerpPoint(prev_position, position, frac)`, add the same offset (`blended - position_at_tick`) to `look.aim_target` when it is set. So the drawn eye-to-target geometry is rigid within a tick.
- Kernel hash: re-pin ("aim frame from view yaw, elevation clamped").

### Public API sketch

```cpp
/// \brief The aim-frame elevations (radians): below `k_aim_frame_blend_start` (75°) the frame is
///   the target direction; up to `k_aim_frame_blend_end` (85°) its heading blends to the view
///   yaw; its elevation never exceeds `k_aim_frame_max_elevation` (89°, the first-person limit).
inline constexpr double k_aim_frame_blend_start = 75.0 * std::numbers::pi / 180.0;
inline constexpr double k_aim_frame_blend_end = 85.0 * std::numbers::pi / 180.0;
inline constexpr double k_aim_frame_max_elevation = 89.0 * std::numbers::pi / 180.0;

/// \brief (changed) The aim of `state` toward `target` with view direction `view_dir`.
/// \pre `view_dir` is a unit vector.
/// \detail `target` is stored as given. With `d = target - eyePoint(state)`: `|d|` at most
///   `k_degenerate_aim_from_spawn_mm` -> `frame = view_dir`; elevation `e` of `d` within
///   `k_aim_frame_blend_start` -> `frame = normalize(d)` (bit-identical to the previous rule);
///   steeper -> azimuth blended from `d`'s to the view yaw by `smoothstep` over [75°, 85°] along
///   the shorter arc, elevation clamped to ±89°, `frame = aimDirFromYawPitch(azimuth, elevation)`.
///   Always unit; continuous in `target` (no jump at 75° or 85°); translating body and target
///   together leaves it unchanged; the heading never degenerates.
[[nodiscard]] inline WeaponAim weaponAim(PlayerState const& state, Vec3<Length> const& target,
                                         Vec3<double> const& view_dir);
```

`FrameSceneInput`/`buildFrameScene` Doxygen: "the blend moves `look.aim_target` by the same offset as the position".

## Acceptance criteria

1. For every view yaw and a target straight below the eye (and 1 mm beside it in any direction), `headingBasis(weaponAim(...).frame).horizontal` equals the yaw's direction (1e-9).
2. For every target whose elevation from the eye is within ±75°, `frame` equals `normalize(target - eye)` bit for bit (third person included: the mount follows the aim).
2a. In first person (target on the view ray), `frame` equals `aimDirFromViewAngles` within 1e-9 for pitches in [-89°, 89°].
2b. `frame` is continuous across 75° and 85° (sweeping the target's elevation in 0.01° steps changes it by less than 0.05° per step).
3. Moving the eye within a tick by the blend does not change the drawn frame (buildFrameScene test).
4. Existing pose and weapon-pose sweeps (pitches -45..+45°, target on the view ray) pass unchanged.
5. `bazel test //...` green; kernel hash unchanged unless the identity scenario aims steeper than 75° (then re-pinned once, named).

Follow-up if the playtest still shows viewmodel stutter: a small presentation-only slerp of the drawn aim frame per agent (render-side memory in both backends). It is not in this plan, because it makes the drawn gun lag the barrel the rounds leave from.

## Test contract

`weaponAim`: classes:
- target far on the view ray: frame = view direction;
- target off the view ray at a moderate elevation (third-person parallax): frame = the target direction, not the yaw;
- target in the blend band (80°, with its azimuth 30° off the yaw): azimuth halfway by smoothstep;
- target straight below or above: heading = yaw, elevation ±89°;
- degenerate near target: `view_dir`.

Also: continuity across both band edges, translation invariance, `target` stored unchanged. `roundDirection` unchanged: rounds still pass through the target.

`buildFrameScene`: an agent with `aim_target` set and `prev_position != position`; for `agent_frac` 0, 0.5 and 1 the output's `aim_target - position` equals the input's; an agent without `aim_target` stays without one.

Smoke: `scene_trace` or a physics test walking an agent uphill with view pitch -30° and a terrain aim point for 100 ticks: the heading of `weaponAimOf` never differs from the view yaw.

Do not test: pixel stability of the viewmodel.

## Playtest steps

`./play`, local, 3D, first person, then third person port 1.
1. Look straight down and walk in circles. Correct: arms and weapon stay put relative to the view; the body does not turn around. Wrong: the gun or body swings or flips.
2. Walk and ski uphill on a slope, looking slightly down. Correct: the weapon sits still in view. Wrong: it shivers.
3. Fire at a wall at 10 m, level and 45° down: rounds hit the crosshair as before.

## Sequencing

1. The three constants, `weaponAim` + tests; re-pin the kernel hash only if it changes (it can only through aims steeper than 75°), naming the reason.
2. The aim-target shift in `buildFrameScene` + tests.

## Open questions

None.

## Ready checklist (planner)

- [x] `\brief`/`\pre` present.
- [x] Every number has a source (the first-person pitch limit).
- [x] No new edge.
- [x] Deliberate sim change named; `stepWorld` pure.
- [x] Criteria and tests cover every "In" line.
- [x] Open questions empty.
