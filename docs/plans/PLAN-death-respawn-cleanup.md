# PLAN-death-respawn-cleanup: DR-5, the death-respawn branch's leftovers

Status: ready (probes death-respawn-5-2 and 5-3 ran; step 3 adopts the bounded search with a precomputed max terrain, see "Probe")
Branch: feature/death-respawn
Pair: low
Backlog source: runway `PLAN-RUNWAY-death-respawn.md` on `feature/death-respawn`, section "Leftovers for the cleanup plan", plus ISSUE 26-12-20-10 and ISSUE 26-12-20-11.
Concept sources: none (cleanup; the series' concept row is the runway's)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## For the orchestrator

Every code fact below was read at `e315376c9`. DR-4b (merged at `44d2e8ebc`) changed only `ui/death_zoom.*`.
- Run DR-5 after DR-6 (`PLAN-slice-wars-round-end-bodies.md`) has merged; both touch `game_host.hpp`. DR-4c (`PLAN-death-cam-rise-framing.md`) waits for the developer and runs after DR-5. Before starting, re-check this plan's line numbers in `death_zoom.hpp` and `game_host.hpp` (item 1, item 6); the wording to change is quoted, so it can be found by text.
- Spawn the coder, tester and reviewer in this worktree, with the branch as their base, never `main`.
- Probe `death-respawn-5-2` has run (planner, at the branch head); round 3 (`death-respawn-5-3`) is the planner's. Step 3 follows round 3's decision rule in "Probe". At this plan's merge, close ISSUE 26-12-20-10 or rewrite its file as that rule says.

## Goal

Close the branch's own loose ends before its end:
- a precondition the tests break;
- doc comments that drifted from the code;
- the tests DR-2 and DR-4 left out;
- vacuous test checks;
- the two cheap death-cam issues: the cleared start's cost (measured) and a moved start that faces a wall.

No behaviour changes except the moved start of ISSUE 26-12-20-11.

## Scope

- In: the items below, each with its decision.
- Out:
  - ISSUE 26-12-20-12 (decided; DR-4c, `PLAN-death-cam-rise-framing.md`, implements it);
  - the slice-wars round end (decided; DR-6, `PLAN-slice-wars-round-end-bodies.md`) and the shootout waiters (decided: no change on this branch);
  - DR-4b's known limitations (runway "Leftovers"): judged in playtests, no code here;
  - the two pre-existing findings of DR-4b's critic: the first-person viewmodel pops in at the death cam's hand-off, and the terrain's shade and grid change with camera height, so the descent flickers in tone. Both are render work outside a Pair-low cleanup. The orchestrator files one issue file for each at this plan's merge;
  - moving `death_respawn_smoke_test` to `manual` + `smoke`: only if it flakes, and it has not.
  - `DeathState::death_cam_posed` living on the death module's struct: a move of shell frame state, which becomes an issue file at the merge (orchestrator), not code here.

## Current state (branch `e315376c9`)

- `GameHost::resetTeamsForNewMode()` (`src/unbound/server/game_host.hpp:913-921`) says `\pre Between ticks, after setModeRules and changeMap.` The body needs neither, and the session calls it in that order (`session/host_commands.cpp:106, 140`). Tests call it alone to clear last spawn requests while bodies stay:
  - `snapshot_delta_test.cc:821`;
  - `net_session_test.cc:2332`;
  - `death_respawn_test.cc:606, 622`;
  - `game_host_commands_test.cc:402, 419`;
  - `game_host_hardening_test.cc:793`.
