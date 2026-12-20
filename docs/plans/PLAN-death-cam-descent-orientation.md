# PLAN-death-cam-descent-orientation: DR-4b, the descent looks at the held body's view target

Status: ready
Branch: feature/death-respawn
Pair: normal
Backlog source: ISSUE 26-12-20-13 on `feature/death-respawn` (`docs/issues/low-26-12-20-13-death-cam-descent-orientation.md`, decided by the developer, commit `7e02e0881`), quoted:

> Developer's decision: during the descent the orientation slerps toward the target orientation (yaw and pitch together, one rotation, not two independent blends). Where that alone turns level too early, the camera looks at the held body's view target (the point the own view looks at, ahead of the held body) and turns onto the own view's orientation by the arrival.

Runway `PLAN-RUNWAY-death-respawn.md` on the branch, piece DR-4b, which runs before DR-5.
Concept sources: none (the runway's D5 death-cam timeline; this changes only the descent's orientation)
Owner of the plan: planner + developer. Coder, tester, reviewer and art critic read it; the orchestrator trims it as sections land.

## For the orchestrator: this plan was written on `main`

On the developer's instruction, this file was written in `main`'s checkout. Every code fact was read from `feature/death-respawn` at `7e02e0881` with `git show`.
- Copy it into `/ai/unbound/.claude/worktrees/death-respawn/docs/plans/` and commit it on the branch.
- Delete the untracked copy in `main`'s checkout.
- Spawn the coder, tester, reviewer and art critic in that worktree, never on `main`.
- Add DR-4b to the runway's pieces table, before DR-5.
- DR-5 (`PLAN-death-respawn-cleanup.md`) depends on this piece: both touch `ui/death_zoom.hpp`, and this one makes `descendDeathCamPose` public.

## Goal

During the death cam's descent the camera turns as one rotation from where it looked toward the point the held body's own view looks at. From halfway through the descent it keeps that point dead centre, so the held body's view target stays in frame. It arrives exactly on the own view, with no turn at the arrival. The descent's path, its timing and every other phase are unchanged.

## Scope

- In:
  - `src/unbound/ui/death_zoom.hpp`: `descendDeathCamPose` becomes public, with a new orientation rule, a new constant and the `deathCamPose` doc;
  - `src/unbound/ui/death_zoom_test.cc`: its existing `DescendDeathCamPoseTest` call sites move from `ui::detail::` to `ui::` (coder; the tester owns the new cases);
  - removing the `\todo ISSUE 26-12-20-13` link (the orchestrator deletes the issue file).
