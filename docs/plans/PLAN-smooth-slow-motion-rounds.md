# PLAN-smooth-slow-motion-rounds: rounds and the grapple cord at sub-tick time, thin trails up close

Status: ready
Pair: normal
Backlog source: docs/reports/2026-12-06-debt-critic.md cluster A1 "smooth-slow-motion-captures" (developer: "plan the cluster A fixes", one plan per cluster).
Concept sources: none (presentation only).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Slowed replay captures are the material of the advent videos.
Today a disc in a 25 % capture is drawn at whole-tick positions (a 12-frame stutter, absent in 4 of 12 frames: ISSUE 26-12-06-05) because the 3D round draw computes its own sub-tick fraction from wall-clock arrival instead of the frame's held pose time (ISSUE 26-09-29-00 (b)); the retracting grapple cord steps per tick for the same reason (26-09-29-00 (a)).
Up close, a round's trail is drawn at the round's own radius, so a thrown grenade's trail fills the first-person view as a solid cone (ISSUE 26-11-16-16) and a followed agent's disc trail enters from the screen edge as a wide band (ISSUE 26-11-05-03, POV part).
After this plan every round head and trail sample and the retracting cord are drawn at the frame's pose time, and a trail sample is never wider on screen than a thin streak.

## Scope

- In:
  - `drawProjectiles` takes its sub-tick fraction from the frame's held pose time (`FrameScene::pose_ns`), not from `now_ns`, `snapshot_arrival_ns` and `tick_wall_ns`.
  - `subTickPoseState` advances the grapple's retract timer (`live.grapple.remaining_ns`) while the grapple is `k_retracting`, so `grappleRopeGeometry` draws the retract at sub-tick time.
  - Trail samples (not heads) get an on-screen width cap `k_projectile_trail_max_px`.
