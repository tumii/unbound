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

During the death cam's descent the camera turns toward a view target ahead of the held body, along the own view, with yaw and pitch blended separately so a steep look down never spins the picture. The target stays on the terrain near the spawn. From mid-descent the camera looks straight at it, then blends onto the own view, which it reaches well before the arrival. The descent's path, its timing and every other phase are unchanged.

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
- Otherwise, with `P` this pose's position and `f(y, p) = (cos p cos y, cos p sin y, sin p)`:
  - The view target is `T = ego.position_mm + f(ego) × D`, `D = min(k_death_cam_view_target_mm + k_death_cam_view_target_per_height × max(0, P.z − ego.z), k_death_cam_view_target_max_mm)` (10 m + 1.5 × height, at most 250 m): far ahead while the camera is high, sliding toward the body as it comes down, and never far enough to leave the map near the spawn.
  - The look at `T` has yaw `ly = atan2` and pitch `lp = asin` of the unit vector from `P` to `T`; when `|T − P| < 1 mm`, ego's yaw and pitch.
  - `w1 = smoothstep(min(2s, 1))`, `w2 = smoothstep((s − k_death_cam_ego_blend_from) / (k_death_cam_ego_blend_to − k_death_cam_ego_blend_from))` (0.6 and 0.95).
  - yaw = `arc(arc(src.yaw, ly, w1), ego.yaw, w2)`, `arc` the short-arc blend (`detail::shortArcYaw`); pitch = `(src.pitch + (lp − src.pitch) w1)(1 − w2) + ego.pitch w2`, clamped to ±`k_camera_pitch_limit_rad`.

What follows:
- Yaw and pitch blend separately, so the turn never swings through straight down (a spherical interpolation did, and spun the picture by up to 16° per frame).
- The turn toward the target is finished by mid-descent (`s = 0.5`); the camera looks straight at `T` for `s` in [0.5, 0.6].
- From `s = 0.95` (x about 0.86) the orientation is the own view's (yaw up to a multiple of 2π), so the arrival needs no turn.
- A model of the critic's cases (3 s hold from a rise pose, 8 s hold from the top view, death behind and to the side of the spawn) gives at most 4.4° of view-axis change and 3.8° of image rotation per 60 Hz frame anywhere in the descent.

New constants in `death_zoom.hpp`: `k_death_cam_view_target_mm` (10 m), `k_death_cam_view_target_per_height` (1.5), `k_death_cam_view_target_max_mm` (250 m), `k_death_cam_ego_blend_from` (0.6), `k_death_cam_ego_blend_to` (0.95).

### Public API (`src/unbound/ui/death_zoom.hpp`)

`descendDeathCamPose` moves out of `namespace detail` into `unbound::ui`; its Doxygen states the rule above. `shortArcYaw`, `blendDeathCamPose` and `deathCamSmoothstep` stay in `detail`. `deathCamPose`'s descent sentence reads "descendDeathCamPose(src, ego, top, s)". `\todo ISSUE 26-12-20-13` is removed.


### Blast radius

- `//src/unbound/ui:death_zoom`: 22 dependents.
- Files: `death_zoom.hpp`, `death_zoom_test.cc` (call sites only).
- About 20–35 coder turns.

### Derived data

None: no kernel, wire or snapshot change, and the camera is client-only.

## Acceptance criteria

- `ui::descendDeathCamPose` is public, and no test names `ui::detail::descendDeathCamPose`.
- Tests in `death_zoom_test.cc`, per the test contract:
  - for `s` in [0.5, 0.6], the view direction points at the documented `T`;
  - for `s` in [0.95, 1], the orientation is the own view's;
  - `s = 0` gives `src`, and `s = 1` gives `ego`, exactly;
  - the position equals the Bezier for every `s`.
- `deathCamPose` at `remaining_ns = k_death_cam_ego_ns + 1 ns` is within 1e-3 rad of `ego`'s yaw and pitch: no turn at the arrival.
- Art critic, from the shot list below:
  - the held body's view target (the terrain ahead of the held body) is in frame in every shot from the mid-descent one on;
  - no shot is more than half sky;
  - no image rotation faster than a few degrees per 60 Hz frame;
  - the last shots before the own view show the own view's orientation.

## Test contract (`descendDeathCamPose`, `deathCamPose`)

- Input classes for `descendDeathCamPose`:
  - `src` above and behind `ego` (a short hold's rise pose);
  - `src` = the top view (pitch near −89°);
  - `src` looking opposite to the target (yaw turns along the short arc, no switch);
  - `ego` looking up 30° and down 30°;
  - `s` values 0, 0.25, 0.5, 0.6, 0.75, 0.95, 1, −0.1, 1.1 (the out-of-range two give `src` / `ego`).
- Relations:
  - view direction at `s` in [0.5, 0.6] is parallel to `T − P`;
  - yaw and pitch are continuous in `s`: a step of 1e-4 changes neither by more than 0.01 rad, with yaw compared on the short arc;
  - the pitch stays within ±`k_camera_pitch_limit_rad`.
- `deathCamPose`: the descent branch equals `descendDeathCamPose(src, ego, top, s)` with the documented `s`. The rise, top-hold and nullopt branches are unchanged.
- Precondition: non-finite inputs are undefined, not tested.
- Smoke: none beyond the existing shell tests.
- Do not test the constants' values or the pixels.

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
