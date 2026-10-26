# Run log: tutorial series (2026-10-26)

Next: D13, O7

Plans: `PLAN-tutorial-module.md` (Pair normal) and `PLAN-tutorial-dims.md` (Pair low) in parallel; then the planner session refines the next tutorial plans.

## Decisions taken without the developer

- D1: Committed the two ready plans to `main` before the coders started; the six draft tutorial plans stay uncommitted for the planner.
- D2: Accepted the dims coder's deviation from the plan's runner: jet is held from the tick after the jump, not on it, because a held jet takes the thrust branch in `step()` and the grounded jump never fires. Reviewer confirmed it in the code. The underlying behaviour is filed as issue 26-10-26-12 for a decision.
- D3: The reviewer's nit (`flyFromPlatform` takes the largest x where the header says the last x) is filed as issue 26-10-26-13 instead of a fix round; the two agree for every probe flown today.
- D4: No art-critic pass on the tutorial module: nothing on screen changes by design; P-MOD-14 is the human check.
- D5: The module reviewer's guideline and nit items (a leftover test include of `app:session` in `director_test`, greeting rule undocumented, a broken comment reflow, two stale comments, no test on the tutor score row) went into one issue, 26-10-26-14, instead of a fix round; verdict was mergeable with no defects.
- D6: Second batch: `PLAN-tutorial-map-east.md` (Pair normal) and `PLAN-jump-with-jet.md` (Pair low) run in parallel; `PLAN-tutorial-2d-rooms.md` waits for map-east, as its plan requires. The three plans were committed to `main` first.
- D7: Map-east review F2: the strip ended at x = 18 and left a notch and a 1 m lip before the trench at x = 24; decided from AC3 ("cliff and valley at the old x") that the old cliff runs continuously down to the trench floor at x = 24.
- D8: The jump-with-jet writeback left the old kernel identity hash in STATUS; corrected on `main`.
- D9: Map-east art critic blockers (40 m phantom wall over the trench, crater drawn under the summit's cap, summit past the map edge) and the reviewer's overclaiming leg B comments went to the coder as round 2; the terrain banks, the trench's west funnel and the rim slivers were filed instead (26-10-26-17, 26-08-03-00).
- D10: Ran the round-2 reviewer and the art critic in parallel rather than one after the other; both judged the same commit.
- D11: No art-critic pass on 2d-rooms: the scene viewer has no tutorial mode and the blocks are spawned by the director at runtime, so none of the visible changes (melee row, prompts, doorway boxes, grenade targets, team colours, one-table scoreboard) can be photographed; all of them are in P-MOD-14 instead. The map geometry only changed its name.
- D12: The 2d-rooms coder's half-staged step-4 commit (25117bb does not build alone; 6516284 completes it) stays in history; it tried an amend, which the permission classifier refused, as the orchestration rules require.

## Open points for the developer

- O1: Issue 26-10-26-12 (jump dropped when jet held): decided by the developer, "the jump should fire"; `PLAN-jump-with-jet.md` implements it.
- O2: The stale read-only `.git/config.lock` (2026-10-24 23:49, already O4 of the rubber series) is still there; every git config write fails on it, branch deletions included (harmless so far). Delete it when no git command is running.
- O3: Playtest P-MOD-14 (the whole tutorial, start to "Part 1 complete", must read exactly as before the move to the step table) and P-MOV-12 (jump and jet on one frame).
- O4: Map-east leg B: the developer first chose a gap derived from no-disc landings; the coder showed none fits (a light suit holding jet pulses on and lands without a disc anywhere from ~103 to ~221 m; best disc flights light 214.6, medium 125.9, heavy 100.0 m), so the developer chose to merge at 103 m and defer. Decision open in issue 26-10-26-15.
- O6: Playtest P-MOD-14 is now the whole new tutorial (rooms, melee, teams); P-MAP-25 is the map geometry under its new name `tutorial`.
- O5: Map-east merged on the developer's word after two rounds with one art blocker left: the trench draws covered in 3D (render-only, issue 26-10-26-16). Playtest P-MAP-25.

## Plans

### PLAN-tutorial-dims (Pair low)

`tools/course_dims` flies scripted platform, disc-jump and jet-climb manoeuvres per suit through the real `GameServer::tick()` and prints JSON. One round, tester and reviewer_low clean, three nits. Measured (`bazel run -c opt //tools/course_dims:course_dims`, byte-identical on two runs): disc-jump reach light 206.7 m, medium 106.9 m, heavy 97.7 m; jump-jet reach 101.4 / 75.3 / 81.7 m; jet climb 43.8 / 32.4 / 40.7 m. Weakest disc jump is heavy (97.7 m), weakest climb is medium (32.4 m).

```
{"suits":[{"suit":"light","disc_jump_reach_mm":206735,"disc_jump_apex_mm":12316,"disc_jump_ticks":464,"disc_plan":{"jump_tick":2,"fire_tick":0,"aim_behind_mm":500},"jump_jet_reach_mm":101437,"jump_jet_apex_mm":13470,"jet_climb_mm":43811},{"suit":"medium","disc_jump_reach_mm":106873,"disc_jump_apex_mm":7408,"disc_jump_ticks":397,"disc_plan":{"jump_tick":0,"fire_tick":0,"aim_behind_mm":1500},"jump_jet_reach_mm":75336,"jump_jet_apex_mm":9214,"jet_climb_mm":32351},{"suit":"heavy","disc_jump_reach_mm":97729,"disc_jump_apex_mm":5473,"disc_jump_ticks":462,"disc_plan":{"jump_tick":10,"fire_tick":0,"aim_behind_mm":1000},"jump_jet_reach_mm":81698,"jump_jet_apex_mm":5789,"jet_climb_mm":40668}]}
```

MERGED babafb6, 477 tests + 2 smoke.
Checklist: STATUS unchanged (tool only, no game behaviour); issues touched: 26-10-26-12, 26-10-26-13 filed with code links; PLAYTEST unchanged (nothing a human sees); KEYS unchanged; MAP touched: tools `course_dims` entry; plan deleted; worktree and branch removed; no journals.

### PLAN-tutorial-module (Pair normal)

The tutorial now lives in `src/unbound/tutorial/` with a constexpr step table driving the director; spawn-state helpers moved to `rules:spawn_state`, the virtual director seam is gone, and `main.cpp` drives the tutorial through `app::TutorialFrontEnd`. One round: tester added `steps_test`, roster cases and `tutorial_front_test` (no defects, no gaps); reviewer found the director behaviour-equivalent to the old switches, mergeable, leftovers filed. The coder also moved the just-landed `tools/course_dims` onto `rules:spawn_state`.

MERGED 8f99578, 480 tests + 2 smoke.
Checklist: STATUS touched: Tutorial bullet (trimmed to stay under 45 KB); issues touched: 26-09-06-04 closed by the coder (no dangling link), nit-26-10-17-12 item (c) removed by the coder, 26-10-26-14 filed with code links; PLAYTEST touched: P-MOD-14; KEYS unchanged (no bindings); MAP touched: dependency lines for rules and tutorial, new `tutorial` section, `rules` `spawn_state`, physics `:tutorial_course` removed, app tutorial bullet rewritten to `tutorial_front`, course_dims deps; plan deleted; worktree and branch removed; no journals.

### PLAN-jump-with-jet (Pair low)

A grounded jump now fires even when the jet is held that tick (thrust, then impulse); `k_kernel_identity_hash` re-pinned, so old replays may diverge. One round: tester added jump-gate, decide/apply and `GameServer` smoke cases, no defects; reviewer_low mergeable with two nits (missing blank line in `game_server_test.cc`, `grounded` tested twice in the jump edge); the documented "thrust, then impulse" order is untested because the plan excludes magnitudes.

MERGED fb2e270, 480 tests + 2 smoke.
Checklist: STATUS touched: movement "Jump" bullet (and trimmed the tutorial bullet to stay under 45 KB); issues: 26-10-26-12 closed by the coder, no dangling link; PLAYTEST touched: P-MOV-12; KEYS unchanged; MAP unchanged (no module change); plan deleted; worktree and branch removed; no journals.

### PLAN-tutorial-map-east (Pair normal)

The generated map `tutorial_next` (strip with the old course profile and cliff, volcano with open crater and 80 m summit cliff, trench, bowl, pillars A-D, East building) with geometry and per-suit physics tests on the baked map; `FlightPlan::jet_ticks` in course_dims. Two rounds: round 1 carried the cliff to the trench and found leg B cannot be disc-only by distance (developer: merge at 103 m, issue 26-10-26-15); round 2 fixed the phantom trench wall, the closed crater and the summit overhang but left the trench drawing covered, merged on the developer's word with issue 26-10-26-16. course_dims numbers unchanged after the jump-with-jet merge.

MERGED d6916d5, 483 tests + 2 smoke.
Checklist: STATUS touched: maps bullet (and trimmed the tutorial bullet to stay under 45 KB); issues touched: 26-10-26-13 closed by the coder, 26-10-26-15, 26-10-26-16, 26-10-26-17 filed with code links, 26-08-03-00 cross-referenced; PLAYTEST touched: P-MAP-25; KEYS unchanged; MAP touched: tutorial section names the generated map and `next_map_test`; plan deleted; worktree and branch removed; no journals. Screenshots and scene scripts in `generated/sv/tutorial-map-east/`.

### PLAN-tutorial-2d-rooms (Pair normal)

The tutorial now plays on the generated map (renamed `tutorial`, old map gone): 22 phases with a melee lesson and four doorway rooms (five blocker groups, melee-reached blocks, the last door opening on the arena), DEEP ego against a CORE boss on roam with two teams, teams and side view revealed only on completion; issue 26-10-26-14 closed. One contract-gap-only round (the scoreboard team-0 rule into `assembleFrame`'s doc, plus comment and test-name cleanups; does not count against the budget); tester added melee-reach, team, scoreboard, `{melee}` and tutor-row tests, no defects.

MERGED dfb13c9, 482 tests + 2 smoke.
Checklist: STATUS touched: Tutorial bullet and maps bullet (trimmed to stay under 45 KB); issues touched: 26-10-26-14 closed by the coder, 26-10-26-18 filed with code link, 26-10-26-15/16/17 and 26-08-03-00 paths renamed to the `tutorial` map (26-10-26-17 file and link retitled); PLAYTEST touched: P-MOD-14 rewritten for the new tutorial, P-MAP-25 renamed; KEYS touched: Tutorial section (melee step, Z at the 3D step, X only after completion, grenade at room 3); MAP touched: tutorial section (generated map, `:tutorial_map_test`); plan deleted; worktree and branch removed; no journals.
