# Run log 2026-09-30: the replay series (seven plans, then numpad loadouts)

Next: D28, O2

Unattended (developer's word, 2026-09-29: one sub-agent at a time, decide to best knowledge, record decisions for follow-up plans). Plans committed to main as `f91e912`. Sequential in the plans' own dependency order: PLAN-replay-recording (R1, High pair), PLAN-replay-playback (R2, High pair), PLAN-spectator-cameras (R3), PLAN-spectator-hud (R4), PLAN-replay-browser (R5), PLAN-live-spooling (R6, High pair), PLAN-kill-cam (R7, High pair); then PLAN-numpad-loadouts-and-flag-unearth (no dependency on the series). Starts after the suit-and-weapons series (`docs/reports/2026-09-29-suit-and-weapons-series.md`) closes with PLAN-wrist-laser.

## Decisions (D)

- D1. replay-recording fix round 1 (orchestrator): beside the four header gaps reviewer_high confirmed, three behaviour fixes ride along: a map change restates all six convergent types to the record feed so a rolled file never starts with the previous map's scoreboard (reviewer D1; the plan fed only session info); the client never records the unspawned sentinel as its viewer (no viewer record = free camera, for R2); local play `/record` answers only "local play does not record".
- D2. replay-playback fix round 1 (orchestrator): the replay thread's view-only state is really rebuilt from scratch on every publish (roster, stats, spawn markers, session reset before applying `convergentAt`), as its Doxygen promised, instead of narrowing the doc; a backward jump to the file start must not keep a later scoreboard.
- D3. spectator-cameras fix round 1 (orchestrator, planner unavailable): the plan's FreeFly ramp and FlyTo brake formulas contradicted its own promises (stop within the ramp after a boost; catch a target slower than max speed). The coder replaces them with the reviewer's proposals (per-axis rate latched when the target changes; brake cap plus the target's closing speed) and states them in the header; the plan's `sqrt(2·a·d)` bound now reads "for a stationary target". The config range of `spectator_fly_speed_mps` narrows to 5..60 to match the clamp.
- D4. spectator-cameras: merged with the reviewer's round-1 finding R1 (`FreeFly::stop()` keeps a stale latch; a too-fast restart in an edge case) filed in ISSUES instead of spending fix round 2 on it.
- D5. spectator-hud: the coder's eighth dependency rule `render:spectator_hud_geometry -> render:api` (the plan listed seven, but its own `spectatorHudHit` takes `HudState`) is accepted.
- D6. spectator-hud: a whole new HUD layout, overlap checked by arithmetic and a test only, is not merged unseen: fix round 1 adds a scene-viewer `--spectator-hud` path (layout, rows, optional playback) so the art critic judges real pictures at 720p and 1080p.
- D7. spectator-hud: the default spectator layout's score element is also drawn for a free-flying spectator (it was gated on following), since AC3 promises spectators the default layout.
- D8. spectator-hud: the art critic's round-2 fixes (badge/speed gap, flag inside the border, "+N" overflow) were checked by the orchestrator from a reshoot (`/tmp/unbound_sv/spectator-hud/r2/`) instead of a second critic run.
- D9. replay-browser: no art critic run; the orchestrator loaded the real configure panel in headless Chromium through chromedriver (throwaway harness `/tmp/unbound_sv/replay-browser/drive.py`) with a recorded dedicated-server file plus a truncated and a junk file: no JS errors, list, "(cut)", broken row, terrain preview and slider all work (`/tmp/unbound_sv/replay-browser/*.png`). The page is a plain table plus the existing minimap drawing.
- D10. kill-cam fix round 2 (orchestrator): reviewer_high's round-1 should-fix N1 ("Spawning..." stuck after a refused automatic held re-spawn, i.e. after every elimination in round-based modes) is fixed rather than filed, using the last normal round; the body-removed-without-death follow-up (held re-spawn also after a forced team move or a slice-wars round end) is accepted as the plan's own trigger.
- D11. numpad-loadouts: the plan's Keypad 1-9 loadout keys collide with R3's spectator keys (Keypad 0-6, .) and R2/R6's playback keys; unless the plan settles it, the loadout keys act only when not spectating and not in a replay or kill-cam, where the spectator/playback keys win.
- D12. numpad-loadouts: Keypad 7/8/9 (which collide with no spectator key) also stay inert while watching, so the rule is one sentence for the whole keypad; watchers still pick with the top-row digits and the funnel panel. The "Loadout X selected" notice shows only when the pick takes effect (team known, suit allowed).
- D13. playtest fixups (attended, developer asked for direct fixes without a plan): in play every key except view/playback/screen/screenshot/window keys releases a held body, including the free-fly and spectator keypad keys (camera controls only while spectating or in a kill-cam).
- D14. drop-map: `boundsLineCrossings` returns a miss for an axis-parallel rectangle line outside the other axis's range (the brief wins over the detail).
- D15. drop-map: a caller-supplied clamped slice that misses the play area keeps the slice constraint (not contained); documented.
- D16. drop-map fix round 2: circle clamps settle to a whole-mm point strictly inside (`clampToBoundsWholeMm`), so a slice through the ego always crosses the play area.
- D17. drop-map: contract-only rounds made `selectSpawn`'s circle rule and the unbounded structure push-out overshoot say what the code does.
- D18. drop-map: merged after round 2's tester pass without a third reviewer_high pass (small, fully tested change).
- D19. drop rescale: the orchestrator judged the rescale pictures itself instead of an art critic (parameter change to an already-critiqued map).
- D20. loadout-deployable-category: the orchestrator checked the loadout-menu pictures itself (one new menu row, no new art).
- D21. laser-beam-glow: rule for the fist-clip fix — the wrist beam must never enter the hand sphere for any suit, carrier and pitch -45..45 while the laser is shown; the coder moved the box on top of the fist to meet it.
- D22. laser-beam-glow: the fist-clearance promise covers only the pointed laser arm and targets at least 0.5 m from the eye (margin r/10); mid-switch, mid-swing and near targets make no promise.
- D23. laser-beam-glow: the wrist box on top of the fist is accepted against the plan's "on the forearm" (the critic's should-fix); the mount is left to the developer's playtest (PLAYTEST 915).
- D24. sidearm-models: the orchestrator judged the critic's follow-up batch (rest pose with melee current, front views) itself instead of resuming the critic; no clipping seen.
- D25. laser-ballistic-aim: merged after the contract-only round without a second reviewer_high pass (headers, includes and tests only; reviewer_high had found no defect).
- D26. laser-tilt fixup: `app:main -> pose` accepted as a direct edge (already allowed by `dependency_rules.txt`; MAP's "only through render" wording is superseded); the scene viewer's `-> pose` edge was removed instead.
- D27. laser-tilt fixup: the tilt cache's reuse tolerance is accepted, so viewers may draw an idle heavy's barrel up to ~70 mm / D apart from each other and from the fired solve.

## Open points for the developer (O)

- O1. kill-cam: the plan's "publish the held re-spawn at the moment of death" makes local play rebuild the whole local world (bots included) at the death instead of at the spawn confirm — a pacing change. Keep it, or rebuild local play only at the confirm?

## Plans

### PLAN-replay-recording (R1)
Servers, listen hosts and (by config) joined clients now record replay files: world keyframes with byte-delta chains, the spectator message stream and a restated keyframe group, with `/record`, F9, the F10 ring and a REC/SAVED label; `replay_info` summarizes a file. One fix round closed four header gaps and three behaviour edges (D1); reviewer_high mergeable. The label is unphotographed (scene viewer cannot show it; PLAYTEST 843).

MERGED `dee45bc`, `tools/run_tests.sh` 262/262 + smoke 1/1, `unused_deps.py --check` clean (496 targets), dependency graph at main's 11 render edges.

- STATUS: touched: new "Replays" subsection before Netcode.
- ISSUES: touched: new "Replay-recording leftovers".
- PLAYTEST: touched: §FC, steps 835-843.
- KEYS: touched: F9/F10 rows, `/record` line, tutorial F1–F10 inert.
- MAP: touched: new `replay` package section (the diff adds `src/unbound/replay/*.hpp`, `app/replay_label.hpp`).
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: `.handover/PLAN-replay-recording.md` folded into the leftovers; deleted with the worktree.

### PLAN-replay-playback (R2)
`./play --replay FILE` plays a recording in 3D with interpolated motion, ±400 % speed with reverse and tape-like sound, jumps, and the spectator cameras starting on the recorded viewer. One fix round (Doxygen placement, loadout screen via the config menu, view state rebuilt every publish (D2)); reviewer_high mergeable after it; the round's code diff (4 lines of logic) checked by the orchestrator instead of a second review. Nothing photographed (the scene viewer cannot load a replay).

MERGED `30e8841`, `tools/run_tests.sh` 267/267 + smoke 1/1, `unused_deps.py --check` clean (503 targets), dependency graph at main's 11 render edges.

- STATUS: touched: "Replays" subsection, playback paragraph.
- ISSUES: touched: new "Replay-playback leftovers" (incl. API drift for R4-R6).
- PLAYTEST: touched: §FD, steps 844-850.
- KEYS: touched: four `bind_replay_*` rows and the playback use of the Keypad keys.
- MAP: touched: replay `:playback`; app `session_feed.hpp`, `replay_thread.hpp`, `playback_view.hpp`.
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: none.

### PLAN-spectator-cameras (R3)
Spectators and replays now use one pure camera controller: follow in first/third/freelook, free fly, a whole-map top view with click-to-glide, team stepping, and a glide up and back when the followed player dies; F5 uses the same free fly and the renderer no longer reads input for its camera. One fix round replaced two self-contradicting plan formulas (D3); reviewer mergeable, with one small edge (D4) filed. Nothing photographed (the scene viewer has no spectator path).

MERGED `38b7f01`, `tools/run_tests.sh` 269/269 + smoke 1/1, `unused_deps.py --check` clean (507 targets), dependency graph at main's 11 render edges.

- STATUS: touched: "Replays" subsection, spectator-cameras paragraph.
- ISSUES: touched: new "Spectator-cameras leftovers".
- PLAYTEST: touched: §FE, steps 851-858.
- KEYS: touched: F5 fly keys, F6/F7 bindings, the eight new spectator rows, RMB/LMB/wheel.
- MAP: touched: ui `spectator_camera`; app `follow_camera_pose`; render `camera_pose.hpp` in `:api`.
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: none.

### PLAN-spectator-hud (R4)
Spectators and replay viewers get their own configurable HUD layout: per-team player lists with suit, vitals, weapon badge, speed and status that glide the camera to a clicked player, plus a clickable timeline, transport bar and speed dial in replays. Two fix rounds: review nits, a scene-viewer spectator path so the layout could be photographed (D6), the score for free-flying spectators (D7), then the art critic's column gap, flag placement and overflow hint (checked by the orchestrator, D8). Eighth dependency rule accepted (D5).

MERGED `04000a0`, `tools/run_tests.sh` 271/271 + smoke 1/1, `unused_deps.py --check` clean (512 targets), dependency graph at main's 11 render edges.

- STATUS: touched: new "Spectator HUD" paragraph before "HUD as data" (incl. the scene-viewer flags).
- ISSUES: touched: new "Spectator-hud leftovers"; "Replay-playback leftovers" (a) updated (`PlaybackView` moved).
- PLAYTEST: touched: §FF, steps 859-864.
- KEYS: touched: LMB on the spectator HUD.
- MAP: touched: render `spectator_row`, `spectator_hud_geometry`, `view_state.hpp` holds `PlaybackView`; ui `spectator_rows`; app `playback_view.hpp` removed.
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: none.

### PLAN-replay-browser (R5)
The configure panel lists recorded replays (newest first, broken files marked), launches one with Watch, and previews any file on a minimap with a slider and 1× play. One fix round made the slider's last frame reachable for any duration; the orchestrator verified the page in headless Chromium (D9) instead of an art-critic run. Reviewer mergeable after the round.

MERGED `86703ba`, `tools/run_tests.sh` 271/271 + smoke 1/1, `unused_deps.py --check` clean (512 targets), dependency graph at main's 11 render edges plus the new rule `serve -> replay`.

- STATUS: touched: new "Replay browser" paragraph.
- ISSUES: touched: new "Replay-browser leftovers".
- PLAYTEST: touched: §FG, steps 865-868.
- KEYS: unchanged: browser page, no binding.
- MAP: touched: serve (replays tab and routes, `serve -> replay`), replay `scanReplay`.
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: none.

### PLAN-live-spooling (R6)
A watching client or listen host can pause, rewind, slow, reverse and seek the live match from an in-memory buffer and catch back up to live, with the R4 controls and a LIVE label. reviewer_high mergeable as is; one small round restored the replay's first-iteration sounds and bounded the return-to-live step. Nothing photographed.

MERGED `d34e9a1`, `tools/run_tests.sh` 272/272 + smoke 1/1, `unused_deps.py --check` clean (514 targets), dependency graph at main's 11 render edges.

- STATUS: touched: new "Live spooling" paragraph.
- ISSUES: touched: new "Live-spooling leftovers" (incl. the R7 note on the spooled view's `local`).
- PLAYTEST: touched: §FH, steps 869-875.
- KEYS: touched: replay keys also while watching live; Home/End meaning live.
- MAP: touched: app `playback_command`, `session_feed` spool types; replay `recording_session` live buffer.
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: `.handover/PLAN-live-spooling.md` (head decision) folded into STATUS and the leftovers; not merged to main.

### PLAN-kill-cam (R7)
When another player kills you, you see the last 2 s from the killer's eyes while your next body already waits held at your spawn; SPAWN NOW (Return) releases it once the 3 s hold has run. Two fix rounds fixed main.cpp's death flow (the held body was never created on a host, K suicided the held body, loadout re-picks, duplicate countdown, a zero delay) and a stuck "Spawning..." after eliminations (D10); reviewer_high mergeable. Open point O1 (local-play rebuild timing). Nothing photographed.

MERGED `c394be9`, `tools/run_tests.sh` 274/274 + smoke 1/1, `unused_deps.py --check` clean (517 targets), dependency graph at main's 11 render edges. Kernel hash `0x20d0d299b9bcbdee`, snapshot format 55.

- STATUS: touched: new "Kill-cam" paragraph with the kernel hash; the wrist-laser hash line marked superseded.
- ISSUES: touched: new "Kill-cam leftovers"; "Live-spooling leftovers" (j) resolved.
- PLAYTEST: touched: §FI, steps 876-884.
- KEYS: touched: `bind_spawn_now` row, kill-cam input rules.
- MAP: touched: app `killcam`.
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: none.

### PLAN-numpad-loadouts-and-flag-unearth
Keypad 1-9 pick a saved loadout with an amber notice, inert while spectating, in replays and in the kill-cam (D11, D12); a floor blast near a planted flag unearths it again because the planted push now aims at the centre of mass. One small round (a self-contradicting comment, the notice only when the pick takes effect, doc wording); reviewer mergeable. Closes "Flag-blast-push leftovers" (a)/(b); PLAYTEST 802 superseded.

MERGED `fb511fc`, `tools/run_tests.sh` 275/275 + smoke 1/1, `unused_deps.py --check` clean (519 targets), dependency graph at main's 11 render edges; kernel hash unchanged.

- STATUS: touched: new "Numpad loadouts and flag unearth" paragraph.
- ISSUES: touched: new leftovers entry; "Flag-blast-push leftovers" (a)/(b) closed.
- PLAYTEST: touched: §FJ 885-889; 802 struck as superseded.
- KEYS: touched: `bind_loadout_1..9` row.
- MAP: touched: app `loadout_notice`.
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: none.

### Playtest fixups 2026-09-30 (attended)
The developer's five findings fixed directly (no plan): heavy utility-arm offset, any-key latched spawn release, spectator first-person crosshair, speed bar, flag unearth push minus threshold. One fix round (movement keys never released the hold in play). Merged `33a6adf`, 276/276 + smoke, unused_deps clean. STATUS/ISSUES/PLAYTEST §FK/KEYS/MAP touched; worktree removed.

### PLAN-drop-map (attended)
Round play areas, frustum and sphere structures and the drop map. Two fix rounds (unused-deps line, clamped-slice overshoot, inward whole-mm settle) and two contract-only rounds (D14-D17); art critic mergeable (palette notes); merged without a final reviewer pass (D18). Merged `64cc07e`, 278/278 + smoke, unused_deps clean (523), kernel hash unchanged. STATUS/ISSUES/PLAYTEST §FL/MAP touched; plan deleted; worktree removed.

### Small fix plans 2026-09-30 (attended)
PLAN-flag-unearth-cost merged `846b59e`, PLAN-ground-target-prediction `5e7433c`, PLAN-loadout-deployable-category `68e722d` (D20), drop rescale (developer request, no plan) `2252be2` (D19); each written back in its own docs commit.

### PLAN-marker-compact (attended)
The marker is a 30×30×20 cm box with a 5 cm emitter ball, no barrel; the beam and the sim ray start at the ball. No fix round; reviewer mergeable (nits), art critic mergeable after a second batch, with one should-fix (the ball's team colour is unreadable past ~5 m, filed). MERGED `ab0e66b`, 278/278 + smoke, unused_deps clean (523), kernel hash re-pinned `0xb0540d2aef9c76f1`.
- STATUS: touched: "Grapple aim help and the marker turret" (compact-marker bullet), Kill-cam hash line superseded.
- ISSUES: touched: new "Marker-compact leftovers"; Arm-aim-aids (d) squat-mast item closed.
- PLAYTEST: touched: §FP steps 912-914.
- KEYS: unchanged: no bindings.
- MAP: unchanged: no header added, moved or deleted (`deployableShieldShellBox` lives in the existing `render/entity_effects.hpp`).
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: none.

### PLAN-laser-beam-glow (attended)
Wrist and turret beams glow and start on their emitters; the wrist box moved on top of the fist so the beam no longer runs through it. One fix round (D21), one contract-only round (D22), main merged into the branch for the expected test-file conflict; reviewer and art critic mergeable, the turret core washing out to white filed. MERGED `abb8ae7`, 278/278 + smoke, unused_deps clean (523), kernel hash unchanged.
- STATUS: touched: the trajectory/marker bullet (box on the fist) and the new "Beam glow" bullet next to "Wrist laser".
- ISSUES: touched: new "Laser-beam-glow leftovers".
- PLAYTEST: touched: §FQ steps 915-918.
- KEYS: unchanged: no bindings.
- MAP: unchanged: no header added, moved or deleted (five modified).
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: none.

### PLAN-sidearm-models (attended)
Side arms are 6/5 larger (the thumper keeps 130 mm, documented exception) and the ball launcher is a truncated cone. The tester's first pass skipped three contract tests (shell guard under `src/`), which it wrote on resumption; one contract-only round (bore brief, exception lists) plus a main merge; reviewer and critic mergeable. MERGED `76c398d`, 278/278 + smoke, unused_deps clean (523), kernel hash unchanged.
- STATUS: touched: new "Side-arm models" bullet before "Weapon models".
- ISSUES: touched: new "Sidearm-models leftovers".
- PLAYTEST: touched: §FR steps 919-922.
- KEYS: unchanged: no bindings.
- MAP: unchanged: no header added, moved or deleted (five modified).
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: none.

### PLAN-laser-ballistic-aim (attended, High pair)
The heavy's large-carrier gravity weapons now solve their elevation onto the laser mark (low arc; nearest arc when out of reach); a laser on the sky fires as before. reviewer_high found no defect; one contract-only round (admitted-loadout wording, a real bound on the agent-entry test, a test fixture that had made every loadout over capacity), merged without a second pass (D25). MERGED `d9f38ea`, 279/279 + smoke, unused_deps clean (524), kernel hash unchanged.
- STATUS: touched: new "Laser ballistic aim" paragraph before "Running-target prediction".
- ISSUES: touched: new "Laser-ballistic-aim leftovers".
- PLAYTEST: touched: §FS steps 923-930.
- KEYS: unchanged: no bindings.
- MAP: touched: physics `ballistic_aim.hpp` added, `laser_ray.hpp` entry extended.
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: none.

### Laser tilt, dumb fire, crosshair (attended playtest fixup, no plan)
The large weapon tilts to its solved launch, V toggles dumb fire on the large carrier (beam off for everyone, shots along the crosshair, panel label), and the crosshair moves to the launch height. Two fix rounds (doc, blend, reuse cache, reset, owner function, panel cue; then a disallowed tools->pose edge); the critic's blocker (mortar slab in first person) proved pre-existing. MERGED `cb66e03`, 280/280 + smoke, unused_deps clean (526), kernel hash `0x29e9d7fc33027ae7`.
- STATUS: touched: "Laser ballistic aim" (fixup paragraph).
- ISSUES: touched: new "Laser-tilt fixup leftovers".
- PLAYTEST: touched: 929 superseded; §FT steps 931-934; 915 and 923 struck as confirmed earlier.
- KEYS: touched: V row (dumb fire on the large weapon).
- MAP: touched: app `ballistic_tilt`, `smallLaserPreviewOn`; physics `ballisticMark`/`ballisticLaunch`.
- Plan file: none (direct fixup).
- Worktree and branch: removed.
- Journals: none.

## Points of attention

- Seven replay plans plus one more landed in one unattended night, one agent at a time; every plan needed at least one fix round, and the defects that mattered were all in code no test reaches (thread mains, `main.cpp`): the kill-cam's held body never spawned on a host, live spooling's thread paths, R2's first-iteration sounds. Plans with thread or `main.cpp` behaviour should name a pure seam the tester can drive, or accept that the reviewer is the only check.
- Later plans in a series drift from earlier landed code (target names, header locations, key bindings). Passing the drift in each coder's brief (from ISSUES) worked; a planner pass over the queued plans after each landing would be cheaper.
- The scene viewer grew a spectator HUD path (`--spectator-hud`, `--spectator-rows`, `--playback`) because a HUD layout should not merge unseen; the configure panel was checked with a throwaway headless-Chromium harness (`/tmp/unbound_sv/replay-browser/drive.py`). A small committed tool for driving the panel headlessly would make that repeatable for the tester and the critic.
- Nothing from R2-R7 except the spectator HUD and the replay browser could be photographed; the playtest sections §FC-§FJ carry the visual checks.
- Worktree removal needed `--force` every time for an empty read-only `.vscode` file the sandbox creates in each worktree; worth adding `.vscode` to `.git/info/exclude` or the known-artifact rule.

## Series result

All eight plans landed: replay-recording `dee45bc`, replay-playback `30e8841`, spectator-cameras `38b7f01`, spectator-hud `04000a0`, replay-browser `86703ba`, live-spooling `d34e9a1`, kill-cam `c394be9`, numpad-loadouts-and-flag-unearth `fb511fc`. Main green at 275/275 + smoke. For the developer: O1 (kill-cam local-play rebuild timing), PLAYTEST §FC-§FJ (steps 835-889), and the leftovers entries per plan in ISSUES.
- Switching the session into a second worktree (EnterWorktree) while a tester runs in the first rebinds that tester's isolation and blocks every command it runs; with two branches in flight, run their testers one after the other.
- The developer's GUI saved into the repo's `configs/default.*.cfg` while playtesting with another config dir, which blocked two merges for hours; filed in ISSUES.
