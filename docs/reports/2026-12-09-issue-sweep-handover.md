# Issue sweep handover 2026-12-09

For the agent that continues the unattended issue sweep. The sweep works through `docs/issues/` and applies the developer's answers to the questions it raised. Everything listed here is decided. Nothing here needs another question unless an item turns out to be plan-sized or ambiguous. In that case, write `Decided: ...` with what you learned into the issue item and leave it for a plan.

## State at handover

- Merged into main:
  - pass-one fixes from both lanes: 114 issues closed, 104 partly fixed, 6 new issues filed
  - the test-suite prune (report: `docs/reports/2026-12-09-test-suite-audit.md`)
  - the bookkeeping for every developer decision: accepted and closed items removed, 39 issue files deleted, and `Decided:` written into the item for each decision still to implement
  - batch 1 of the implementation (animation), described below
- All the developer's decisions are written into the issue files. `grep -rl "Decided:" docs/issues` lists every issue with decided work still open. A `Decided:` line is binding; its details are yours where it leaves them open.
- Not done: batches 2–8 below, the small decisions that did not fit a batch, and the plan-sized decisions. The plan-sized ones wait for the planner and the developer, not for the sweep.

## How to run it

- Work in your own worktree and branch off current main. Never push. Merge into main only on the developer's go.
- Run one batch at a time in a worktree. Two bazel commands in the same worktree at once kill the server. Cap resources in the worktree's `.bazelrc.local` (the developer allows about 6 CPUs; normal development runs alongside):
  ```
  startup --host_jvm_args=-Xmx3g
  build --jobs=6 --local_resources=cpu=6 --local_resources=memory=6500
  test --local_test_jobs=4
  ```
- Per batch:
  1. Implement each decision with the smallest correct change.
  2. Add behavioural tests against the header contract. They test behaviour, not tuning values (see `docs/reports/2026-12-09-test-suite-audit.md` for what got pruned and why).
  3. Update the issue files: remove done items, and delete emptied files together with every `ISSUE <id>` link to them.
  4. Update `docs/status/<area>.md` bullets, `docs/KEYS.md` for key changes, and `docs/PLAYTEST.md` steps (`P-<AREA>-<NN>`, next free number) for anything a human should feel or see.
  5. Run the full merge gate (`tools/run_tests.sh --config=quiet` plus the three `--check` scripts) and make one commit.
  6. Get an independent read-only review, then fix every `must`.
- Give the full test run its own long timeout (it takes about 10–15 minutes at 6 CPUs). In the earlier attempt, batch 1's agent was cut off by its tool timeout mid-gate.
- Sim behaviour changes are allowed only where a decision orders them. Re-pin kernel and golden hashes then, saying why in the commit.
- Human-owned, never edit: `docs/TARGET.md`, `docs/backlog/`, `guidance/`, `docs/background/`.

## Batch 1 (animation): merged

These decisions are implemented and gated:
- 26-09-29-10: melee during a switch keeps the outgoing gun's left-hand hold until half the path.
- 26-11-17-14(a): a stale hand-follow stamp carries the offset across.
- 26-10-19-04(g): the lift clearance measure reads the runtime blend.
- 26-11-02-13: `packBodyOutsideMm` removed from the flame obstacles.

The other two decisions in this batch were written up as `Decided:` items instead, still to do: 26-11-17-13 (the light chaingun M hands jump) and 26-11-30-10 (the medium side-arm support rows).

## Batches 2–8: to implement

Decision lines verbatim, grouped by module. Find each issue by its id under `docs/issues/`; its `Decided:` line has the exact wording the developer agreed to.

### Batch 2: config / front-end (GameConfig, saves, settings menu, bindings)

