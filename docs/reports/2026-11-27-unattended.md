# Unattended run 2026-11-27

Next: D10, O5

Lanes: lane 1 runs PLAN-handover-large-hang, then the sidearm series (planner-11-27, runway `docs/plans/PLAN-RUNWAY-sidearms.md`). Lane 2 runs PLAN-screen-space-outlines (art-ultra), then PLAN-crease-outline-removal, then small plans from `docs/backlog/playtest-findings-11-25.md` (planner-27-aux).

## Decisions

- D1: The ready sidearm and outline plans and the sidearm runway were committed on main as written by the planners, so that worktrees see them.
- D2: The planners talk back through `Status: ready` and a `## For the orchestrator` section (in the runway for lane 1, in the plan for lane 2).

- D3: handover-large-hang round 1 changed only comments and scene scripts; the tester was not rerun, and the orchestrator checked the re-shot rig_a and rig_d frames itself instead of a second critic run.
- D4: screen-space-outlines step 6 edits two issue files instead of deleting them, as the plan asked; kept (issues are orchestrator-owned).
- D5: the planner's request to file the stale heavy steady pitch table became ISSUE 26-11-28-02.
- D6: screen-space-outlines merged with the critic's should-fix items (crack pixels, dashed centimetre steps, dotted small rings) and the reviewer's false concave-sign sentence filed as ISSUE 26-11-28-03 and 26-11-28-04 instead of a second fix round; the plan's "line on the nearer surface" and "line where arches meet piers" were superseded by the coder's inner-corner rule and the tangent springing, and the status doc and P-REN-134 state the rule as built.
- D7: sidearm-pistol-numbers round 1 changed one Doxygen sentence (the side-arm draw as `slot_switch_duration / k_sidearm_switch_divisor`) and one test comment; the tester was not rerun, since the loadout tests already pin that relation.
- D8: the revolver branch gave the revolver its own dark yellow (`Color{200, 160, 30, 255}`) because the info-page build refuses three graphed weapons sharing one colour in one column; kept as interim, and the final colour is left to SA-1c (magazine colour per weapon), noted in the runway for the planner.
- D9: `collision_performance_test` failed after the deploy-drop merge (13-18 ms against a 10 ms budget) at load averages of 22-31 while the SA-1c coder built; the identical tree measured 4.8 ms minutes earlier, so the merge stands and the test is rerun once the machine is quiet.

## Open points
- O1: worktrees `agent-a68596cb99723cfea` (uncommitted `app/match_hud_view.*` edits) and `agent-a90de8ab71446d9f4` (uncommitted `maps/tools/ta_to_source.py` edit and two `ta_fit*_probe.py` scripts) were kept, not removed: their work is on no branch. Keep or discard?
- O2: taste items from the art critic on the heavy: from behind, the mortar and an arm-slot railgun stand as two upright slabs either side of the head and crowd the chase camera; folded into P-ARM-71.
- O3: art critic taste on the pistol HUD: the 720p pips alternate 5 and 6 px wide, and the grey reload fill is the panel's lowest-contrast state with no other reload cue; folded into P-WPN-84.
- O4: the planner decided that a deployable placed in flight appears on the floor at once rather than visibly falling; a visible fall would need a live centre, gravity step, snapshot bump and both renderers (P-MOD-84).

## Plans

- PLAN-handover-large-hang: both heavy weapon arms hang straight back (90/90), the heavy's tube switches clear the stowed and hanging large guns, and the new `measureTubeArmGun` records the arm-slot gun (heavy clear except a 15 mm impaler graze). Light and medium arm-slot clashes filed as ISSUE 26-11-28-01. MERGED b9dbdbc, 841 unit + 15 smoke.
  Checklist: STATUS unchanged (summary still holds); status/animation touched (tube arms clearances); issues touched (26-11-28-01 new, 26-10-19-02 (a) and 26-09-15-06 (d) updated); PLAYTEST touched (P-ARM-71, P-ARM-70 known list); KEYS unchanged (no binding); MAP unchanged (no header added or moved); plan deleted; worktree and branch removed; journal deleted.