- Out:
  - The disc of the 520450 ms midair in `replays/20261202-203218-ubd_rabbit_hole-client-low.ubreplay` "not drawn from about 520400, no blast" (second half of ISSUE 26-12-06-05): the probe (below) shows the recording holds the disc and its explosion, so the loss is downstream and its cause is not established. It stays in the issue file (rewritten to the probe's facts) as a follow-up for a second probe round on the capture feed.
  - Where the trail starts relative to the drawn barrel tip on a still side shot (the main part of ISSUE 26-11-05-03): unchanged, stays open.
  - Head sizes, trail colours, fade windows.

## Current state

- `src/unbound/render/renderer3d_impl.cpp:2439-2450` `drawProjectiles`: `frac = snapshot_arrival_ns < 0 ? 1 : clamp((now_ns - snapshot_arrival_ns) / tick_wall_ns, 0, 1)`, `sim_now_ns = snapshot_ns + frac * k_physics_tick_ns`; heads lerp `prev_position -> position` by `frac`; the function's Doxygen carries `\todo ISSUE 26-09-29-00`.
- `FrameScene::pose_ns` (`render/renderer_api.hpp:310-313`): "The time every pose and entity-effect call draws at: `snapshot_ns + llround(pose_frac * k_physics_tick_ns)`". In a capture `pose_frac` comes from `CaptureRun`'s `sub_tick` (`FrameInputs::sub_tick_override`, `app/capture_run.hpp:27`); live, from the shell's held sub-tick (`shell/frame_scene.hpp:138-149`). So `(pose_ns - snapshot_ns) / k_physics_tick_ns` is the held fraction every other pose already uses.
- `src/unbound/animation/sub_tick.hpp:23` `subTickPoseState(state, ahead)` (`//src/unbound/animation:sub_tick`, 21 dependents): advances arm charge and shrinks the arm, melee, slot cooldown and reload timers; does not touch `live.grapple`.
- `src/unbound/animation/grapple_pose.hpp:25-55` `grappleRopeGeometry`: `k_retracting` draws `[hand, lerp(anchor, hand, t)]`, `t = clamp(1 - remaining_ns / Grapple::retract, 0, 1)`.
- `src/unbound/render/visuals.hpp:187-214`: `k_projectile_trail_min_px = 3.0`; `projectileTrailRadiusMm(kind, d, px_per_rad) = max(head radius, (3/2) * d / px_per_rad)`: near the camera a trail sample is as wide as the round itself (a grenade's radius), so at a few hundred mm it covers a large part of the screen.
- Probe `a1-disc-1` (`generated/probe/a1-disc-1/`, BASE d5f53b6, sanity passed: highlight `kind=midair_candidate time_ms=520450`, no compile fixes): `ReplayReader::worldAt` holds the killing disc (id 4294967434, owner 1) in every 10 ms row from 520200 to 520490 ms, moving about 1.04 m per row until 520440, then frozen at the hit point for 50 ms and gone at 520500; the explosion at the hit point first appears at 520550 (spawn tick 520720 ms on the world tick axis, which runs 270 ms ahead of the reader's time axis). So the recording is not the cause of "not drawn"; the 50 ms freeze and the late explosion are facts for the follow-up.
- Issues: `docs/issues/low-26-12-06-05-...md`, `low-26-09-29-00-...md`, `low-26-11-16-16-...md`, `low-26-11-05-03-...md`.

## Design

- `drawProjectiles`: `double const frac = std::clamp(static_cast<double>(s.pose_ns - s.snapshot_ns) / static_cast<double>(k_physics_tick_ns), 0.0, 1.0); std::int64_t const sim_now_ns = s.pose_ns;` Everything downstream (head lerp, shockwave, beam trails, ages, lights) keeps reading `frac` and `sim_now_ns`. `tick_wall_ns` and `snapshot_arrival_ns` are no longer read there. One shared helper so the rule is not written twice: `render::poseFraction(FrameScene const&)` in a new leaf `render/pose_fraction.hpp`.
- `subTickPoseState`: while `state.live.grapple.phase == GrapplePhase::k_retracting`, `live.grapple.remaining_ns` shrinks by `ahead`, floored at 0 (same `shrink` as the other timers). Other phases: unchanged.
- Trail width cap: `k_projectile_trail_max_px = 8.0` (engineering: under three times the 3 px floor, a "thin streak" at 720p and 1080p; the art critic judges it). New `projectileTrailSampleRadiusMm(kind, d, px_per_rad) = min(projectileTrailRadiusMm(kind, d, px_per_rad), (k_projectile_trail_max_px / 2) * d / px_per_rad)`, used for every trail sample in both backends where `projectileTrailRadiusMm` is used for samples today; heads keep `projectileTrailRadiusMm`. The cap is never below the floor (8 > 3), so far samples are unchanged.
- No sim, wire, replay or kernel change: all three are presentation (`subTickPoseState` is never called by the simulation, its own contract).

### Public API sketch

```cpp
// src/unbound/render/pose_fraction.hpp  (new leaf, namespace unbound::render)

/// \brief The fraction of the current tick the frame draws at: clamp((s.pose_ns - s.snapshot_ns)
///   / k_physics_tick_ns, 0, 1), the same held fraction every agent pose of the frame uses.
/// \detail Independent of `now_ns`, `snapshot_arrival_ns` and `tick_wall_ns`, so a capture's
///   virtual clock and a live mid-tick time-scale change give the fraction the poses use.
///   pose_ns == snapshot_ns gives 0; pose_ns == snapshot_ns + k_physics_tick_ns gives 1. Pure.
[[nodiscard]] double poseFraction(FrameScene const& s);
```

```cpp
// src/unbound/animation/sub_tick.hpp, subTickPoseState Doxygen gains:
///   ...; while `live.grapple.phase == GrapplePhase::k_retracting`, `live.grapple.remaining_ns`
///   shrinks by `ahead`, floored at 0 (in every other phase it is copied unchanged).
```

```cpp
// src/unbound/render/visuals.hpp

/// \brief Largest on-screen full width, in pixels, of a non-beam round's trail sample (never of
///   its head): a trail near the camera reads as a thin streak.
inline constexpr double k_projectile_trail_max_px = 8.0;

/// \brief The 3D radius a trail sample of `kind` at `camera_distance_mm` is drawn at:
///   min(projectileTrailRadiusMm(kind, d, ppr), (k_projectile_trail_max_px / 2) * d / ppr).
/// \detail So a sample subtends at least k_projectile_trail_min_px and at most
///   k_projectile_trail_max_px on screen when the round's own radius is larger, and exactly its
///   own radius in between. 0 at distance 0. Pure.
/// \pre camera_distance_mm >= 0; viewport_px_per_radian > 0.
[[nodiscard]] inline MilliMeterF64 projectileTrailSampleRadiusMm(weapon::ProjectileType kind,
                                                          double camera_distance_mm,
                                                          double viewport_px_per_radian);
```

`drawProjectiles` Doxygen: "Heads and trails are drawn at `poseFraction(s)` and at time `s.pose_ns`; a trail sample at `projectileTrailSampleRadiusMm`." The `\todo ISSUE 26-09-29-00` is removed.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `render/pose_fraction.hpp` (new) | `//src/unbound/render:pose_fraction` | 0 today |
| `animation/sub_tick.hpp` | `//src/unbound/animation:sub_tick` | 21 |
| `render/visuals.hpp` | `//src/unbound/render:visuals` | 101: one constant and one inline function added, its own step |

Size: 7 files (`pose_fraction.{hpp,cpp}`, `sub_tick.hpp`, `visuals.hpp`, `renderer3d_impl.cpp`, the 2D trail draw if it samples trails, BUILD); modules render, animation; about 50 coder turns.

### Derived data

None: no kernel hash (presentation only), no snapshot, replay, layout or map. Captures already rendered are not redone by this plan.

## Acceptance criteria

- `drawProjectiles` reads neither `tick_wall_ns` nor `snapshot_arrival_ns` (`grep` in that function) and uses `poseFraction`.
- In a 25 % capture at 60 fps of `replays/20261202-203218-ubd_rabbit_hole-client-low.ubreplay` from 520000 to 520400 ms (`--capture-speed 25`, 1280x720), the killing disc is visible in every frame and its distance to the camera changes monotonically frame to frame (no 12-frame repeat); the coder lists the frame range in the commit message for the reviewer.
- A retracting grapple cord in a 25 % capture shortens every frame, not every fifth (any replay with a grapple retract; the scene viewer's grapple scene at `--time-scale` 25 if the capture has none).
- First person, light, medium and heavy, grenade thrown at pitch 0 and -45 (`generated/sv/throw-in-view` shots redone by the coder): from release to 200 ms the trail is a streak no wider than `k_projectile_trail_max_px` at 720p and 1080p, and does not cover the hand.
- `subTickPoseState`, `poseFraction` and `projectileTrailSampleRadiusMm` behave as their Doxygen (unit tests).
- Issues 26-09-29-00 and 26-11-16-16 deleted with their links; 26-12-06-05 rewritten to its open half (the missing disc and blast, with the probe facts above and the path `generated/probe/a1-disc-1/`); 26-11-05-03 keeps only the side-shot barrel item (its POV band paragraph removed).

## Test contract

`poseFraction`: pose_ns == snapshot_ns → 0; + tick → 1; + tick/4 → 0.25; pose_ns before snapshot_ns → 0; beyond a tick → 1; result unaffected by `now_ns`, `snapshot_arrival_ns`, `tick_wall_ns` (vary them).

`subTickPoseState`: retracting grapple with remaining R, ahead A < R → R - A; A > R → 0; ahead 0 → state unchanged; grapple `k_flying`/`k_attached`/`k_idle` → remaining unchanged; the existing timer classes unchanged. Combined with `grappleRopeGeometry`: the rope end moves monotonically toward the hand as ahead grows within one tick.

`projectileTrailSampleRadiusMm`: far (floor > head) → floor; middle (floor < head < cap) → head; near (cap < head) → cap; distance 0 → 0; always <= `projectileTrailRadiusMm`.

Smoke: `capture_run_slowmo_smoke_test` keeps passing.

Do not test: the 8 px value, pixels of captured frames in unit tests.

## Playtest steps

`P-REN-144` (next free REN id):
1. Capture the 520000-520500 ms stretch of the rabbit_hole replay at `--capture-speed 25` and play the frames at 60 fps. Correct: the disc glides. Wrong: it stutters in groups or blinks.
2. `./play` local, throw a grenade at pitch 0 in first person. Correct: a thin streak leaves the hand; the upper-right view stays visible. Over-corrected: no trail visible within the first 100 ms.

## Sequencing

1. `render/visuals.hpp`: constant and `projectileTrailSampleRadiusMm` (unused yet). Own commit.
2. `render/pose_fraction.{hpp,cpp}` and BUILD.
3. `renderer3d_impl.cpp` `drawProjectiles`: `poseFraction`, `pose_ns`, sample radius; the 2D backend's trail draw uses the sample radius if it calls `projectileTrailRadiusMm` for samples.
4. `animation/sub_tick.hpp` grapple timer.
5. Issue files.

Shares `renderer3d_impl.cpp` with `PLAN-clean-capture-frames.md` and `PLAN-flag-patch-faint-glow.md` (different functions).

## Open questions

None.

## Ready checklist (planner)

- [x] `\brief` on every API item.
- [x] Every number has a source (8 px engineering, 3 px existing, probe facts from `a1-disc-1`).
- [x] Current-state claims cited from code read and from the probe.
- [x] Probe result carried (`a1-disc-1`, sanity passed); derived data none.
- [x] P-REN-144 free; issues exist.
- [x] No new dependency edge.
- [x] Blast radius filled; fits the size limit.
- [x] Simulation untouched (presentation only).
- [x] Criteria and test contract cover every "In" line.
- [x] Open questions empty.
