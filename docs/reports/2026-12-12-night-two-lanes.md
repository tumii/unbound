# Unattended run 2026-12-12: two lanes (perf, playtest automation)

Next: D9, O7

Lanes: perf plans from planner-12-12-perf; playtest-automation plans from planner-12-12.
Each planner is pinged when one of its plans merges or runs into trouble.

## Decisions (D)
- D1: Merged PLAN-arc-overlap-early-out although it is not bit-identical in one degenerate case (capsule axis on a pipe's axis line, short of the band): the old solve's fallback reported a hit against the axis point, the pre-test now reports a miss. That spurious hit is the likely cause of ISSUE 26-12-11-63, so the change is taken as a fix; the issue stays open until its repro is re-run (scene_trace wrote no trace from this session).
- D2: Committed the planners' ready plans and the two runway files they cite (PLAN-RUNWAY-perf, the playtest-automation runway edit) on main so coders' worktrees hold them; ran PLAN-scene-bench-frames and PLAN-pa7a-perf-gate first, since PLAN-perf-gate waits on both.
- D3: Wrote the CPU perf gate run rule into ORCHESTRATION.md (check dev on main after a merge touching src/ or unbound/, own slot; exit 1 is the next task; deliberate cost moves re-record dev) and recorded the first dev baseline right after the merge, before the next coders started.
- D4: On the developer's word, advent learning-video plans take priority on any free lane. PLAN-advent-08-keys started at once although the dev-dgpu render baseline was recording; that baseline is re-recorded in the next quiet slot.

- D5: PLAN-moving-render-bench's scene snippet staggers disc fire by 175 ms while its text and test contract require every action time on the 10 ms grid; the coder was told to use 180 ms, keeping the stagger.
- D6: Held PLAN-advent-08-throw before merge on an art-critic blocker (c1d_tp never shows the flag landing) and a should-fix (c1b_tp crops the Clear under the key caps). Both of the plan's fallbacks would worsen the framing and the plan forbids invented numbers, so the geometry went back to planner-12-12; one fix round on the same branch follows the revised plan.
- D7: Authorised PLAN-advent-08-throw's own c1d_tp fallback (eye z 155000, look z 128000) although its written trigger (landing hidden) did not fire: with the revised geometry the landing reads but the upper door is cut by the top edge and the arc peak is off-frame; the fallback numbers are the planner's, not invented.
- D8: Held PLAN-advent-08-flag before merge after two fix rounds: c3c still hides the shooter behind the building slab with both of the plan's fallbacks applied (6 m back, z +8000). The geometry went back to planner-12-12 instead of a tie-breaker, since coder and reviewer do not disagree. Root cause: the plan's bearing budget took the track fov as vertical (44.9°) where it is horizontal (35° at 1536x1080).
## Open points (O)
- O1: Re-run ISSUE 26-12-11-63's repro (`scene_replay --map ubdev_rolling_hills --spawn-xy -300000,601000,152500`) and close it if the body falls; the reviewer reads the arc change as fixing it.
- O2: The CPU perf gate (`perf_gate.py check dev`) has not yet run after the look-ahead merge; it waits for a slot with no coder building and is logged here when it runs.
- O3: (answered) PLAN-advent-08-keys was held as out-of-lane; the developer then gave advent learning-video plans priority on any lane (D4).

- O4: The moving render scenes are far over the iGPU frame targets at 1920x1080: `core16_moving` (mesh) 12.46 ms mean against 6.94 ms, `core16_moving_body` (body) 8.58 ms against 2.78 ms (dGPU: 4.65 and 3.08 ms). The perf lane now has its measured gap.
- O5: (answered, merged) PLAN-advent-08-throw waited for new s1d_tp and s1b_tp camera geometry from the planner (branch worktree-agent-a25f0a4cedffa669d kept; scripts, checks and six captures are good).
- O6: (answered, merged) PLAN-advent-08-flag waited for new s3c camera geometry from the planner (branch worktree-agent-a52fca056bebb8e9a kept; everything else on it passes).
## Plans
- PLAN-arc-overlap-early-out (perf lane): an exact annulus pre-test skips the arc solve for capsules that cannot reach a pipe's band. Firefight bench: sim.projectiles 1555 -> 492 us mean (0.32x, gate 0.6x), sim.step_world -68 %, no regressed row. Review mergeable after D1; contract gaps filed as ISSUE 26-12-13-01, the end-face gap was already ISSUE 26-10-11-10.
  MERGED e0946d7, 1039 unit + 22 smoke.
  Checklist: STATUS unchanged (cost only, no behaviour bullet holds the pre-test); issues touched (26-12-13-01 filed and linked, 26-12-11-63 and 26-10-11-10 annotated); PLAYTEST unchanged (no visible change); KEYS unchanged; MAP unchanged (no header added or moved); plan deleted; worktree and branch removed; journals none.
- PLAN-scene-bench-frames (perf lane): scene_viewer `--bench-frames N` renders timed synchronous GPU frames (`UNBOUND_GPU_SYNC`, `render.gpu_wait`) and writes a bench capture; the GPU device is printed at start. GPU run at merge on the RX 7700 XT: 300 frames, gpu_wait present, flat map 447 us mean. Review mergeable; its two notes filed as ISSUE 26-12-13-02 (bench view direction) and 26-12-13-03 (empty free-camera bench).
  MERGED faa232d, 1039 unit + 22 smoke.
  Checklist: STATUS unchanged (tooling lives in status/maps.md); status/maps.md touched (profiling and bench bullet); issues touched (26-12-13-02, -03 filed and linked); PLAYTEST unchanged; KEYS unchanged; MAP unchanged (no module added; new symbols in existing headers); plan deleted; worktree and branch removed; journals none.
- PLAN-pa7a-perf-gate (playtest-automation lane): `tools/bench/perf_gate.py check|record <machine>` over stored per-machine CPU baselines, `compare.py --stats mean`. One fix round (docstring gap, invalid baseline JSON exits 2, --keep created late); record x then check x passed end to end; dev baseline recorded and committed.
  MERGED 847d564, 1040 unit + 22 smoke.
  Checklist: STATUS unchanged; status/maps.md touched (gate in the bench bullet); ORCHESTRATION touched (gate run rule); issues unchanged (remaining nits: unused test parameter, summary.json shape unchecked); PLAYTEST unchanged; KEYS unchanged; MAP unchanged (tools/bench already listed); plan deleted; worktree and branch removed; journals none.
- PLAN-lookahead-explosive-rounds (perf lane): the listen host's explosion-sound look-ahead steps a copy of the world without small non-exploding rounds; the caller's world is untouched. Review mergeable; nits in summary only (the strike test's guard also accepts a bullet gone for another reason; the header's "most of a firefight's step" is an unmeasured cost claim). The plan's probe timings predate the arc pre-test and were not re-measured.
  MERGED 497e35d, 1040 unit + 22 smoke.
  Checklist: STATUS unchanged (no bullet describes the look-ahead); issues unchanged; PLAYTEST unchanged (no audible change intended); KEYS unchanged; MAP unchanged; plan deleted; worktree and branch removed; journals none.
- PLAN-perf-gate (perf lane): `perf_gate.py --render dgpu|igpu` over nine GPU scenes with per-GPU baselines, and `tools/profile.sh` records user-space cycles only. One fix round (wrong-GPU message names its baseline; a run without a device line refuses with exit 3, documented); AC2 run by the orchestrator (exit 3, no /dev/dri). Render baselines recorded in a quiet slot (dgpu re-recorded after the first run overlapped coder builds), `check dev --render igpu` PASS on 9 scenes; P-PERF-09 to -11 retired, P-PERF-12 cut to its visual criteria; GPU run rule added to ORCHESTRATION.
  MERGED 36fb7f1, 1040 unit + 22 smoke.
- PLAN-pa8-two-process-smoke (playtest-automation lane): three `sh_test`s run the real binary as `--serve` and 2D offscreen clients; 12/12 parallel runs green in review; the coder needed `stdbuf` line buffering, which the plan had not named. Five PLAYTEST steps cut as the plan listed; ISSUE 26-09-30-42 narrowed to the replay map path.
  MERGED 64a76ea, 1043 unit + 22 smoke.
  Checklist: STATUS unchanged; status/network.md touched (two-process smoke bullet); issues touched (26-09-30-42 narrowed, code link reworded); PLAYTEST touched (P-NET-49, -46, -42, P-SHELL-10, P-REP-03); KEYS unchanged; MAP unchanged (tests/ only); plan deleted; worktree and branch removed; journals none.
- PLAN-advent-08-compose (advent, priority): lesson videos gain pointers, attention boxes, design-note cards and a coda; reviewer and art critic both mergeable; one tests-only fix round by the tester (inline comments, internal constants), no second review. Critic should-fix items filed as issues (box contrast, pointer reach), plus the unreachable baseline-500 rule.
  MERGED db3c2ba, 1043 unit + 22 smoke.
  Checklist: STATUS unchanged; status/presentation.md touched (lesson bullet); issues touched (26-12-13-04, -05, -06 filed and linked); PLAYTEST touched (P-REP-76 added); KEYS unchanged; MAP unchanged (no header changes); plan deleted; worktree and branch removed; journals none.
- PLAN-advent-08-keys (advent, priority): the weapons HUD's arm-row cap lights while the arm key is held; tester widened `sameKeyLevels` to the new field and narrowed one existing test; reviewer_low and art critic mergeable, no rounds. Critic's pre-existing finds (disc launcher slab, pistol over the HUD) are already ISSUE 26-09-28-03 (e) and (d).
  MERGED 2a2cbc6, 1043 unit + 22 smoke.
  Checklist: STATUS unchanged; status/network.md touched (replay keymap bullet); issues unchanged (pre-existing already filed); PLAYTEST unchanged (plan: none); KEYS unchanged (no binding change); MAP unchanged (no new header); plan deleted; worktree and branch removed; journals none.
- PLAN-moving-render-bench (perf lane): `scene_viewer --bench-from <ms>` times one render per tick of a moving scene; the render gate gains `core16_moving` and `core16_moving_body`. Two fix rounds: the plan's 175 ms disc stagger broke its own 10 ms grid rule (D5), then comments only (a probe citation, a split message line, a wrap), read by the orchestrator without a second review. Baselines dev-igpu and dev-dgpu re-recorded with 11 scenes outside the sandbox.
  MERGED 1066543, 1043 unit + 22 smoke.
  Checklist: STATUS unchanged; status/maps.md touched (profiling bullet: --bench-from, moving scenes); issues unchanged; PLAYTEST touched (P-PERF-16); KEYS unchanged; MAP unchanged (no new header); plan deleted; worktree and branch removed; journals none. The runway's P2c mark is the planner's (its runway file has uncommitted planner edits).
- PLAN-bloom-cost (perf lane, Pair high): the bloom chain starts at a quarter of the window with 5 levels. reviewer_high and the art critic (8 before/after pairs, mean pixel difference under 0.25/255) both mergeable; one comment-only round for a stale downsample-shader comment. On the iGPU, render.gpu_wait drops 17.7 % on `empty` (3231 µs, bound 3400) and 10.7 % on `core16_moving_body` (5906 µs, bound 6150); all 11 scenes pass. Baselines re-recorded after the merge.
  MERGED d72fd65, 1043 unit + 22 smoke.
  Checklist: STATUS unchanged; status unchanged (the plan names no status change); issues touched (26-12-13-07 explosion dome aliasing, pre-existing; nameplate piles and pack blocks already filed); PLAYTEST touched (P-PERF-17); KEYS unchanged; MAP unchanged; plan deleted; worktree and branch removed; journals none.

### PLAN-advent-08-throw
Video 08 point 1: four replay scenes on dangerous_crossing_t1 with fifteen trace checks and eight captures, measured in `08/SCENES.md`. Two art rounds reframed `c1b_tp` and `c1d_tp` with the planner's new geometry, the second with the plan's own `c1d_tp` fallback (D7); I judged the final reshoot myself.
MERGED 4462976 (22 tests, gate green).
Checklist: STATUS unchanged (summary holds); status/presentation touched (video 08 footage); issues unchanged (none found); PLAYTEST touched (P-REP-77); KEYS unchanged; MAP unchanged (no headers); plan deleted; worktree and branch removed; no journals.

### PLAN-advent-08-flag
Video 08 point 2 and scene 3c: a `--shield`/`shield=` scene key that closes the regen gate at placement, four replay scenes with fifteen trace checks and a no-grab check, and six captures measured in `08/SCENES.md`. Fix round 1 moved c2b and c3c 6 m back and pinned the shield tests to the 3 s the header promises; round 2 raised c3c; the planner then replaced the c3c geometry (D8), and I judged that reshoot myself.
MERGED 6994fe7 (1043 unit, 22 smoke, gate green).
Checklist: STATUS unchanged (summary holds); status/network touched (shield key), status/presentation touched (video 08 point 2); issues touched (26-12-13-08 arm row label, link in hud.cpp); PLAYTEST touched (P-REP-78); KEYS unchanged; MAP unchanged (no header added or moved); plan deleted; worktree and branch removed; no journals.

## Points of attention
- Track `fov` is horizontal (`src/unbound/render/fov.hpp`): at fov 70 and 1536x1080 the horizontal half-angle is 35°. A plan that budgets bearings with the vertical reading puts subjects past the frame edge.
- Capture scripts call `./play`, a git-ignored symlink in the main checkout: a worktree has none, so a capture run there fails with exit 127 until `ln -s bazel-bin/src/unbound/app/main play` and a build of `//src/unbound/app:main`.