- PLAN-screen-space-outlines: structure outlines come from a screen-space edge test on a position and smooth-normal prepass; coplanar joins, faceting and terrain contact draw nothing, inner corners draw one unbroken line (fixed in round 1 after the critic's blocker), cracks up to one line width are suppressed. MERGED 197b470, 843 unit + 15 smoke (main merged into the branch first, green there too).
  Checklist: STATUS unchanged (summary holds); status/presentation touched (structure outlines); issues touched (26-11-28-03, 26-11-28-04 new; 26-09-13-02 (a) wording; 26-11-25-08, 26-11-03-26 closed by the coder); PLAYTEST touched (P-REN-134, P-MAP-18 known list); KEYS unchanged (no binding); MAP touched (`:structure_outline`); plan deleted; worktree and branch removed; no journal.
- PLAN-crease-outline-removal: the CPU crease-edge outline machinery is deleted (vertex 48 bytes); `buildStructureMesh` loses its quadratic suppression pass, so `structure_mesh_test` moves from smoke to the unit stage. No visible change, so no critic ran. MERGED e097e6a, 844 unit + 14 smoke.
  Checklist: STATUS unchanged; status/simulation touched (capsule wording); issues touched (26-11-10-17, 26-11-24-21, 26-11-24-09 closed by the coder; 26-10-11-09 relinked at `exportMap`); PLAYTEST unchanged (nothing to confirm); KEYS unchanged; MAP unchanged (no header added or moved); plan deleted; worktree and branch removed; no journal.
- PLAN-sidearm-pistol-numbers (SA-1a): the light pistol is automatic on the chaingun S bullet, yield and cadence, 16 rounds and a 650 ms reload, kept on a side-arm sustained-rate target; side-arm draws take a third of the suit's switch (50 ms); HUD row 16 pips. Kernel hash 0x1335b2af8fe7ef6 -> 0xd035525635c90957, snapshot 82. MERGED d01bf86, 844 unit + 14 smoke.
  Checklist: STATUS touched (kernel hash); status/combat touched (pistol, side-arm draw); issues touched (26-11-08-01 measurement note); PLAYTEST touched (P-WPN-84); KEYS unchanged; MAP unchanged; plan deleted; worktree and branch removed; no journal.
- PLAN-match-winner-ego: `k_match_end`/`k_map_end` mark a named winner (`k_verdict_detail_winner`), `MatchSummary::winner_agent` is optional on the wire (presence byte), and a teamless `k_kills` match names its banked leader at the time limit, so the host can win. No art critic (only which existing banner text shows). MERGED 4f1f199, 844 unit + 14 smoke (main merged into the branch first). Reviewer nits (two stale test names, the class-level "0 reads as none" sentence) folded into ISSUE 26-11-03-23.
  Checklist: STATUS unchanged; status/modes touched (verdicts); issues touched (26-11-03-23 narrowed, relinked at `finishRound`); PLAYTEST touched (P-MOD-81); KEYS unchanged; MAP unchanged; plan deleted; worktree and branch removed; no journal.
- PLAN-go-live-reset: going live from warmup clears deployables before resetting flags and zeroes every scoreboard stats row; a hosted smoke shows a warmup mine gone and its owner's pouch full. MERGED b05f479, 845 unit + 14 smoke (main merged in first; `match.cpp` auto-merged). Reviewer note: the round-based world-state check is only an edit-order test; the tester found a slice-wars go-live with a defended front unreachable in play.
  Checklist: STATUS unchanged; status/modes touched (go-live); issues touched (26-11-05-11 closed by the coder); PLAYTEST touched (P-MOD-82, P-MOD-56 known line removed); KEYS unchanged; MAP unchanged; plan deleted; worktree and branch removed; no journal.
- PLAN-spot-points: every spot pays its spot points in every team mode (capper spot or other spot, live only), on the Tab SCORE and the summary Score. MERGED 94ff614, 845 unit + 14 smoke. A host-level smoke through `GameHost::scores()` could not be built (loopback match stayed in intermission); filed with the unstated laser-release rule as ISSUE 26-11-28-05.
  Checklist: STATUS unchanged; status/modes and status/network touched (spots); issues touched (26-11-28-05 new); PLAYTEST touched (P-MOD-83); KEYS unchanged; MAP unchanged; plan deleted; worktree and branch removed; no journal.
- PLAN-sidearm-revolver (SA-1b): a semi-automatic six-round revolver side arm (yield 64, 150 ms, 500 ms reload) right after the pistol, the left hand busy during its reload, a tutorial booth, hold residuals extended. Snapshot 83; kernel 0xd035525635c90957 -> 0x08345f536fe6cfdc, ski-lock 0xcef4d0dd6fe95af2 -> 0x5faaea0cce47baee. MERGED de707da, 846 unit + 14 smoke (main merged in first). Interim own colour (D8), settled by the planner in SA-1c.
  Checklist: STATUS touched (versions); status/combat touched (revolver); issues unchanged (none filed: the open colour and pistol geometry are planned work); PLAYTEST touched (P-WPN-85); KEYS unchanged; MAP unchanged; plan deleted; worktree and branch removed; no journal.
- PLAN-deploy-drop: a deployable whose downward cast misses lands on the highest floor or structure top below the spot. MERGED 88e75b9, 847 unit + 13 of 14 smoke: `collision_performance_test` red under load (D9). Allowlist conflict with the revolver resolved by keeping both lines.
  Checklist: STATUS unchanged; status/combat touched (placement); issues unchanged; PLAYTEST touched (P-MOD-84); KEYS unchanged; MAP unchanged; plan deleted; worktree and branch removed; no journal.

## Points of attention