- `DeathState::respawn_refused` (`src/unbound/shell/death.hpp:75-77`) is documented as "A refusal came for this death while a kill-cam or the grace was on: the landing opens the spawn screen." `death.cpp` also sets it on the death edge when `refused_before_death` was set (`:261-263`). It is cleared by `openSpawnScreen` (`death.hpp:145`), `forgetSpawnPicks` (`:153-155`) and a live body (DR-3's deliberate departure: only a live body clears `after_death` and `respawn_refused`; any armored body clears `awaiting_respawn`).
- `awaiting_respawn`'s doc (`death.hpp:52-54`) already says "armor above 0 (spawn-held or not)". `after_death`'s (`:61-63`) says "cleared by a live body (armor above 0, not spawn-held)". Both are correct.
- The `refused_before_death` doc (`death.hpp:78-82`) does not say that it can outlive a refusal that answered no death edge until a live body.
- `src/unbound/shell/funnel.hpp:48-61`: DR-3 reflowed the class `\detail` into one paragraph. Before the branch, "Frame order (shell::stepShell): …" and "In a tutorial session …" each began a new `///` line (`git diff 50a713fc4 feature/death-respawn -- src/unbound/shell/funnel.hpp`).
- `src/unbound/session/spawn_retry.hpp`: a client's non-reserve spawn request is re-sent after `spawnRetryRtoNs` (at least `k_spawn_retry_min_rto_ns` = 100 ms). The host answers spawn requests no closer than its 250 ms interval. So a request inside that interval is re-sent once before its deferred answer, which the runway calls harmless.
- `src/unbound/ui/death_zoom.hpp:74-76` (at `f93b9e81c`): the `k_death_cam_view_target_mm` `\brief` says only "How far ahead of the held body the descent's view target lies … when the camera is at the eye's height or below". `descendDeathCamPose` (`:96-100`, `:134-139`) also uses it as the minimum lead of the view target ahead of the camera along the own heading.
- `ui/death_zoom_test.cc:595` `BeforeTheTurnEndsThePitchFollowsTheDocumentedBlend` checks the pitch only.
- `src/unbound/shell/follow_camera_pose.hpp:33-48` `deathCamClearStart` says `\pre buildRegionIndex has run on map; map.structure_grid as render3d::cameraObstacles needs.` `render3d::cameraPointClear` (`render/camera_arm.hpp:71`) needs `map` to pass `validateLayerOrder`, and `cameraObstacles` (`:96`) needs `structure_grid` built over the current structures.
- `deathCamClearStart` (`follow_camera_pose.cpp:22-50`):
  - It samples the segment start→top every `render::k_camera_arm_step_mm`, with `cameraPointClear` over `cameraObstacles` of the segment's box.
  - With a blocked sample it returns the point at `min(last_blocked + step, length)`, keeping `start`'s yaw and pitch.
  - `CameraPose` (`render/camera_pose.hpp`): yaw 0 looks along +x, positive yaw turns toward +y, positive pitch looks up. So the view direction is `(cos p · cos y, cos p · sin y, sin p)`.
- ISSUE 26-12-20-11's case: `dangerous_crossing_ta`, death at (56640, 348480, 116000), yaw π/2. The moved start sits about 25 cm from the base's sloped side for the rise's first 40 ms (`scene_viewer --death-cam 0,3000 --death-point 56640,348480,116000 --death-yaw 1.5708`).
- `src/unbound/shell/routing_test.cc:1320, 1329, 1629, 1631` pass `/*repeat=*/true` to `down(KeyCode code, bool repeat = false, KeyMods mods = 0)` (`:97`). The comment names the parameter correctly, so the runway's nit needs no change; it is closed here without an edit.
- The kill-cam skip delay counts from the death (DR-4), up to 300 ms earlier than before. `death.hpp:119` documents `killcam_skip_allowed` with `app::killCamSkipDelay(respawn_hold)` but does not say where it counts from.

## Design

Each item is a decision; the coder follows it literally.

### Coder

1. **`resetTeamsForNewMode` `\pre`:** it becomes `\pre Between ticks.` Add to the `\detail`: "The session calls it after setModeRules and changeMap; called alone it applies the same rules to the current ModeRules and map." No code change. (`game_host.hpp` is comment only.)
2. **`DeathState::respawn_refused` doc:** "The current death was refused and its landing is still ahead, so the landing opens the spawn screen. Set when a refusal is consumed while a kill-cam or its start grace is on, and on a death edge whose refusal came before its count (`refused_before_death`). Cleared by openSpawnScreen, forgetSpawnPicks and a live body (armor above 0, not spawn-held)."
3. **`refused_before_death` doc:** append "A refusal that answered no death edge keeps it set until a live body, so a later death of a held body lands on the spawn screen. This is accepted."
4. **`funnel.hpp`:** restore the two paragraph starts. "Frame order (shell::stepShell): …" and "In a tutorial session (`session.tutorial_active`) …" each begin a new `///   ` line, as before the branch. The wording stays.
5. **`spawn_retry.hpp`:** the file comment gains: "A request sent inside the host's spawn-request interval can be re-sent once before its deferred answer arrives; the host answers the latest request, so the extra send changes nothing. The retry does not respect the interval." No code change. This is the decision on the runway's open "decide whether the retry should respect the interval": it does not.
6. **`k_death_cam_view_target_mm` `\brief`** (`ui/death_zoom.hpp:74-75`): append ", and the least lead of the view target ahead of the camera along the own heading (descendDeathCamPose pushes the target to keep it)". Comment only.
7. **`deathCamClearStart` `\pre`:** "`map` passes validateLayerOrder (as render3d::cameraPointClear needs) and `map.structure_grid` was built over `map.structures` as they are now (as render3d::cameraObstacles needs)."
8. **ISSUE 26-12-20-11, a moved start that faces a wall.** In `deathCamClearStart`, only when a sample was blocked:
   - Start from `t0 = min(last_blocked + step, length)`.
   - Advance `t` by `step` while `t < length` and the look-ahead point `p(t) + f × k_death_cam_view_clear_mm` is not `cameraPointClear` (same clearance, the point's own obstacles as below). Here `f` is `start`'s view direction from its yaw and pitch.
   - Return `p(t)` with `start`'s yaw and pitch.
   - Each look-ahead point `q` is checked against its own obstacles, `render3d::cameraObstacles(map, q, q, clearance)`. The line's obstacle gathering stays as item 9 leaves it, so the look-ahead adds no wide box.
   - New constant in `follow_camera_pose.hpp`: `inline constexpr double k_death_cam_view_clear_mm = 2000.0;`, documented "How far ahead of a moved death-cam start the view must be clear".
   - A start with no blocked sample is returned unchanged, as today, whatever it faces.
   - Remove the `\todo ISSUE 26-12-20-11` link; the orchestrator deletes the issue file.
9. **ISSUE 26-12-20-10, the cleared start's cost:** the bounded search of the "Probe" section replaces the line scan of `app::deathCamClearStart`, in the form round 3's decision rule gives (probe `death-respawn-5-2`: identical results on every map). The `\todo ISSUE 26-12-20-10` link goes or is re-worded as that rule says.
10. **`killcam_skip_allowed` doc** (`death.hpp`, near `:119`): add "The delay counts from the death."

### Tester (from the headers above)

- **`deathCamClearStart`:**
  - (a) An open-air start is returned unchanged even when a wall stands 1 m in front of it.
  - (b) A start whose rise line crosses a roof slab, with a wall standing in the view direction just past the slab's top: the result lies on the segment, at least one step past the last blocked sample. Its look-ahead point at `k_death_cam_view_clear_mm` is clear, or the result is `top`.
  - (c) The result never lies beyond `top`.
  - (d) The existing rise-past-a-roof shell test checks the start for equality with `deathCamClearStart`'s result, not only its height (the DR-4 nit).
- **DR-4's untested death-cam timing edges.** `shell.hpp:267-272` (stepShell) defines the remaining hold it passes to `ui::deathCamPose`: `view.local.spawn_hold_left`, one physics tick less when the body holds until release, floored at 0, and nullopt unless `spawnHeld(view.local)`. Test it through `stepShell`'s published camera, one case each:
  - a hold-until-release body: its pose equals `ui::deathCamPose` with the hold minus one tick;
  - a hold-until-release body with exactly one tick left, which floors to 0: the pose equals `ui::deathCamPose` with remaining hold 0;
  - a body that is not spawn-held: the pose equals `ui::deathCamPose` with a nullopt remaining hold.
- **DR-2's untested branches** (`session/local_session.hpp:55-66` doc of `runPhysicsThread`):
  - the remembered request is kept across `/map` and `/restart`, and the next death respawns at its pick;
  - a death respawn whose `selectSpawn` point is not the pick gets a fresh state with the session hold.

  A tutorial death gets no death respawn: write it only if the tutorial director can be built in a test without a new fixture. Otherwise report it as untested in the hand-off, and the orchestrator files it as an issue.
- **Vacuous checks restored:**
  - `game_host_hardening_test.cc` `ARawAndAReliableWrappedSpawnRequestHaveTheSameOutcome` and `AThrowingWelcomeInTheHeldRequestFlushSparesTheOtherJoiner` assert the body's position equals the new request's spot. Today the body check passes before the request.
  - `round_ids_smoke_test.cc:163`: the `for (int t = 0; t < 50 && !j.hasBody(); ++t)` loop starts with a body, so it runs zero times. Assert first that the joiner is bodiless after the death, then that the loop ends with a body.
  - `death_respawn_test.cc:584` `AnEgoOutOfALiveShootoutRoundCountsARefusedRespawnLocal` also asserts that the private round line arrives (`takeLocalChat` non-empty for the ego), not its wording.
- **The `StepShellTest` case that allows up to 4 frames for the death cam's start** now asserts it on the frame of the death's count, as the `shell.hpp` stepShell doc promises. If the header promises something else at the branch head, assert what it says.
- **DR-4b nit:** `ui/death_zoom_test.cc` `BeforeTheTurnEndsThePitchFollowsTheDocumentedBlend` also checks the yaw inside the blend against the documented short-arc blend (a long-arc yaw must fail it).
- **`deathCamClearStart` on a real map** (`ubd_skatepark`, the slowest default map of round 1; data `//maps:ubd_skatepark`). Use deaths at (±0.45 w, ±0.45 d) and at the centre, at half the highest terrain, with start `ui::deathZoomStartPose(death, atan2(−y, −x))` and the top view `ui::topViewPose`. For each, every sample at multiples of `render::k_camera_arm_step_mm` from the result to `top` is `cameraPointClear` over its own obstacles, and the result lies on the segment. This holds before and after item 9. Never assert a time.
- **Do not test:** constants (`k_death_cam_view_clear_mm`), timing values, or doc wording.

### Probe (ISSUE 26-12-20-10)

**Round 1, measured** (`probes/death-respawn-5-1/`, BASE `e315376c9`, `-c opt`, best of 3, deaths at (±0.45 w, ±0.45 d) and the centre, at half the highest terrain):
- Today's `deathCamClearStart` gathers obstacles over the whole start→top box and scans every sample. Its worst calls over the 54 maps:
  - prefix packs: `ta_sun_star` 244 ms, `ta_terminus` 227 ms, `ta_bella_omega` 163 ms;
  - default maps: `ubd_skatepark` 28.7 ms, `katabatic_ta` 8.0 ms, `ubd_rabbit_hole` 7.8 ms, `arx_novena_ta` 7.0 ms, `raindance_ta` 6.9 ms.
- **The gate set (the developer's rule): maps whose file name does not start with `t1_`, `t2_` or `ta_`.** The prefix packs are not in the default rotation and block nothing; their numbers are reported, not gated.

**Round 2, measured** (`probes/death-respawn-5-2/`, BASE `74f74837f`, the branch head; `shell/`, `render/` and `world/` are unchanged since `e315376c9`. `-c opt`, best of 3, the same points, no fixes to the brief's code.)
- Sanity passed: `old` reproduces round 1 (`ubd_skatepark` 27.9 ms against 28.7 ms, `ta_sun_star` 241.9 ms against 244 ms).
- `mismatches 0`.

| map | structures | old ms | new ms |
|---|---|---|---|
| `ubd_rabbit_hole` | 62 | 7.8 | **17.5** (all five points 17.0–17.5) |
| `ubd_skatepark` | 131 | 27.9 | 6.4 |
| `ubdev_rolling_hills` | 173 | 5.3 | 1.4 |
| `arx_novena_ta` | 1107 | 7.0 | 0.9 |
| `katabatic_ta` | 166 | 8.1 | 0.7 |
| `ta_sun_star` | 4927 | 241.9 | 0.7 |

`PROBE_WORST_NEW_GATE ubd_rabbit_hole 17.460`; today's function's gate worst is `ubd_skatepark` at 27.9 ms.

By the rule below, round 2 falls in "adopt, issue narrowed":
- The gate worst drops from 27.9 ms to 17.5 ms, and every prefix pack drops under 1 ms.
- `ubd_rabbit_hole` gets slower: 3–8 ms before, about 17 ms at every point after.

The developer (2026-12-20) holds step 3 until a third round explains the `ubd_rabbit_hole` regression.

**Round 3** (probe `death-respawn-5-3`, the planner runs it; base: round 2's `probe.patch`). Planner's hypothesis: the cost is `app::maxTerrainHeightMm(map)`. It is a full scan of every layer's height grid, and the round-2 timing counts it inside every call, as the brief asked. The new times are flat across a map's five points, which fits a fixed per-call cost. Production already computes it once per map load (`app/main.cpp`, `FrameInputs::map.max_terrain_mm`). Round 3 times, per map:
- `maxTerrainHeightMm` alone;
- the bounded search given a precomputed `max_terrain_mm`;
- today's function.

Decision rule for round 3 (fixed before the run; it replaces round 2's adoption):
- Bounded with a precomputed max: `mismatches 0`, and no slower than today's function at any gate map's worst point (beyond 0.2 ms of timing noise). Then step 3 adopts it:
  - The signature becomes `deathCamClearStart(GameMap const& map, CameraPose const& start, CameraPose const& top, double max_terrain_mm)`, with `\pre max_terrain_mm == maxTerrainHeightMm(map)`.
  - `shell.cpp` passes `m_in.map.max_terrain_mm`.
  - `scene_viewer.cpp` passes the `maxTerrainHeightMm(map)` it already computes for its top view, or computes it once beside it.
  - The tester's real-map case and the existing tests pass `app::maxTerrainHeightMm(map)`.
  - With the precomputed gate worst under 2 ms, ISSUE 26-12-20-10 closes. Otherwise it is narrowed to that map and point.
- Bounded with a precomputed max still slower than today's function on a gate map: step 3 waits for the planner. The other steps are unaffected.

**Round 3, measured** (`probes/death-respawn-5-3/`, BASE `74f74837f`, `-c opt`, best of 3, round 2's points, no fixes). Sanity passed: `old` reproduces rounds 1 and 2 (`ubd_skatepark` 27.7 ms, `ta_sun_star` 240.5 ms, `ubd_rabbit_hole` 7.6 ms), and `follow_camera_pose_test` passed, not cached. `mismatches 0`, `slower_gate_maps 0`. The hypothesis holds: `maxTerrainHeightMm` takes 16.3 ms on `ubd_rabbit_hole` and 1.5 ms or less on every other map.

| map | `maxTerrainHeightMm` ms | old ms | bounded, precomputed max, ms |
|---|---|---|---|
| `ubd_skatepark` | 0.9 | 27.7 | **5.4** (centre point; corners 3.4–3.6) |
| `ubd_rabbit_hole` | 16.3 | 7.6 | 0.8 |
| `katabatic_ta` | 0.6 | 8.2 | 0.1 |
| `arx_novena_ta` | 0.5 | 7.0 | 0.4 |
| `ta_sun_star` | 0.1 | 240.5 | 0.6 |

`PROBE_WORST_NEWPRE_GATE ubd_skatepark 5.427`.

Decision by round 3's rule: **adopt with the precomputed parameter, issue narrowed.** Step 3 makes the signature change of the rule's first branch. All callers:
- `shell.cpp`;
- `scene_viewer.cpp`, which already calls `maxTerrainHeightMm(map)` for its `topViewPose` at `:718-719`: hoist that value into a local and pass it to both;
- `follow_camera_pose_test.cc`.

Also update the docs that name the call: `shell.hpp`, `death.hpp` and `tools/scene_viewer/scene_script.hpp`, where they spell out its arguments. ISSUE 26-12-20-10 stays open, narrowed to "the cleared start takes up to 5.4 ms on `ubd_skatepark` (centre death), over the 2 ms target". The `\todo` link is re-worded to that title, and the orchestrator rewrites the issue file at the merge.

The function measured in rounds 2 and 3 (the probe's brief code, unchanged):

```cpp
// The bounded search: obstacles gathered per span of k_span samples, spans scanned from the top
// end back toward the start (the first blocked sample met is the last one along the line), and a
// span with no obstacle that lies wholly above max_terrain_mm + clearance skipped as clear.
CameraPose boundedClearStart(GameMap const& map, CameraPose const& start, CameraPose const& top,
                             double max_terrain_mm) {
    Vec3d const a = start.position_mm;
    Vec3d const delta = top.position_mm - a;
    double const length_mm =
        std::sqrt((delta.x * delta.x) + (delta.y * delta.y) + (delta.z * delta.z));
    if (!(length_mm > 0.0)) return start;
    double const clearance = render::k_camera_arm_clearance_mm;
    double const step = render::k_camera_arm_step_mm;
    auto const at = [&](double t) { return a + (delta * (t / length_mm)); };
    auto const count = static_cast<std::int64_t>(std::ceil(length_mm / step));
    constexpr std::int64_t k_span = 32;
    for (std::int64_t span_end = count; span_end >= 0; span_end -= k_span) {
        std::int64_t const span_begin = std::max<std::int64_t>(0, span_end - k_span + 1);
        Vec3d const p0 = at(std::min(static_cast<double>(span_begin) * step, length_mm));
        Vec3d const p1 = at(std::min(static_cast<double>(span_end) * step, length_mm));
        render3d::Vec3 const lo{std::min(p0.x, p1.x), std::min(p0.y, p1.y), std::min(p0.z, p1.z)};
        render3d::Vec3 const hi{std::max(p0.x, p1.x), std::max(p0.y, p1.y), std::max(p0.z, p1.z)};
        std::vector<render3d::CameraObstacle> const obstacles =
            render3d::cameraObstacles(map, lo, hi, clearance);
        if (obstacles.empty() && lo.z > max_terrain_mm + clearance) continue;
        for (std::int64_t k = span_end; k >= span_begin; --k) {
            double const t = std::min(static_cast<double>(k) * step, length_mm);
            Vec3d const p = at(t);
            if (!render3d::cameraPointClear(map, obstacles, render3d::Vec3{p.x, p.y, p.z},
                                            clearance)) {
                return CameraPose{at(std::min(t + step, length_mm)), start.yaw_rad,
                                  start.pitch_rad};
            }
        }
    }
    return start;
}
```

The brief for the prober:
- Add `src/unbound/shell/death_cam_clear_start_bounded_probe_test.cc` holding the function above in `namespace unbound { namespace {` and one gtest `DeathCamClearStartBoundedProbe.EveryShippedMap`. Its includes are `<gtest/gtest.h>`, `<algorithm>`, `<chrono>`, `<cmath>`, `<cstdint>`, `<cstdio>`, `<filesystem>`, `<memory>`, `<string>`, `<vector>`, `render/camera_arm.hpp`, `render/fov.hpp`, `render/view_tuning.hpp`, `shell/follow_camera_pose.hpp`, `ui/death_zoom.hpp`, `ui/spectator_camera.hpp`, `world/map_data.hpp` and `tools/cpp/runfiles/runfiles.h`.
- The test finds the maps directory through runfiles (`Rlocation("unbound/maps/ubd_cave.map.ubd")`'s parent) and loads every `*.map.ubd` with `loadMap`.
- For each map, with `w`, `d` in mm, `max_terrain = app::maxTerrainHeightMm(map)` and `top = ui::topViewPose(w, d, max_terrain, render::verticalFovRad(90.0, 16.0/9.0), 16.0/9.0)`, five deaths: (±0.45 w, ±0.45 d) and (0, 0), at z = max_terrain/2. Each has `start = ui::deathZoomStartPose(death, atan2(−y, −x))`.
- At each point:
  - compare `app::deathCamClearStart(map, start, top)` and `boundedClearStart(map, start, top, app::maxTerrainHeightMm(map))` field by field, bit for bit, and print `MISMATCH <map> point <i> old (x y z) new (x y z)` on a difference;
  - time each, best of 3. The bounded timing includes the `maxTerrainHeightMm` call, as production would make it;
  - print `PROBE <map> point <i> old <ms> new <ms>`.
- Per map, print `PROBE_MAP <map> structures <n> old <worst ms> new <worst ms>`. At the end print `PROBE_WORST_NEW_GATE <map> <ms>` over the gate set, `PROBE_WORST_NEW_ALL <map> <ms>` and `mismatches <n>`.
- BUILD: a `cc_test` in `src/unbound/shell/BUILD.bazel` with `data = ["//maps:all"]` and deps `:follow_camera_pose`, `//src/unbound/render:camera_arm`, `:fov`, `:view_tuning`, `//src/unbound/ui:death_zoom`, `:spectator_camera`, `//src/unbound/world:map_data`, `@bazel_tools//tools/cpp/runfiles`, `@googletest//:gtest`, `:gtest_main`. Take the labels from `bazel query` if any differs.
- Run `bazel test -c opt //src/unbound/shell:death_cam_clear_start_bounded_probe_test --test_output=all --cache_test_results=no`, without `--config=quiet` (it empties the log). About 2–5 min.
- Sanity: the `old` column reproduces round 1 within a factor of 2 (`ubd_skatepark` worst about 29 ms, `ta_sun_star` about 244 ms), and `//src/unbound/shell:follow_camera_pose_test` passes.

**Decision rule (fixed before round 2; round 2 took its second branch):**
- `mismatches 0`, the sanity passes, and `PROBE_WORST_NEW_GATE` is under 2 ms: step 3 adopts the function above as the body of `app::deathCamClearStart`:
  - `max_terrain_mm` comes from `app::maxTerrainHeightMm(map)` inside it;
  - the signature is unchanged;
  - `k_span` stays a local constant;
  - the look-ahead step 2 added stays, and starts from the bounded search's `t0`: the bounded search replaces only the line scan.

  ISSUE 26-12-20-10 closes. Its link is removed, and the commit message carries the gate worst and the `ta_sun_star` worst.
- `mismatches 0` and the sanity passes, but the gate worst is 2 ms or more: step 3 still adopts the function, since it never returns a different start. ISSUE 26-12-20-10 stays open, narrowed to the measured gate worst, map and point; the orchestrator rewrites its file.
- Any mismatch, or a failed sanity: step 3 is skipped and ISSUE 26-12-20-10 stays as it is. Report the mismatch rows to the planner. The other steps are unaffected.

### Blast radius

`bazel query 'rdeps(//..., T)' | wc -l` at `50a713fc4`, from the runway:

| target | dependents | what changes |
|---|---|---|
| `//src/unbound/server:game_host` | 88 | comment only |
| `//src/unbound/shell:death` | 20 | comment only |
| `//src/unbound/ui:death_zoom` | 22 | comment only (item 6) |

`//src/unbound/shell:follow_camera_pose`, `funnel` and `spawn_retry`: small.

- Coder files: `game_host.hpp`, `death.hpp`, `funnel.hpp`, `spawn_retry.hpp`, `death_zoom.hpp`, `follow_camera_pose.hpp/.cpp`. Step 3's signature change also touches `shell.cpp`, `shell.hpp` (doc), `follow_camera_pose_test.cc`, `tools/scene_viewer/scene_viewer.cpp` and `scene_script.hpp` (doc). All of these are in the shell subtree or leaves; no BUILD change.
- About 30–50 coder turns.

### Derived data

None: no kernel, wire, snapshot or map change.

## Acceptance criteria

- `bazel test //...` is green on the branch. The smoke stage stays deferred (`.smoke-deferred`).
- `grep -rn "ISSUE 26-12-20-11" src` is empty, and the issue file is deleted.
- `follow_camera_pose.hpp`'s `deathCamClearStart` takes `double max_terrain_mm` with `\pre max_terrain_mm == maxTerrainHeightMm(map)`. Its body gathers obstacles per span, as in "Probe". `grep -rn "maxTerrainHeightMm" src/unbound/shell/follow_camera_pose.cpp` shows no call inside `deathCamClearStart`. The step-3 commit message quotes `PROBE_WORST_NEWPRE_GATE ubd_skatepark.map.ubd 5.427` and the `ta_sun_star` worst of 0.643 ms.
- `game_host.hpp`'s `resetTeamsForNewMode` reads `\pre Between ticks.`
- The tester's cases above exist in the named test files, or the hand-off names each one it could not write and why.

## Test contract

See "Tester" above. Every case uses public headers only.

## Playtest steps

None new. The held steps P-FUNNEL-40 to 43 stay as the runway holds them. A moved death-cam start is covered by P-FUNNEL-41's "never inside a structure", now with the view ahead clear too.

## Sequencing

1. Comment-only items 1–7 and 10. Commit "Death respawn: doc fixes from the cleanup".
2. Item 8, the look-ahead in `deathCamClearStart`, with the issue link removed. Commit "Death cam: a moved start also clears its view ahead".
3. Item 9, the bounded search with the `max_terrain_mm` parameter, as decided in "Probe" round 3. The signature, every caller and the docs naming it change in this one commit, so the tree stays green. Commit "Death cam: the cleared start gathers obstacles per span".

## Open questions

None.

## Out of scope / follow-ups

- `DeathState::death_cam_posed` belongs to the shell's frame state. The orchestrator files an issue at the merge.
- A tutorial-director test fixture in `src/unbound/testing/`, if the tester reports the tutorial death case as unwritable.
- Two issue files at the merge (orchestrator): the viewmodel pop-in at the death cam's hand-off, and the terrain tone that changes with camera height.
- The prefix-pack maps' clear-start cost, if the bounded search leaves them slow: not gating, since they are outside the default rotation.