- Out:
  - the rise (ISSUE 26-12-20-12, still the developer's);
  - the position path;
  - the timeline (D5);
  - the 2D backend.

## Current state (branch `7e02e0881`)

- `ui::deathCamPose(start, top, ego, elapsed_ns, remaining_ns)` (`death_zoom.hpp:108-150`). In the descent branch, with `src = deathCamRisePose(start, top, d0)`, `x = (e − d0)/(d1 − d0)` and `s = smoothstep(x)`, it returns `detail::descendDeathCamPose(src, *ego, top, s)`.
- `detail::descendDeathCamPose` (`:71-89`):
  - Yaw and pitch come from `blendDeathCamPose`: pitch linear in `s`, yaw along the short arc. These are two independent blends, so the camera levels out along the high arc (the issue: 60–70 % sky, neither site nor body in view until the last 200 ms of a 3 s hold).
  - Position is the quadratic Bezier `(1−s)² src + 2s(1−s) c + s² ego`, `c` above the horizontal midpoint at `max((src.z + ego.z)/2, (top.z + ego.z)/2)`.
- `CameraPose` (`render/camera_pose.hpp`): yaw 0 looks along +x, positive yaw toward +y, positive pitch looks up. So the view direction is `f(y, p) = (cos p · cos y, cos p · sin y, sin p)`. `k_camera_pitch_limit_rad` (same header) is the free-camera pitch bound (about 89°).
- `scene_viewer --death-cam <elapsed_ms>,<hold_ms> --death-point x,y,z [--death-yaw r]` renders the game's death cam (`tools/scene_viewer/scene_script.hpp:780-795`). It needs `--camera first` or `third`.
- `ui/death_zoom_test.cc:347-380`: three `DescendDeathCamPoseTest` cases call `ui::detail::descendDeathCamPose`.
- Dependents: `//src/unbound/ui:death_zoom` 22 (runway, at `50a713fc4`).

## Design

### The rule

`descendDeathCamPose(src, ego, top, s)`. The position is unchanged; the orientation is new:
- `s <= 0` returns `src` exactly, and `s >= 1` returns `ego` exactly (every field).
- Otherwise:
  - The view target is `T = ego.position_mm + f(ego.yaw_rad, ego.pitch_rad) × k_death_cam_view_target_mm`.
  - `P` is this pose's position, and `l = (T − P)/|T − P|`. When `|T − P| < 1 mm`, `l = f(ego)`.
  - With `a = f(src)` and `w = smoothstep(min(2s, 1))`, the view direction is `v = slerp(a, l, w)`: the unit vectors' spherical interpolation, along the great circle, angle `θ = acos(clamp(a·l, −1, 1))`, `v = (sin((1−w)θ)/sin θ) a + (sin(wθ)/sin θ) l`.
    - With `θ < 1e-9`: `v = l`.
    - With `θ > π − 1e-6` (opposite directions): `v = a` for `w < 0.5`, else `l`.
  - yaw = `atan2(v.y, v.x)`; pitch = `asin(clamp(v.z, −1, 1))`, clamped to ±`k_camera_pitch_limit_rad`.

What follows:
- The turn toward the target is one rotation, finished by mid-descent (`s = 0.5`).
- From there the camera keeps `T` dead centre, and `T` sits on the own view's line.
- As `P` reaches `ego.position_mm`, `l` tends to `f(ego)`, so the arrival needs no turn.
- At `s = 1` the result is `ego` exactly.

New constant in `death_zoom.hpp`:
```cpp
/// \brief How far ahead of the held body the descent's view target lies, along the player's own
///   view direction.
inline constexpr double k_death_cam_view_target_mm = 10'000.0;
```

### Public API sketch (`src/unbound/ui/death_zoom.hpp`)

`descendDeathCamPose` moves out of `namespace detail` into `unbound::ui`. `shortArcYaw`, `blendDeathCamPose` and `deathCamSmoothstep` stay in `detail`.

```cpp
/// \brief The descent's pose `s` of the way from `src` to `ego` under the top view `top`.
/// \detail Position: the quadratic Bezier (1-s)^2 src + 2s(1-s) c + s^2 ego, c above the
///   horizontal midpoint of src and ego at height max((src.z + ego.z) / 2, (top.z + ego.z) / 2)
///   (from the top view the straight line; from lower down an arc that comes down onto `ego`).
///   Orientation: one rotation toward the held body's view target T = ego.position_mm +
///   f(ego) * k_death_cam_view_target_mm, f(y, p) = (cos p cos y, cos p sin y, sin p): the view
///   direction is the spherical interpolation of f(src) toward l = the unit vector from this
///   pose's position to T (f(ego) when nearer than 1 mm) by w = smoothstep(min(2s, 1)); for
///   opposite directions (angle above pi - 1e-6) it is f(src) for w < 0.5, else l. Yaw =
///   atan2(v.y, v.x), pitch = asin(v.z) clamped to +-k_camera_pitch_limit_rad. So for s >= 0.5
///   the camera looks straight at T. s <= 0 gives `src` and s >= 1 gives `ego`, exactly. Pure.
/// \pre src, ego and top finite; ego.pitch_rad within +-k_camera_pitch_limit_rad.
[[nodiscard]] CameraPose descendDeathCamPose(CameraPose const& src, CameraPose const& ego,
                                             CameraPose const& top, double s);
```

`deathCamPose`'s `\detail`: the descent branch's sentence "pitch src.pitch + … yaw … wrapped into (-pi, pi], and position the quadratic Bezier …" becomes "descendDeathCamPose(src, ego, top, s)". The rest is unchanged. Remove `\todo ISSUE 26-12-20-13`.

The function may stay `inline` in the header or move to a `.cpp` (the target already has `srcs`). The coder keeps whichever the target uses today.

### Blast radius

- `//src/unbound/ui:death_zoom`: 22 dependents.
- Files: `death_zoom.hpp`, `death_zoom_test.cc` (call sites only).
- About 20–35 coder turns.

### Derived data

None: no kernel, wire or snapshot change, and the camera is client-only.

## Acceptance criteria

- `ui::descendDeathCamPose` is public, and no test names `ui::detail::descendDeathCamPose`.
- Tests in `death_zoom_test.cc`, per the test contract:
  - for `s` in [0.5, 1), the view direction points at `T` within 1e-9 rad;
  - `s = 0` gives `src`, and `s = 1` gives `ego`, exactly;
  - the position equals the Bezier for every `s`.
- `deathCamPose` at `remaining_ns = k_death_cam_ego_ns + 1 ns` is within 1e-3 rad of `ego`'s yaw and pitch: no turn at the arrival.
- Art critic, from the shot list below:
  - the held body's view target (the terrain ahead of the held body) is in frame in every shot from the mid-descent one on;
  - no shot is more than half sky;
  - the last shot before the own view shows the same orientation as the own view.

## Test contract (`descendDeathCamPose`, `deathCamPose`)

- Input classes for `descendDeathCamPose`:
  - `src` above and behind `ego` (a short hold's rise pose);
  - `src` = the top view (pitch near −89°);
  - `src` looking opposite to `l` (θ near π), where the result is `f(src)` below w = 0.5 and `l` from there;
  - `ego` looking up 30° and down 30°;
  - `s` values 0, 0.25, 0.5, 0.75, 1, −0.1, 1.1 (the out-of-range two give `src` / `ego`).
- Relations:
  - view direction at `s ≥ 0.5` is parallel to `T − P`;
  - yaw and pitch are continuous in `s`, except for the opposite-direction class, which switches at w = 0.5 by design: a step of 1e-4 changes neither by more than 0.01 rad, with yaw compared on the short arc. For the top-view `src` (pitch near −89°), compare the view direction vectors instead of the yaw;
  - the pitch stays within ±`k_camera_pitch_limit_rad`.
- `deathCamPose`: the descent branch equals `descendDeathCamPose(src, ego, top, s)` with the documented `s`. The rise, top-hold and nullopt branches are unchanged; the existing cases pass as they are.
- Precondition: non-finite inputs are undefined, not tested.
- Smoke: none beyond the existing shell tests.
- Do not test `k_death_cam_view_target_mm`'s value or the pixels.

## Art-critic shot list (the issue's shots)

On `dangerous_crossing_ta`, `--camera first`, the ego at its default spawn (the held body).
- Short hold, death point at least 150 m from the ego: `scene_viewer --map dangerous_crossing_ta --camera first --death-cam <e>,3000 --death-point <far point> --death-yaw <yaw>` for e = 1000, 1500, 1800, 1950 (the descent, then just before the own view), plus e = 2100 (the own view).
- Top-view descent: `--death-cam <e>,8000` with the same point, for e = 5100, 6000, 6800, 6950 and 7100.

The coder picks the far point (a ground point on the opposite side of the map from the ego's spawn) and its yaw, and writes them into the commit message and the hand-off. The same arguments with `--camera third` take one shot at e = 1800 and 2100 (3000 hold), to show the arrival behind the body.

## Playtest steps

None new. The branch's held P-FUNNEL-41 already says "glides down into first person … with no jump or turn at the arrival" and "a short hop through the sky … coming down from above". This plan keeps that wording true.

## Sequencing

1. The constant, the new `descendDeathCamPose` in `unbound::ui` with its doc, the `deathCamPose` doc, the test call sites, and the issue link removed. Commit "Death cam: the descent turns once toward the held body's view target".
2. Render the shot list with `scene_viewer` (the coder; outputs under `generated/sv/death-cam-descent/`), for the art critic.

## Open questions

None.

## Out of scope / follow-ups

- The rise's framing (ISSUE 26-12-20-12, the developer's decision).
- A view-target distance tuned per suit or view mode.
