# Run log 2026-10-11: killcam, misc playtest findings, skatepark chain

Next: D4, O2

Plans in this run (all developer-approved 2026-10-11): PLAN-killcam-slowmo, PLAN-misc-playtest-findings, and the skatepark chain in order PLAN-tapered-box (T1), PLAN-structure-cuts (T2), PLAN-pipe-slope-bend (T3, High pair), PLAN-region-style (T4), PLAN-skatepark-map (T5).
Out of scope by the developer's word: PLAN-armor-refit and its `.handover/armor-handover.md` (waits for the developer and the planner).

## Decisions (D)

- D1 (PLAN-killcam-slowmo, reviewer finding 2): K1 reads "the fatal round". On a joiner, game events arrive in snapshot-period batches after the kill match event, so the fatal round's end is recorded up to one batch period after the death. `fatalShotTime` accepts end events up to that slack after the death; the shot time stays at or before the death.
- D2 (PLAN-killcam-slowmo): to honour D1, a pending `k_killed` kill-cam now waits until the buffer head passes death + 50 ms before it starts (inside the shell's 300 ms start grace). A skip or interact request during that wait is a no-op; accepted as is.
- D3 (PLAN-misc-playtest-findings): no art critic. The visible parts are the visibility gate of the existing Player Debug window (the scene viewer forces it by flag, so pictures would not change) and a 1 m earlier flag reach (a timing a still cannot judge); both are playtest steps.

## Open points (O)

- O1: no `docs/reports/` file records a debt-critic run. One is offered for the next attended session.

## Plans

### PLAN-killcam-slowmo
An un-interacted kill-cam now eases from 100 % to 25 % over the second before the fatal shot, holds 25 % to the death and is back to 100 % 250 ms later; the shot is found in the live buffer by the fatal round's id and weapon. One fix round: the weapon filter on the fire match, the joiner round-end slack (D1, D2), doc nits. Residuals of the slack filed as issue 26-10-11-05.
MERGED bb7e585, 359 targets + smoke green.
- STATUS: touched "Replay, spectating, kill-cam" (Kill-cam bullet); trimmed the HUD types list and the body.hpp detail (both in headers) to stay under 45 KiB.
- issues: touched, filed low-26-10-11-05 (link at `fatalShotTime`); none closed.
- PLAYTEST: touched, P-REP-12, P-REP-13.
- KEYS: unchanged, no bindings.
- MAP: unchanged, no header added, moved or deleted.
- plan: deleted. Worktree and branch: removed. Journals: none.

### PLAN-misc-playtest-findings
Dash costs 500/1300/3200 give the light two half-pool dashes and the medium 13/20 (kernel hash re-pinned), the chaingun fire is a falling sine thump, the Player Debug window follows F3, and the flag reach lead is 3 m. No fix round; the reviewer's contract gap on velocity quantisation (pre-existing) and three comment nits are filed.
MERGED 44f4750, 359 targets + smoke green.
- STATUS: touched "Simulation core" (kernel hash, which was stale), "Movement" (dash cost), "Suits and loadouts" (dash share invariant).
- issues: touched, filed low-26-10-11-06 (link at `PlayerState::velocity`) and nit-26-10-11-07 (link at the F3 handler); low-26-10-03-06 now names 500,1300,3200.
- PLAYTEST: touched, P-MOV-11 rewritten, P-MOV-12 folded into it, P-AUD-11, P-HUD-12, P-ARM-20.
- KEYS: touched, F3 row names the Player Debug window.
- MAP: unchanged, no header added, moved or deleted.
- plan: deleted. Worktree and branch: removed. Journals: none.

### PLAN-tapered-box (T1)
Boxes take per-side top insets (`top_inset_mm` / `top_scale`): containment, collision, footprint, spawn top, 3D mesh, 2D slice, bake mirroring and the editor plan view agree on one convex solid, and plain boxes are unchanged (kernel hash untouched). DC T2's flagstand bases taper to 0.9, with team 1's ground-relative walls re-seated in z, a justified deviation from the plan's "keep z". One header-only round closed the confirmed contract gap on mirroring and added the `half_z > 0` precondition; it did not count against the budget. Art critic: mergeable, no blockers. Taste for the developer: both towers are plain grey grid boxes with no team landmark, and the first-person weapon covers about the lower-right quarter of the frame.
MERGED f082d93, 360 targets + smoke green.
- STATUS: touched "Simulation core" (Structures bullet).
- issues: touched, filed low-26-10-11-08 (link at `fillSlicePolygon`); none closed.
- PLAYTEST: touched, P-MAP-13, P-MAP-14.
- KEYS: unchanged, no bindings.
- MAP: touched, world gains `box_section.hpp` and `:structure_reflect`.
- plan: deleted. Worktree and branch: removed. Journals: none.

