Next: D10, O4

# Unattended run 2026-11-08: anim-split, hand-carry-2b, small series

Scope from the developer: finish `PLAN-hand-carry-2b-put-away`; have the planner ready the plans that waited only on code or probes (not on developer decisions) and run them as they turn ready; then the debt critic.

## Decisions (D)

- D1: `main` merged into the hand-carry-2b branch before its tester ran, since `anim-split-1-arm-pose` landed after the branch's base; clean merge.
- D2: Art-critic should-fix items on hand-carry-2b that the plan does not cover (first leg out of the carry may pop; the heavy's empty utility arm swings straight back during the put-away) go to issue files, not to the coder's fix round.
- D3: `PLAN-stress-host-profile` (parked by the developer) and damage-model parts that wait on the developer's answer are not handed to the planner.
- D4: The critic's "first leg out of the carry may pop" was judged by the orchestrator from a 10 ms batch after the fix (in-between frames exist, about 20 ms for the leg); it became a judge line in P-ARM-48, not an issue.
- D5: The reviewer's confirmed contract gap after round 1 (side-arm half extents at the switch tick) went back to the coder as a header-only gap round, not counted against the budget.
- D6: The small-6 probe, which the plan assigns to the orchestrator, is run by a `coder_low` in a throwaway worktree (the orchestrator writes no code); its output goes to the planner verbatim and the branch is deleted unmerged.
- D7: small-7 stopped at its own report point (hold_search_test: 20 listed view-cover residuals 0.001-0.003 above the re-measured values on the medium at -80/-85); the planner, unattended, added a step that refreshes only `k_hold_cover_residuals` values with `search --hold --report`, and the same coder continued.
- D8: small-7's last fix round changed only comments and removed a claim (the steady-ease sentence) without adding one; the orchestrator read the diff and skipped both the reviewer and the tester rerun.
- D9: The art critic's coverage gaps on small-7 (the put-away turn onto the front attach and the medium suit's turn were never in frame) went to P-ARM-49 as by-eye checks instead of another picture round.

## Open points (O)

- O1: `PLAN-small-6-flag-reach-head-clearance` is parked for a decision: probes 1 and 2 (outputs in `generated/probe/`) show that neither an elbow hint nor a lifted elbow keeps the utility arm out of the helmet while it reaches for a flag. The plan's "Open questions" puts three shapes to the developer: A (recommended) the hand segment also pitches up to clear the helmet, pointing over it until the pull-in; B one raised ready pose beside the head, no flag tracking; C move the light's and medium's arm root outboard. A needs a probe 3 before the plan is ready. The plan is committed on main (it was untracked).
- O2: The planner parked nothing else for a decision beyond what was parked before the run (`PLAN-stress-host-profile`, damage-model part 4); its full parked list sits in the planner session.
- O3: The debt critic ran (`docs/reports/2026-11-09-debt-critic.md`): five draft backlog clusters and five implicit decisions await the developer; top item is that no playtest step has ever been confirmed and the rewritten netcode is unplayed on a real link.

## Plans

### anim-split-1-arm-pose

The utility arm's bodies left `arm_pose.hpp` for `arm_pose.cpp`; the flag reach lives in `arm_reach.{hpp,cpp}` behind one helper, `detail::flagReachJoints`. Behaviour-preserving; no test changed; four pre-existing Doxygen defects filed as two issues.
MERGED a614954 (637 unit, 2 smoke).
Update: STATUS unchanged (no behaviour change); issues touched (nit-26-11-08-03, low-26-11-08-04; 26-09-30-21 closed); PLAYTEST, KEYS unchanged; MAP touched (Arms line); plan deleted; worktree and branch removed; no journals.

### hand-carry-2b-put-away

A switch from a robot-carried slot to another in-hand slot or melee now puts the kept gun away from the hand carry instead of snapping it to its rest: tube guns run the usual outgoing path with only the right hand's first leg from the carry, the side arm swings back onto the forearm from the carry. One fix round (the carry start bent the left hand's leg) and one header-only gap round; reviewer and art critic mergeable, the critic's utility-arm finding filed.
MERGED 2db5ea6 (637 unit, 2 smoke).
Update: STATUS touched (hand carry bullet); issues touched (low-26-11-08-05 filed with code link); PLAYTEST touched (P-ARM-48); KEYS unchanged (no binding); MAP touched (hand_carry line); plan deleted; worktree and branch removed; no journals.

### anim-split-2-human-arm

`human_arm_pose.hpp` is now the umbrella of the hold rules with its bodies in `human_arm_pose.cpp`, over six leaf headers with their own `.cpp` files (`human_arm_types`, `hand_target`, `steady_hold`, `sidearm_hand`, `reload_hand`, `melee_hand`). Behaviour-preserving, verified verbatim by the reviewer; no test changed; three pre-existing Doxygen nits filed as one issue.
MERGED d43ef32 (637 unit, 2 smoke).
Update: STATUS unchanged (no behaviour change); issues touched (nit-26-11-09-01); PLAYTEST, KEYS unchanged; MAP touched (Arms and Weapons lines); plan deleted; worktree and branch removed; coder helper scripts in its `.handover/` deleted with the worktree.

### small-7-steady-hand-roll

The left hand now turns onto and off a gun with an even roll, back of the hand outward (`turnedHand`), at the eased steady, the tube hand-overs and the carry lowering, and a put-away starts from the settled left hold; the reported snap when grabbing or leaving the disc launcher while looking down is gone in the scene viewer at -45 and -75. A probe (run by a throwaway coder) fixed the design; the planner added a step mid-run to re-measure 16 listed view-cover residuals; one comment-only fix round; reviewer and art critic mergeable.
MERGED 8a03779 (639 unit, 2 smoke).
Update: STATUS touched (pose rules bullet); issues touched (low-26-11-09-02 filed with code link, pre-existing); PLAYTEST touched (P-ARM-49); KEYS unchanged (no binding); MAP touched (hand_target line); plan deleted; worktree and branch removed; no journals.

## Points of attention

- Probes the planner writes but cannot run work well when the orchestrator hands them to a throwaway `coder_low` worktree and extracts the table from the Bazel `test.log` (the agent's own copy under `.handover/` did not survive). small-6's first probe measured nothing useful (hint without effect, every margin negative); a planner sanity line beyond "matches armPose" (e.g. a known-clear case with a positive margin) would have caught it before a run.
- Visible plans with no scene script cost an extra picture round: the critic's first batch missed the put-away turn and the medium suit. Plans that change a hand or arm pose should name the decisive camera (a front or quarter view framing the chest) and the steep pitch from the report.
- The pre-commit formatter merges an `// ISSUE` line into the file comment above it unless a blank line separates them; twice in this run.
- Agent reports name test lines from the plan's snapshot; after a helper is added the numbers shift, and plan text that cites test lines by number went stale mid-run (small-7 "line 1566").
- Removing worktrees prints "could not lock config file .git/config" from a read-only zero-byte `.git/config.lock` stub; branches still delete and no config entry is left.