- 26-07-03-00 session net knobs: only k_simulated_ping_ms becomes a run-time GameConfig field now; others stay compile-time until needed.
- 26-09-07-14(a) FOV hard limits: 10..170.
- 26-09-20-17(a) window-mode change saves only window_mode (key-level write); (c) ignore unchanged domains on save.
- 26-08-08-00 respawn_delay_s live edit: drop it from fieldAppliesLive (restart to apply).
- 26-10-31-05 screenshot key: add P as secondary in the compiled default and KEYS.md.
- 26-11-18-03(c) refresh `saved` after the window-mode fallback (uid keeps its dot); (d) shorten tab labels (e.g. 'dev').
- 26-12-06-14 personal HUD files lack queue element: one-time migration that fills an empty spectator_element_14.

### Batch 3: server / rules (GameHost, GameServer, match stats, chat commands)

- 26-08-04-11(c) duel entrant without spawn pick: server auto-selects a default spawn in the entrant's team zone.
- 26-09-15-15(b) failed /map: reply to the requester (fallback broadcast); successful /map stays session-only.
- 26-11-28-16(c) mode vote: refuse at parse time (parser consults map catalogue + rules).
- 26-11-17-10 carrier window: clear StatsMemory::last_carry on death and on capture; points and carrier_kills/assists share one carrier test.
- 26-11-17-07 refused team switch: apply the requested role only on success or when the team already matched.
- 26-09-21-13 stats never pruned: drop departed rows at the next match reset (keep for current scoreboard).
- 26-11-03-23(a) k_round_end: add the winner-detail marker like k_match_end (+ test).

### Batch 4: shell (spawn flow, kill-cam, spectator, routing, frame requests)

- 26-08-04-04(a) spawn re-pick during countdown: re-pick resets the countdown.
- 26-09-30-05(b) follow announcement: gate it while a modal has focus.
- 26-09-30-05(a) kill-cam: keep live chat visible, split Enter's meaning, M does not drop the body.
- 26-09-30-07(d) spectator awaiting dead agent: setFollowView updates the remembered view; team keys cycle from the awaited agent.
- 26-11-01-02 compact scoreboard passes presses: column-rect check in routing's map_takes_press.
- 26-10-29-21(a) match-summary highlight: switch to the spectator HUD as the kill-cam does.
- 26-10-17-05 same-frame constraint+respawn: a respawn supersedes any constraint issued earlier in the same frame.

### Batch 5: hud / loadout / info page text

- 26-09-15-01(b) event log: newest at the bottom like chat; split 'k.o.'d out' into distinct wordings (proposal: 'blew themselves up' for self-splash, 'fell off the map' for falling).
- 26-09-19-02(d) weapon-card deltas: up/down arrow before the number as the non-colour cue.
- 26-09-20-08(a) add 'cooldown 1.8 s' (keep rate at 2 decimals); (h) grenade arm line uses weapon::describe(w).display_name (and the browser mirror).
- 26-12-07-09 capture HUD banner: make the centre match banner (and round panel) a HUD element type, so a capture set can drop it.
- 26-11-03-04 mortar impact hp: model the drag-slowed hit at arming range in directHit.
- POLICY (nit, qask 120-138) applied to nit-26-11-03-05 (b): the Shock Baton / Shock payload DpP cell stays as it is and its Notes say '+ shock', matching grenadeBlastLine.

### Batch 6: replay (spool, viewer, browser, recording)

- 26-09-30-39(b) spool buffer: clear it on same-map /restart.
- 26-09-30-41(b) cleared client viewer: force a keyframe group on clear if cheap, else accept and document.
- 26-09-30-40(b) replay durations: both list and preview use the reader's start..end span.
- 26-09-30-43(b) client F9/F10 record failures: show as a local chat line.
- POLICY (residual) applied to low-26-09-30-43 (c): accept the old-map-chat / pre-key ordering, document it in the recorder header and add a reader test for records before the first key.
- POLICY (nit, qask 120-138) applied to nit-26-09-30-24 (c): reset seen_replay_saves (shell/frame_assembly.hpp) on a new recording session, or key it by a session id.

### Batch 7: maps / world (map format, compiler, map sources)

