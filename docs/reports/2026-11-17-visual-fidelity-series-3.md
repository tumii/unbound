# Visual fidelity series, run 3 (2026-11-17)

Next: D2, O1

Lane: continues docs/plans/PLAN-RUNWAY-visual-fidelity.md, plans run one after another; runs alongside the role lane (docs/reports/2026-11-17-role-series.md).

## Decisions (taken without the developer)

- D1: the visual lane runs the ready plans in the runway's listed order: flight-seated-pose, second-stow-gun, hand-follow, tasset-rear-trim.

## Open points (for the developer)

## Plans

### PLAN-foot-thruster-move
The medium's rear foot thruster sits on the back-outward diagonal and the heavy carries a pair on the boot's outer side ahead of the ankle, out of the mains' lane. Art critic mergeable after an extra batch with the foot pods firing (18 shots, `generated/sv/foot-thruster-move/`); taste notes for the styling plan: the medium pod reads fused to the heel from the back diagonal, the heavy's side view is a cluster of tubes, a mild outrigger look from behind. Reviewer nits: the tilt-sweep range is a plan literal, one test restates the outset formula.
MERGED 62bc836, 735 unit + 2 smoke.
Update: STATUS unchanged (no bullet places foot thrusters); issues touched (26-11-17-08 pre-existing heavy side haze filed; 26-09-19-08 gained the intermittent joint_limits_rigor_test shard failure, code link in animation/BUILD.bazel); PLAYTEST touched (P-REN-98); KEYS unchanged; MAP unchanged (no new header); plan deleted; worktree removed; journals none.

### PLAN-flight-seated-pose
In flight with a forward lean both legs seat and the thruster firing reads one clearance table per 5 degrees of drawn tuck. Round 1 fixed the drawn motion never taking the tuck (gait blend overwrote the flight feet); the plan's premise that every main fires at every lean failed for the medium's and heavy's upper mains above 12.5 degrees (the drawn pack's lower-main cowl; the box-model pack fix was already in), and the developer accepted that (round 2 records it; ISSUE 26-11-17-09). Art critic mergeable after an extra batch (31 shots); the dark frames after an input change are the existing thruster slew, filed under ISSUE 26-11-14-17.
MERGED b7b5ab9, 744 unit + 2 smoke.
Update: STATUS touched (pose rules: flight tuck); issues touched (26-11-17-09 filed with code link, 26-11-14-17 gained the slew blackout); PLAYTEST touched (P-MOV-28 with the exception); KEYS unchanged; MAP unchanged (no new header); plan deleted; worktree removed; journals none.
