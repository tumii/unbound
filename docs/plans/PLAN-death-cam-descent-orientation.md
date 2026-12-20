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

During the death cam's descent the camera turns toward a view target ahead of the held body, along the own view, with yaw and pitch blended separately; the target is pushed along the own heading so it always stays ahead of the camera, and stays on the terrain near the spawn. From mid-descent the camera looks straight at it, then blends onto the own view, which it reaches well before the arrival. The descent's path, its timing and every other phase are unchanged.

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
- Otherwise, with `P` this pose's position, `E = ego.position_mm`, `f(y, p) = (cos p cos y, cos p sin y, sin p)`, the own heading `h = (cos ego.yaw, sin ego.yaw, 0)`, `h⊥ = (−sin ego.yaw, cos ego.yaw, 0)` and `along(v) = v·h`:
  - `D = min(k_death_cam_view_target_mm + k_death_cam_view_target_per_height × max(0, P.z − E.z), k_death_cam_view_target_max_mm)` (10 m + 1.5 × height, at most 250 m) and `T0 = E + f(ego) × D`: far ahead while the camera is high, sliding toward the body as it comes down, and never far enough to leave the map near the spawn.
  - The view target `T = T0 + h × max(0, along(P − E) + k_death_cam_view_target_mm − along(T0 − E))`: pushed along the own heading so it stays at least 10 m ahead of the camera. So `along(T − P) >= 10 m` always, and the camera never passes over `T`.
  - The look at `T`: the yaw offset `δ(P) = atan2((T − P)·h⊥, (T − P)·h)`, in (−π/2, π/2), and the pitch `lp = asin((T − P).z / |T − P|)`.
  - `δ0 = δ` at `P = src.position_mm` (with `D` from `src.z`), and `σ = δ0 + wrap(src.yaw − ego.yaw − δ0)`, `wrap` into (−π, π]. `σ` is chosen once for the descent, so no wrap depends on `s`.
  - `w1 = smoothstep(min(2s, 1))`, `w2 = smoothstep((s − k_death_cam_ego_blend_from) / (k_death_cam_ego_blend_to − k_death_cam_ego_blend_from))` (0.6 and 0.95).
  - yaw = `ego.yaw + (σ + (δ − σ) w1)(1 − w2)`; pitch = `(src.pitch + (lp − src.pitch) w1)(1 − w2) + ego.pitch w2`, clamped to ±`k_camera_pitch_limit_rad`.

What follows:
- Yaw and pitch are continuous in `s` on (0, 1): `δ` is continuous because `along(T − P)` never falls below 10 m, and `σ` does not depend on `s`. The yaw tends to `src.yaw` (up to a multiple of 2π) as `s` tends to 0.
- The look's yaw stays within π/2 of the own heading.
- The turn toward the target is finished by mid-descent (`s = 0.5`); the camera looks straight at `T` for `s` in [0.5, 0.6].
- From `s = 0.95` (x about 0.86) yaw and pitch equal the own view's exactly, so the arrival needs no turn.
- A model of the descent at 60 Hz (spawn 150 m west of the centre of a 400 m map facing +x, top view about 381 m up; 3 s hold from the death's start pose, 8 s hold from the top view), as worst view-axis change / worst image rotation (`|Δyaw| × |sin pitch|`) per frame:
  - death 30 m ahead on the own line, death yaw along / against the own heading: 1.6° / 0.0°, 4.9° / 3.6°;
  - death 180 m ahead on the own line, likewise: 2.3° / 0.0°, 3.7° / 5.5°;
  - death 60 m to the side, death yaw away from / along the own heading: 2.4° / 1.4°, 1.5° / 0.2°;
  - death 60 m behind, death yaw along / against the own heading: 1.3° / 0.0°, 5.3° / 2.9°;
  - from the top view: 2.0° / 2.9°; over every own heading in 5° steps at most 3.7° / 6.2°.

### Known limitations

- A death ahead of the spawn glides in backwards along the own view, looking down at ground just ahead of itself (the pushed `T`), not at the body behind it.
- A half turn from the top view rotates the image up to about 6° per frame.
- An exact tie (`src.yaw − ego.yaw − δ0` exactly π) follows the wrap convention: the turn goes the positive way.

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

- AC1: yaw and pitch are continuous in `s` (a step of 1e-4 changes neither by more than 0.01 rad, yaw on the short arc) for the documented input classes and for an overflight (a death ahead of the spawn on the own line, whose path passes over `T0`), an off-line death, a rotated (own heading not along an axis) fixture and a sweep of the source's yaw.
- AC2: for `s` in [0.5, 0.6] the view direction points at the documented `T` (pushed).
- AC3: for `s` in [0.95, 1) yaw and pitch equal the own view's.
- AC4: no turn back: a death behind the spawn looking opposite to the own view turns one half turn in total (the summed per-step yaw changes about π), not a turn and a turn back and not the long way round.
- AC5: for `s >= 0.5` the yaw stays within π/2 of the own heading (never looking back).
- AC6: unchanged checks: `ui::descendDeathCamPose` is public and no test names `ui::detail::descendDeathCamPose`; `s <= 0` gives `src` and `s >= 1` gives `ego` exactly; the position equals the Bezier for every `s`; the pitch stays within ±`k_camera_pitch_limit_rad`; the view-target distance is capped.
- AC7: the formula test checks yaw = `ego.yaw + (σ + (δ − σ) w1)(1 − w2)` and the pitch formula at chosen `s`.
- AC8: `deathCamPose` at `remaining_ns = k_death_cam_ego_ns + 1 ns` is within 1e-3 rad of `ego`'s yaw and pitch: no turn at the arrival.
- AC9: art critic, from the shot list below:
  - the held body's view target (the terrain ahead of the held body) is in frame in every shot from the mid-descent one on;
  - no shot is more than half sky;
  - no image rotation faster than a few degrees per 60 Hz frame;
  - the last shots before the own view show the own view's orientation.

## Test contract (`descendDeathCamPose`, `deathCamPose`)

- Input classes for `descendDeathCamPose`:
  - `src` above and behind `ego` (a short hold's rise pose);
  - `src` = the top view (pitch near −89°);
  - `src` looking opposite to the target (yaw turns by the once-chosen `σ`, no switch);
  - a death ahead of the spawn on the own line (the camera would pass over `T0`);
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