- 26-09-06-00 .ubdmap versioning: hand-bumped uint32 format version after the magic; mismatch fails with the rebake message; replace the 'unversioned' comment.
- 26-11-10-18 wedge carve: apply the tapered-box rule (only -x side moves in at sampled terrain heights, no moat).
- 26-10-11-09(a) exportMap grid offset: add a per-structure grid_offset_mm manifest key (compiler reads, exportMap writes).
- 26-09-13-09 slice_wars: add play_bounds just inside the terrain edge.
- 26-11-24-08 pagodas buried: fix (deeper/higher bases) only on hand-made postfix maps (names ending _t1/_t2, e.g. dangerous_crossing_t2); prefix maps (t2_...) come from the converter and are left to the general converter work.
- POLICY (nit, qask 120-138) applied to nit-26-11-19-02: option (1), a map-loader check rejects two touching k_layer_gap voids with overlapping spans.

### Batch 8: render + build tools (thrusters, grid fade, dead render path, SPIR-V gate, bench)

- 26-11-22-20 grid lines in high views: fade out with camera height as map select does.
- 26-11-16-04 thrusters with camera inside suit: skip roots/trunks/orbs, keep flames.
- 26-12-01-16 stale SPIR-V gate: run tools/shaders/recompile.sh --check in tools/run_tests.sh, skipped when glslc is missing (verify byte-stable output).
- 26-10-21-11 bench pinning: bench_runner pins the bench thread by default, env var opt-out.
- POLICY (nit, qask 120-138) applied to nit-26-11-07-03 (b): delete the unused per-tone band path (addTranslucentHemisphereBand, the per-tone palette, bucklerViewDomeBandAlpha and their tests) and simplify to one colour.
- POLICY (nit, qask 120-138) applied to nit-26-09-20-13 (c): hide a live marker's tube from its spectating owner in teamless mode (the spectator view is neutral).


## Small decisions not yet batched

These are decided and small, and their issues carry the `Decided:` lines. Group them into further batches the same way:

- 26-09-19-11(a): drop the legacy parseGameConfig path.
- 26-09-26-14(a): refuse a no_slice host without a 3D backend.
- 26-11-08-02: hide shootout in local play.
- 26-09-21-11(b): SIGINT/SIGTERM handler.
- 26-08-03-02(a,c): nearest open interval, gated on insideSolid. Unreachable in play.
- 26-09-30-34: dumb-fire V latch.
- 26-09-20-22(a): suit radii on the config page.
- 26-12-07-05: captures use the canonical colour scheme.
- 26-10-27-10(h,d): relax the sign gap test; unit-test the long-word branch.
- 26-10-06-03: chest-pelvis depth bound.
- 26-09-30-13: document current margins.
- 26-09-04-02(a): GUIDELINES k_snake_case line plus -Wshadow.
- The 26-09-29-07 line: sliceViewAllowedByClamp move, shell calls makeSpawnState, livePlacedCountForArm into an algorithm header.
- The 26-09-21-07 line: 26-09-23-01(b) snapshot-encoding compare; 26-09-23-02(b) relax the counts and extract the SessionInfo copy.
- Nit-policy items: 26-09-27-03(b) FlagPose leaf header, 26-09-30-16 tolerances in Doxygen, 26-09-30-17(a) shared throwable helper, 26-09-30-25(c) spectating/has_body, 26-11-17-11(d) empty the map table at resetWorld, 26-11-18-07(d) GLSL comments above fields, 26-10-12-06(c) move the shipped-file checks, 26-10-30-02(b,f) scene_viewer 3D-only error and exit-code precedence, 26-10-24-01(a) document and test the chevron overhang.

## Plan-sized decisions (not for the sweep)

These are decided in principle but change the kernel hash, the wire format or netcode, or need art judgement. They are recorded as `Decided:` in their issues and wait for the planner:

