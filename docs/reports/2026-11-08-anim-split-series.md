Next: D6, O1

# Unattended run 2026-11-08: anim-split, hand-carry-2b, small series

Scope from the developer: finish `PLAN-hand-carry-2b-put-away`; have the planner ready the plans that waited only on code or probes (not on developer decisions) and run them as they turn ready; then the debt critic.

## Decisions (D)

- D1: `main` merged into the hand-carry-2b branch before its tester ran, since `anim-split-1-arm-pose` landed after the branch's base; clean merge.
- D2: Art-critic should-fix items on hand-carry-2b that the plan does not cover (first leg out of the carry may pop; the heavy's empty utility arm swings straight back during the put-away) go to issue files, not to the coder's fix round.
- D3: `PLAN-stress-host-profile` (parked by the developer) and damage-model parts that wait on the developer's answer are not handed to the planner.

- D4: The critic's "first leg out of the carry may pop" was judged by the orchestrator from a 10 ms batch after the fix (in-between frames exist, about 20 ms for the leg); it became a judge line in P-ARM-48, not an issue.
- D5: The reviewer's confirmed contract gap after round 1 (side-arm half extents at the switch tick) went back to the coder as a header-only gap round, not counted against the budget.

## Open points (O)

## Plans

### anim-split-1-arm-pose

The utility arm's bodies left `arm_pose.hpp` for `arm_pose.cpp`; the flag reach lives in `arm_reach.{hpp,cpp}` behind one helper, `detail::flagReachJoints`. Behaviour-preserving; no test changed; four pre-existing Doxygen defects filed as two issues.
MERGED a614954 (637 unit, 2 smoke).
Update: STATUS unchanged (no behaviour change); issues touched (nit-26-11-08-03, low-26-11-08-04; 26-09-30-21 closed); PLAYTEST, KEYS unchanged; MAP touched (Arms line); plan deleted; worktree and branch removed; no journals.

### hand-carry-2b-put-away

A switch from a robot-carried slot to another in-hand slot or melee now puts the kept gun away from the hand carry instead of snapping it to its rest: tube guns run the usual outgoing path with only the right hand's first leg from the carry, the side arm swings back onto the forearm from the carry. One fix round (the carry start bent the left hand's leg) and one header-only gap round; reviewer and art critic mergeable, the critic's utility-arm finding filed.
MERGED 2db5ea6 (637 unit, 2 smoke).
Update: STATUS touched (hand carry bullet); issues touched (low-26-11-08-05 filed with code link); PLAYTEST touched (P-ARM-48); KEYS unchanged (no binding); MAP touched (hand_carry line); plan deleted; worktree and branch removed; no journals.

## Points of attention
