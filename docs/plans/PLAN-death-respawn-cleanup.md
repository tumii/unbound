# PLAN-death-respawn-cleanup: DR-5, the death-respawn branch's leftovers

Status: draft (waiting for probe death-respawn-5-1)
Branch: feature/death-respawn
Pair: low
Backlog source: runway `PLAN-RUNWAY-death-respawn.md` on `feature/death-respawn`, section "Leftovers for the cleanup plan", plus ISSUE 26-12-20-10 and ISSUE 26-12-20-11.
Concept sources: none (cleanup; the series' concept row is the runway's)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## For the orchestrator: this plan was written on `main`

On the developer's instruction, this file was written in `main`'s checkout. Every code fact below was read from the branch head `e315376c9` with `git show feature/death-respawn:<path>`.
- Copy this file into the branch worktree `/ai/unbound/.claude/worktrees/death-respawn/docs/plans/PLAN-death-respawn-cleanup.md` and commit it there on `feature/death-respawn`.
- Delete it from `main`'s checkout. It is untracked there: do not commit it on `main`.
- Spawn the coder, tester and reviewer in that worktree, with the branch as their base, never `main`.
- Run it after DR-4b (`PLAN-death-cam-descent-orientation.md`, also written on `main`, with the same copy steps). Add DR-4b to the runway's pieces table before DR-5.
- If the branch head is past `e315376c9`, check that the files named below did not change: `git diff e315376c9 feature/death-respawn -- <paths>`.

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
  - ISSUE 26-12-20-12 (the developer's decision), and ISSUE 26-12-20-13 (decided; DR-4b implements it);
  - the runway's two open server decisions (slice-wars round end, shootout waiter refusal);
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
- `src/unbound/ui/death_zoom.hpp:47-91`: `namespace detail` holds `shortArcYaw`, `blendDeathCamPose`, `deathCamSmoothstep` and `descendDeathCamPose`. `ui/death_zoom_test.cc:347-380` (`DescendDeathCamPoseTest`) calls `ui::detail::descendDeathCamPose`.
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
6. **`descendDeathCamPose` public:** done by DR-4b (`PLAN-death-cam-descent-orientation.md`), which merges before this plan. Nothing to do here.
7. **`deathCamClearStart` `\pre`:** "`map` passes validateLayerOrder (as render3d::cameraPointClear needs) and `map.structure_grid` was built over `map.structures` as they are now (as render3d::cameraObstacles needs)."
8. **ISSUE 26-12-20-11, a moved start that faces a wall.** In `deathCamClearStart`, only when a sample was blocked:
   - Start from `t0 = min(last_blocked + step, length)`.
   - Advance `t` by `step` while `t < length` and the look-ahead point `p(t) + f × k_death_cam_view_clear_mm` is not `cameraPointClear` (same obstacles, same clearance). Here `f` is `start`'s view direction from its yaw and pitch.
   - Return `p(t)` with `start`'s yaw and pitch.
   - The obstacle box grows to hold the look-ahead points: `lo`/`hi` extended by `k_death_cam_view_clear_mm` on every axis.
   - New constant in `follow_camera_pose.hpp`: `inline constexpr double k_death_cam_view_clear_mm = 2000.0;`, documented "How far ahead of a moved death-cam start the view must be clear".
   - A start with no blocked sample is returned unchanged, as today, whatever it faces.
   - Remove the `\todo ISSUE 26-12-20-11` link; the orchestrator deletes the issue file.
9. **ISSUE 26-12-20-10, the cleared start's cost:** decided by probe `death-respawn-5-1` (section below).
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
- **Do not test:** constants (`k_death_cam_view_clear_mm`), timing values, or doc wording.

### Probe death-respawn-5-1 (ISSUE 26-12-20-10)

Pending; filled in when the probe reports.

### Blast radius

`bazel query 'rdeps(//..., T)' | wc -l` at `50a713fc4`, from the runway:

| target | dependents | what changes |
|---|---|---|
| `//src/unbound/server:game_host` | 88 | comment only |
| `//src/unbound/shell:death` | 20 | comment only |

`//src/unbound/shell:follow_camera_pose`, `funnel` and `spawn_retry`: small.

- Coder files: `game_host.hpp`, `death.hpp`, `funnel.hpp`, `spawn_retry.hpp`, `follow_camera_pose.hpp/.cpp`.
- About 30–50 coder turns.

### Derived data

None: no kernel, wire, snapshot or map change.

## Acceptance criteria

- `bazel test //...` is green on the branch. The smoke stage stays deferred (`.smoke-deferred`).
- `grep -rn "ISSUE 26-12-20-11" src` is empty, and the issue file is deleted.
- ISSUE 26-12-20-10 is closed or narrowed as the probe section says.
- `game_host.hpp`'s `resetTeamsForNewMode` reads `\pre Between ticks.`
- The tester's cases above exist in the named test files, or the hand-off names each one it could not write and why.

## Test contract

See "Tester" above. Every case uses public headers only.

## Playtest steps

None new. The held steps P-FUNNEL-40 to 43 stay as the runway holds them. A moved death-cam start is covered by P-FUNNEL-41's "never inside a structure", now with the view ahead clear too.

## Sequencing

0. Starts after DR-4b (`PLAN-death-cam-descent-orientation.md`) has merged into the branch.
1. Comment-only items 1–5, 7 and 10. Commit "Death respawn: doc fixes from the cleanup".
2. Item 8, the look-ahead in `deathCamClearStart`, with the issue link removed. Commit "Death cam: a moved start also clears its view ahead".
3. Item 9 as the probe section says.

## Open questions

None, once the probe section is filled.

## Out of scope / follow-ups

- `DeathState::death_cam_posed` belongs to the shell's frame state. The orchestrator files an issue at the merge.
- A tutorial-director test fixture in `src/unbound/testing/`, if the tester reports the tutorial death case as unwritable.
