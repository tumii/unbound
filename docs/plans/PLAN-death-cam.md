# PLAN-death-cam: one camera timeline from the death to the held body, with the kill-cam as an overlay

Status: ready
Branch: feature/death-respawn
Pair: normal
Backlog source: the developer's request of 2026-12-20, quoted in `docs/plans/PLAN-RUNWAY-death-respawn.md` (piece DR-4; decisions D5 to D9, engineering choices E1 to E4).
Concept sources: guidance/unbound - gameplay.csv row "respawn (k-out),there is a bind for suiciding and respawning; ..." (K's role while held: release, now also the camera cut). No concept row times the camera; the developer's request is the source.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

After DR-3 every death ends on a held body whose hold counts down to the release; the camera still runs today's 4 s zoom-out that only suicides and craters with the kill cam on get, and that waits for a crater's replay.
After this plan every death shows one timeline, timed against the hold: rise to the top view, hold it, descend to the player's own view of the held body, one second in that view before the hold ends. The kill-cam plays over it and never shifts it; K cuts straight to the own view.

## Scope

- In: the pure timeline (`ui/death_zoom.hpp`: constants, `deathCamRisePose`, `deathCamPose`, replacing `k_death_zoom_ns` and `deathZoomPose`); `DeathState::death_zoom` becoming the death cam (start at every death edge, from the top on a return from the spawn screen, end on a live body, K or leaving play); its pose in `shell/shell.cpp` (listener, ego target pose) and `shell/frame_assembly.cpp` (override only without a kill-cam); routing: the death cam alone routes input as play, K cuts; removing `pending_crater_zoom` and `app::deathZoomFollows`.
- Out: the server and session (DR-1, DR-2); the death edge and refusal rules (DR-3); the kill-cam's own lead, slow motion and skip delay (unchanged, they stay sized by the respawn delay); 2D (E3: no death cam, as today without mouselook); spectators and replays (their cameras are unchanged).

## Current state

On the branch after DR-3:

- `ui/death_zoom.hpp` (22 dependents): `k_death_zoom_ns` = 4 s; `deathZoomStartPose(death_point_mm, view_yaw_rad)` (6 m back, 4 m up, looking at the point); `deathZoomPose(start, top, elapsed)`: smoothstep `e = 3x^2 - 2x^3` on position and pitch, short-arc yaw, exact `start` at <= 0 and exact `top` at >= the duration.
- `shell/death.hpp` `DeathZoom {start, started_ns, body_gone}`; `updateDeath` starts it on a rise of the local death count when `app::deathZoomFollows(cause, kill_cam)` (suicide at once, crater through `pending_crater_zoom` after its replay) and returns `CameraRequest::k_start_death_zoom`; it ends off `k_playing`, without `in.supports_mouselook`, when watching, or on a live body after the body went.
- DR-3: the death edge (`after_death`, held/counted signals), `cameras.last_live_ego_pos_mm` / `last_live_body_yaw`, `death_answer_pending`, `respawn_refused`.
- `shell/shell.cpp` line 675: `m_top_view_pose = topViewPoseOfFrame()` after `updateDeath`, then the zoom pose for `updateListener`; line 766: `app::followCameraPose(agent, view, look, thirdPortRig(m_config, port), m_in.third_person_distance_scale, map, sub_tick_frac)` for the spectator's fly-to. `app::followCameraPose` (`shell/follow_camera_pose.hpp`) is the exact pose the follow camera takes on an agent in first person or a third-person port.
- `shell/frame_assembly.cpp` line 412: the zoom pose overrides the camera after the spectator frame's override, `fly_active` true.
- `shell/cameras.cpp` `updateListener`: a `k_start_death_zoom` request puts the spectator camera in free fly with no follow; the listener sits at the zoom pose when one is passed. `CameraState::view_mode` (`k_side`, `k_first`, `k_third`), `mouselook_view` (0 first person, 1..3 a port), `look_heading_yaw`, `look_view_pitch`.
- `shell/routing.cpp`: "the after-death view" is `killcam_on || death_zoom_active`; with it, input goes through `app::classifyKillCamInput` (`shell/killcam.hpp`): the respawn key and most other keys and clicks are `k_skip_and_release` with a held body; the spawn-release stage (line 293) is skipped during the after-death view; in play, `app::requestsSpawnRelease` makes K and clicks `SpawnNow` (ready) or `LatchSpawnRelease`.
- `LocalPlayerView::spawn_hold_left` is the body's remaining hold; a body held until release keeps one tick (`k_physics_tick_ns`) of hold while ready.

## Design

Modules: `//src/unbound/ui:death_zoom`, `//src/unbound/shell` (death, killcam, routing, shell, frame_assembly, cameras). No new dependency edge (`shell` already uses `ui:death_zoom` and `follow_camera_pose`).

### The timeline (pure, `ui/death_zoom.hpp`)

Constants (developer, D5): rise `k_death_cam_rise_ns` = 2 s, descent `k_death_cam_descent_ns` = 2 s, own view `k_death_cam_ego_ns` = 1 s. Easing: today's smoothstep, short-arc yaw (engineering, kept).

`deathCamPose(start, top, ego, elapsed, remaining)` with `e = max(elapsed, 0)`:

1. `remaining` nullopt (no spawn-held body yet, or a refusal is coming): `deathCamRisePose(start, top, e)` (the rise, then the top view).
2. `remaining <= k_death_cam_ego_ns`: nullopt (the own camera shows).
3. `ego` nullopt (side view, E2): nullopt when `remaining <= descent + ego`, else the rise pose.
4. Otherwise `total = e + remaining`; `d0 = max(0, total - (descent + ego))`; `d1 = total - ego` (> e, since remaining > ego). `e < d0`: the rise pose at e. Else `src = deathCamRisePose(start, top, d0)`, `x = (e - d0) / (d1 - d0)`, smoothstep `s`; position `src + (ego - src) * s`, pitch likewise, yaw `src.yaw + short-arc difference * s`.

So with a hold R at the death: R = 10 s rises 0-2 s, holds the top 2-7 s, descends 7-9 s, own view 9-10 s; R = 4 s rises 0-1 s (halfway, smoothstep 0.5), descends from there 1-3 s; R = 3 s descends from the start pose 0-2 s; R = 2 s descends 0-1 s (E1: squeezed, never starting part-way); R <= 1 s: own view at once. `remaining` comes from the live hold, so a reset hold (a re-pick, D8) moves the phases with it.

### The death cam (shell/death)

`DeathZoom` becomes `DeathCam {CameraPose start; bool from_top; std::int64_t started_ns;}`; `DeathState::death_zoom` becomes `death_cam`. `from_top` means the start is the top view (the frame's `top_view_pose`).

- Starts (returning `k_start_death_zoom`), outside a tutorial, a replay and watching, with `in.supports_mouselook`, in play:
  - on DR-3's death edge, for every cause and whatever `config.kill_cam` says (D7), with `start = ui::deathZoomStartPose(cameras.last_live_ego_pos_mm, cameras.last_live_body_yaw)` (E4), `started_ns = now`;
  - on the first frame back in play from the spawn screen while `after_death` holds and the view has no live body (D8), with `from_top`, `started_ns = now`.
- Ends: a live body (armor above 0, not `spawnHeld`); off `k_playing` (`openSpawnScreen` already resets it); without `in.supports_mouselook`; watching; `releaseSpawn` (as today); K (below).
- A kill-cam does not end or pause it (D6). When a kill-cam leaves while the death cam runs, `updateDeath` returns `k_start_death_zoom` again, so the spectator camera is back in free fly under the override.
- Removed: `DeathZoom::body_gone`, `pending_crater_zoom` and its paths, the `death_counted` zoom block, `app::deathZoomFollows` (and `killcam_test` cases). `seen_local_deaths` and the suicide test for the grace stay.
- The after-death clock (`killcam_shown_at_ns`) starts with a kill-cam or the death cam, as it did with the zoom.

### The poses (shell.cpp, frame_assembly.cpp)

Each frame after `updateDeath`, with `death_cam` set:

- `remaining` = `spawn_hold_left - (state.spawn.hold_until_release ? k_physics_tick_ns : 0)`, floored at 0, when `spawnHeld(view.local)`; nullopt otherwise.
- `ego` = `app::followCameraPose(view.local.state, FollowView::k_first (mouselook_view 0) or k_third (a port), FollowLook{cameras.look_heading_yaw, cameras.look_view_pitch}, thirdPortRig(m_config, cameras.mouselook_view), m_in.third_person_distance_scale, map, sub_tick_frac)` when the view has a body and `view_mode` is `k_first` or `k_third`; nullopt in `k_side` or without a body.
- `pose = ui::deathCamPose(from_top ? top_view_pose : start, top_view_pose, ego, now - started_ns, remaining)`.
- The listener sits at `pose` when it has a value and no kill-cam is on; the frame's `camera_override` is `pose` (with `fly_active`) only when it has a value and `death.killcam_on` is false. With no value, the own camera of the held body draws (D: "in user camera mode").

### Input (routing, applyDeathCommand), D9

- "The after-death view" in routing becomes `killcam_on` alone: during the death cam with no kill-cam, input routes as in play, so the spawn-release stage sees it (line 293 no longer skips on the death cam): K and clicks give `SpawnNow` when ready, else `LatchSpawnRelease`; M opens the spawn screen; the screen keys do what they do in play.
- `LatchSpawnRelease` and `KillCamSkipAndRelease` gain `bool cut_death_cam`, set by routing when the event is a fresh press of the respawn binding (`bind_respawn`). `applyDeathCommand`: `LatchSpawnRelease` latches and, with `cut_death_cam`, resets `death_cam`; `KillCamSkipAndRelease` does what it does today and, with `cut_death_cam`, resets `death_cam`; without it the death cam keeps running under the closed kill-cam. `SpawnNow` releases (the death cam ends through `releaseSpawn`).
- `RouteContext::death_zoom_active` becomes `death_cam_active` (`death_cam` set); it keeps its other gates (voice menu, the cameras' spectating) as today's zoom had them.

### Numbers

| Constant | Value | Source |
|---|---|---|
| `k_death_cam_rise_ns` | 2 s | developer (D5) |
| `k_death_cam_descent_ns` | 2 s | developer (D5) |
| `k_death_cam_ego_ns` | 1 s | developer (D5) |
| rise start pose | 6 m back, 4 m up | `ui::deathZoomStartPose`, kept (E4) |

### Public API sketch

`src/unbound/ui/death_zoom.hpp` (the file comment describes the timeline; `k_death_zoom_ns` and `deathZoomPose` are removed):

```cpp
/// \brief How long the death cam rises from its start pose to the top view.
inline constexpr std::int64_t k_death_cam_rise_ns = 2'000'000'000;
/// \brief How long the death cam descends from where it is to the player's own view.
inline constexpr std::int64_t k_death_cam_descent_ns = 2'000'000'000;
/// \brief How long before the hold ends the player's own view shows.
inline constexpr std::int64_t k_death_cam_ego_ns = 1'000'000'000;

/// \brief The rise's pose `elapsed_ns` after it started, from `start` toward `top`.
/// \detail With `x = clamp(elapsed_ns / k_death_cam_rise_ns, 0, 1)` and `e = 3x^2 - 2x^3`:
///   position `start + (top - start) * e`, pitch likewise, yaw `start.yaw_rad + d * e` with `d`
///   the yaw difference wrapped into (-pi, pi]. `elapsed_ns <= 0` gives `start` exactly,
///   `elapsed_ns >= k_death_cam_rise_ns` gives `top` exactly. Pure.
[[nodiscard]] CameraPose deathCamRisePose(CameraPose const& start, CameraPose const& top,
                                          std::int64_t elapsed_ns);

/// \brief The death cam's pose `elapsed_ns` after it started, or nullopt when the player's own
///   camera shows.
/// \param remaining_ns the time until the held body's hold ends; nullopt while there is no
///   spawn-held body.
/// \param ego the player's own camera pose on the held body this frame; nullopt when there is
///   none to descend to (side view, no body).
/// \detail With e = max(elapsed_ns, 0), R = k_death_cam_rise_ns, C = k_death_cam_descent_ns,
///   D = k_death_cam_ego_ns:
///   - remaining_ns nullopt: deathCamRisePose(start, top, e);
///   - remaining_ns <= D: nullopt;
///   - ego nullopt: nullopt when remaining_ns <= C + D, else deathCamRisePose(start, top, e);
///   - else, with total = e + remaining_ns, d0 = max(0, total - (C + D)), d1 = total - D:
///     e < d0 gives deathCamRisePose(start, top, e); otherwise, with src =
///     deathCamRisePose(start, top, d0), x = (e - d0) / (d1 - d0) and s = 3x^2 - 2x^3, position
///     src + (ego - src) * s, pitch likewise, yaw src.yaw_rad + d * s with d the wrapped yaw
///     difference. At e == d0 the result equals src; it tends to `ego` as remaining_ns falls to D.
///   Pure.
[[nodiscard]] std::optional<CameraPose> deathCamPose(CameraPose const& start,
                                                     CameraPose const& top,
                                                     std::optional<CameraPose> const& ego,
                                                     std::int64_t elapsed_ns,
                                                     std::optional<std::int64_t> remaining_ns);
```

`src/unbound/shell/death.hpp`:

```cpp
/// \brief The death cam on screen: where it started (or the top view), and the wall time it
///   started; ui::deathCamPose turns it into a pose each frame.
struct DeathCam {
    CameraPose start{};
    bool from_top = false;  ///< the start is the frame's top view (a return from the spawn screen)
    std::int64_t started_ns = 0;
};
```

`routing.hpp` / `requests` command structs: `LatchSpawnRelease{bool cut_death_cam = false;}`, `KillCamSkipAndRelease{bool cut_death_cam = false;}` with one Doxygen line each ("set for a fresh press of the respawn binding: the death cam ends, D9").

### Blast radius

`//src/unbound/ui:death_zoom` (22 dependents; its own step), `//src/unbound/shell:death` (20), `shell:frame_assembly` (16), `shell:routing`, `shell:killcam`, `shell:cameras`, `shell:shell`. Changed files about 12 plus the tests the coder must follow (`death_zoom_test`, `death_test`, `killcam_test`, `routing_test`, `shell_test`). Two modules, about 90 coder turns.

### Derived data

None: no sim, wire or map data. The death view's frames change; no recorded scene batch pins them (the art critic gets a fresh batch, below).

## Acceptance criteria

- `deathCamPose` gives, for a hold of 10 s at the death (remaining = 10 s - e): the rise pose until e = 2 s, `top` from 2 s to 7 s, the descent from `top` between 7 s and 9 s, nullopt from 9 s.
- For 4 s: the rise until 1 s; at 1 s the pose equals `deathCamRisePose(start, top, 1 s)`, halfway (smoothstep 0.5); descent to 3 s; nullopt after.
- For 3 s: the descent from `start` over 0 to 2 s. For 2 s: from `start` over 0 to 1 s. For 1 s and below: nullopt at once.
- A kill-cam on screen leaves the death cam's clock running; when it is skipped at wall time t, the next frame's override is `deathCamPose(..., t - started_ns, remaining)` (the pose with kill-cams off).
- Every death cause starts the death cam, with `kill_cam` on and off; a crater no longer waits for its replay.
- K during the death cam (no kill-cam): the next frame has no override and the release is latched (or SpawnNow when ready). A click: the override continues and the release is latched. K during a kill-cam: the kill-cam ends and the next frame has no override. M: the spawn screen; back in play with the body held, the override is the top view until 3 s before the (reset) hold ends.
- Side view: the override ends where the descent would start.
- No death cam without mouselook (2D), in a replay, watching or in the tutorial.
- `grep -rn 'deathZoomFollows\|pending_crater_zoom\|k_death_zoom_ns\|deathZoomPose' src` is empty.

## Test contract

- `deathCamRisePose`: as today's `deathZoomPose` tests with the 2 s duration (exact ends, monotone distance to `top`, short-arc yaw across +-pi).
- `deathCamPose` classes: remaining nullopt (rise, then top); remaining at, just above and below D; ego nullopt with remaining above and at C + D; totals 10, 5, 4, 3, 2, 1, 0.5 s sampled at the phase bounds (continuity at d0: equals src; at d1 - 1 ns within 1 mm and 1e-6 rad of `ego`); negative elapsed treated as 0; a total that jumps up (a reset hold) mid-descent goes back to the rise-or-top branch.
- `updateDeath`: the death cam starts on the death edge for killed, suicide and crater, `kill_cam` on and off; not in tutorial, replay, watching or without mouselook; a kill-cam entering and leaving keeps `started_ns`, and the leave returns `k_start_death_zoom`; return from the spawn screen with `after_death` and no live body starts one `from_top`; a live body ends it.
- `applyDeathCommand`: `LatchSpawnRelease{cut_death_cam}` true/false; `KillCamSkipAndRelease{cut_death_cam}` true/false with a kill-cam on.
- Routing: with `death_cam_active` and no kill-cam, a left click in play gives `LatchSpawnRelease{false}` (not ready) or `SpawnNow` (ready); a fresh respawn-key press gives `LatchSpawnRelease{true}`; with a kill-cam on, the respawn key gives `KillCamSkipAndRelease{true}`, a click `KillCamSkipAndRelease{false}`.
- Smoke (`StepShellTest`): death with a held body of hold 5 s, frames 16 ms apart: the override follows rise, top, descent, then none from 4 s after the death; a kill-cam view during 0 to 2.5 s has no death-cam override, and the frame after it ends has the override the run without a kill-cam had at that time.
- Do not test: the three durations beyond their constants; the exact ego pose beyond "followCameraPose of the held body".

## Playtest steps

- P-FUNNEL-41 Death cam timing (local play `./play`, ffa, `bots = 2`, `respawn_delay_s = 8`, first person): press K. Correct: the camera lifts from behind the body to the top view in about 2 s, stays still, at "spawning in 3.0 s" glides down into first person on the held body at the picked spot in about 2 s, arriving at "spawning in 1.0 s" with no jump or turn at the arrival, then shows "ready". Sounds follow the camera. Wrong: any cut, a turn by more than half a circle, arriving early or late by more than a quarter second, a view under the map. Repeat with `respawn_delay_s = 4` (the lift stops halfway and turns into the glide down, no pause), `3` (glides from the start straight to the body), `1` (first person at once). Then `view_mode = third`: the glide ends exactly in the third-person view behind the body. Supersedes P-AUD-15.
- P-FUNNEL-42 Kill-cam overlay (same, `respawn_delay_s = 8`, kill cam on): get shot by a bot; click once the kill-cam may be skipped. Correct: the camera is where it would be without the kill-cam: at the top view if the death was more than 2 s ago, part-way up otherwise; the countdown is unaffected. With the kill cam off the lift starts at the death for a shot death too. Wrong: the lift starts over after the kill-cam, or the camera snaps to first person.
- P-FUNNEL-43 K, click and M during the hold (same, `respawn_delay_s = 8`): a click while the camera is up keeps it moving and the body starts moving at "ready" without another input; K cuts to first person at once and the body starts at "ready"; M opens the spawn screen, a new pick returns to play at the top view with the countdown restarted, and the glide down comes 3 s before its end.

## Sequencing

1. `ui/death_zoom.hpp`: constants, `deathCamRisePose`, `deathCamPose`; `deathZoomPose` and `k_death_zoom_ns` stay until step 3 (callers move first).
2. `shell/routing.{hpp,cpp}` and the command structs: `cut_death_cam`, `death_cam_active`, the after-death view without the death cam.
3. `shell/death.{hpp,cpp}`: `DeathCam`, starts and ends, kill-cam leave request, command handling; remove `pending_crater_zoom`; `shell/killcam.{hpp,cpp}`: remove `deathZoomFollows`. Then `ui/death_zoom.hpp`: remove `deathZoomPose`, `k_death_zoom_ns`.
4. `shell/shell.cpp`, `shell/frame_assembly.{hpp,cpp}`, `shell/cameras.cpp`: the pose, the ego target, the override and listener only without a kill-cam.

After DR-3. Art critic: a scene batch of the three timelines (8 s, 4 s, 3 s holds) at 0.5 s steps on `dangerous_crossing_ta` from a K death at a spawn zone's edge.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`.
- [x] Every number has a source (developer's request; start pose kept).
- [x] Current state cited from code read at `50a713fc4` and the branch's DR-3 design.
- [x] No probe needed: the timeline is pure and fully specified.
- [x] Playtest steps hold only motion and feel, in absolute terms; P-AUD-15 superseded.
- [x] P-FUNNEL-41 to 43 are in the branch's range.
- [x] No new dependency edge.
- [x] Blast radius filled in; `ui:death_zoom` is changed in its own steps.
- [x] Simulation invariants untouched.
- [x] Criteria and test contract cover every In line.
- [x] Open questions empty.