- 26-09-03-19 grenade/melee equip slot (E/F direct, slot key equips, HUD frames arm row)
- 26-09-07-19(b) presentation-only side-view aim field (wire)
- 26-09-20-10 melee down hit: impulse projected onto the ground plane (sim/kernel)
- 26-09-23-03 crash credit via per-flight knock-back source
- 26-09-26-10(a,b) late-action ordering across kinds and fallbacks carrying action data (netcode)
- 26-09-26-13 chaingun spin state on the authored action (netcode)
- 26-09-28-09 sim presentation flag 'ski held and grounded at end of tick' (wire + kernel hash)
- 26-09-28-24(1,2,4) late fire switch gating, spin held at 0 while switching, cooldown spacing in takeFire/takeMelee (sim)
- 26-09-29-08(b) owner-collision grace until the round clears the capsule (sim)
- 26-09-30-08(a) re-clamp after structure push-outs (sim)
- 26-09-30-31(a) inferHeldControls reconstructs a jetting agent's keys from jet_thrust_dir (sim-side solver)
- 26-09-30-32(b) ballistic out-of-reach pick counts only flight above the floor (sim-side solver, kernel hash may move)
- 26-10-01-06 refused placement: sim refusal event + HUD toast + deny sound
- 26-10-01-07(c,f) ski lock sign follows velocity above k_ski_min_speed; damp into-wall velocity; re-baseline replay/golden tests
- 26-10-10-03(a) heavy jet+back matches light/medium, then judge pictures (art)
- 26-10-19-13(a) back-date late impulses (netcode)
- 26-10-28-03 QuickJS hermetic cc_binary tool; 26-09-13-12 editor checks on it
- 26-11-05-06 only an admitted jump sets the cooldown (kernel hash re-pin)
- 26-11-18-15 walking suit steps over curved faces under step height (classifyLedgeContact)
- 26-11-28-13 deployable box tested against walls/floors (via a plan)
- 26-12-07-03 fatal wall impact: zero the normal velocity, damped tangential slide (sim)
- 26-12-08-08 throw point/tick in FlagState (wire)
- 26-12-08-10 lift the blast cover-query centre off the bearing face (needs the normal on Explosion)
- 26-12-08-14 cover-scale every shockwave push via blastCoverage, after a playtest
- nit 26-10-01-19 integer squared-distance placement comparisons (planned determinism change)

## Deferred from pass one (medium risk, not attempted)

These issues are still open as they stand. Do them in their own branch with review, or hand them to the planner:
- `docs/issues/low-26-09-03-08-render-include-dep-hygiene.md`
- `docs/issues/low-26-09-03-09-rename-render3d-namespace.md`
- `docs/issues/low-26-09-20-06-app-input-handling-fixes.md`
- `docs/issues/low-26-09-30-08-slice-clamp-handling.md`
- `docs/issues/low-26-10-11-05-killcam-fatal-shot-search-residuals.md`
- `docs/issues/low-26-11-28-02-steady-pitch-table-stale.md`
- `docs/issues/nit-26-11-03-22-overcharge-refund-leftovers.md`

## Open points for the developer

These are not for the follow-up agent to decide; raise them with the developer:
- The test prune dropped the 150 ms tube-switch budget assertion. The developer should confirm it was only a tuning value.
- The prune converted some exact values into bounds; the developer should confirm each bound: substep cap 64, mine landing 50/60 m/s, 512 skybox face, and the merged serialization weapon round-trip.
- About 65 "call twice, compare" determinism tests need a policy. They are listed in the test audit report.
- Some backlog drafts link issues that are now closed. These are human-owned files, and `check_docs_refs` does not scan them:
  - `docs/backlog/FIX-verify-map-editor-js.md` links 26-09-12-02.
  - `docs/backlog/clear-arm-ready-paths.md` links 26-09-29-11 and 26-10-13-02.
- 26-09-29-10 (melee during a switch), a side effect to confirm: the left hand leaves the outgoing gun at half the switch (75 ms). A swing is past its grab phase after 25 ms. So for a swing pressed in the first third of a switch, the "melee grab" never plays, and the hand cuts from the gun grip straight into the arc. The header and the playtest step say so. If the developer wants the grab to always play, that is a follow-up change.
- Questions marked as art calls are still open in their issues. The developer decides those from pictures.
