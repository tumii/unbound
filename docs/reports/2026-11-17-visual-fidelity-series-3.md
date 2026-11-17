# Visual fidelity series, run 3 (2026-11-17)

Next: D5, O3

Lane: continues docs/plans/PLAN-RUNWAY-visual-fidelity.md, plans run one after another; runs alongside the role lane (docs/reports/2026-11-17-role-series.md).

## Decisions (taken without the developer)

- D4: on the instruction to run ready plans unattended, I opened a second lane beside the visual one for ready plans outside the role lane: look-neck-hip-mechanism (then joint-limits-neck), blast-yield-rename, then spawn-zone-tint and buckler-emitter (both `art-ultra`). The blast-yield coder's final report was refused by the harness; I briefed the tester from its branch (one commit, clean tree) instead of resuming it.

- D3: PLAN-hand-follow merged with the reviewer's cost fix done my way: a switch stamp older than the follower's window is not followed across (bounds the catch-up cost whatever the stamp's age). The reviewer showed this pops the hand on that rare path (a refused predicted switch reconciled to an old stamp); filed as ISSUE 26-11-17-14 (a) rather than spending a third round. The critic's "hand does not chase the gun's jump behind the hip" was read as the plan intends (the hand goes to its next hold).

- D2: PLAN-second-stow-gun merged with the art critic's one blocker filed, not fixed: the two stowing guns interpenetrate for about 20 ms just after the third switch (ISSUE 26-11-17-12 a). It replaces the old pop onto the stow, and avoiding it needs new geometry the plan excludes. Reopen if you want it held.

- D1: the visual lane runs the ready plans in the runway's listed order: flight-seated-pose, second-stow-gun, hand-follow, tasset-rear-trim.

## Open points (for the developer)

- O2: the rename is done; the item in `docs/backlog/ZZZ-housekeeping.md` (line 11) that asked for it is yours to remove.
- O1: `docs/STATUS.md` is at about 48.8 KB, over the 45 KB cap (it was over before this run); it needs a trim pass, which I did not do mid-series.

## Plans

### PLAN-foot-thruster-move
The medium's rear foot thruster sits on the back-outward diagonal and the heavy carries a pair on the boot's outer side ahead of the ankle, out of the mains' lane. Art critic mergeable after an extra batch with the foot pods firing (18 shots, `generated/sv/foot-thruster-move/`); taste notes for the styling plan: the medium pod reads fused to the heel from the back diagonal, the heavy's side view is a cluster of tubes, a mild outrigger look from behind. Reviewer nits: the tilt-sweep range is a plan literal, one test restates the outset formula.
MERGED 62bc836, 735 unit + 2 smoke.
Update: STATUS unchanged (no bullet places foot thrusters); issues touched (26-11-17-08 pre-existing heavy side haze filed; 26-09-19-08 gained the intermittent joint_limits_rigor_test shard failure, code link in animation/BUILD.bazel); PLAYTEST touched (P-REN-98); KEYS unchanged; MAP unchanged (no new header); plan deleted; worktree removed; journals none.

### PLAN-flight-seated-pose
In flight with a forward lean both legs seat and the thruster firing reads one clearance table per 5 degrees of drawn tuck. Round 1 fixed the drawn motion never taking the tuck (gait blend overwrote the flight feet); the plan's premise that every main fires at every lean failed for the medium's and heavy's upper mains above 12.5 degrees (the drawn pack's lower-main cowl; the box-model pack fix was already in), and the developer accepted that (round 2 records it; ISSUE 26-11-17-09). Art critic mergeable after an extra batch (31 shots); the dark frames after an input change are the existing thruster slew, filed under ISSUE 26-11-14-17.
MERGED b7b5ab9, 744 unit + 2 smoke.
Update: STATUS touched (pose rules: flight tuck); issues touched (26-11-17-09 filed with code link, 26-11-14-17 gained the slew blackout); PLAYTEST touched (P-MOV-28 with the exception); KEYS unchanged; MAP unchanged (no new header); plan deleted; worktree removed; journals none.

### PLAN-second-stow-gun
A second tube gun on a stow path keeps its own path (`outgoing_other`) instead of popping onto its stow; the hands follow one by the documented rule; closes ISSUE 26-11-17-01. Round 1 bounded the stow-gun collection for over-capacity loadouts (reviewer defect). Art critic mergeable after a corrected batch (my first scene had the slots off by one); the 20 ms overlap went to ISSUE 26-11-17-12 with the pre-existing clipping (D2).
MERGED d37c950, 748 unit + 2 smoke.
Update: STATUS unchanged (no bullet named the single-stow rule or the closed issue); issues touched (26-11-17-01 closed by the coder, 26-11-17-12 filed with code link); PLAYTEST touched (P-ARM-58); KEYS unchanged; MAP unchanged; plan deleted; worktree removed; journals none.

### PLAN-hand-follow
The drawn hands follow `humanArmPoses` with offsets that absorb target jumps, so a switch interrupting another shows a reach of at most about 70 ms instead of a pop; plain switches and turning stay exact. Two fix rounds (round 1: bounded catch-up cost, honest threshold docs, missing turn and view-turn tests; round 2: the stale-stamp idle case recorded its stamp, plus a test-setup correction), reviewer_high mergeable on re-review, art critic mergeable on 72 shots (`generated/sv/hand-follow/`); taste: the pistol hand trails for one or two frames after an interrupt.
MERGED c1dade1, 750 unit + 2 smoke.
Update: STATUS touched (pose rules: drawn hand follower; over cap, O1); issues touched (26-11-17-13 and 26-11-17-14 filed with code links, 26-09-19-01 (h) and 26-09-28-03 (f) gained pre-existing visuals); PLAYTEST touched (P-ARM-59); KEYS unchanged (no binding); MAP touched (animation Arms: `hand_follow.hpp`); plan deleted; worktree removed; journals none.

### PLAN-tasset-rear-trim
The medium's hip tasset reaches 50 % behind the pelvis centre (light and heavy keep 70 %), so the mains' flames pass behind its rear edge; the column overlap bound is back to 8 mm. No fix rounds; reviewer_low mergeable (nits: one depth test restates another, a literal 70); art critic mergeable on 9 shots (`generated/sv/tasset-rear-trim/`), flames clear of the plate from the side, no kink, hip ball covered; low-confidence notes not filed (team-2 colours on DEEP, a far-side object at a frame edge).
MERGED dab4183, 750 unit + 2 smoke.
Update: STATUS unchanged (no bullet states the tasset depth); issues unchanged (none filed or closed); PLAYTEST touched (P-REN-99); KEYS unchanged; MAP unchanged (no new header); plan deleted; worktree removed; journals none.

### PLAN-blast-yield-rename
`Explosion::explosive_damage` and its derived names are `blast_yield` throughout (13 files, Doxygen and static_assert texts included); no behaviour, data or hash change. No fix rounds; tester audit: the six test files changed by the rename only, three TEST names renamed, none deleted, no new tests (the plan adds no behaviour); reviewer_low mergeable, no stale name left in code or knowledge docs. No art critic (nothing visible).
MERGED 2b10a12, 750 unit + 2 smoke.
Update: STATUS unchanged (names no explosion field); issues unchanged; PLAYTEST unchanged (nothing to confirm); KEYS unchanged; MAP unchanged (no header added or moved); plan deleted; worktree removed; journals none.
