Next: D9, O4

# Hand carry series

Plans: `PLAN-hand-carry-1-record` and `PLAN-hand-carry-probe` (ready, parallel lanes, disjoint files), then `PLAN-hand-carry-probe-2` (written by the planner from the first probe's report). `PLAN-hand-carry-2-pose` is a draft and is not run. The earlier `PLAN-hand-slot-1-wire` and `-2-switch-back` were superseded by the developer mid-run and deleted. `PLAN-small-6` and `PLAN-small-7` are drafts and are not run.

## Decisions

- D1: The hand-slot-1 coder was stopped on the developer's word after it had committed the plan's steps 1-5; its worktree was removed.
- D2: Plan hand-carry-1 runs without an art critic: it draws nothing differently (the record has no reader yet).
- D3: The leftover probe worktree `worktree-agent-a64e02b4157daf43d` ("not for merge") stays in place for the developer.
- D4: The superseded plans' "superseded" edits were committed before the files were deleted, so the developer's last text stays in history.
- D5: The probe lane runs its timed report beside the other lane's builds; a report over the stage bounds is rerun by the orchestrator in a quiet slot before merge.
- D6: The probe's tester was sent back once to add a positive view test (the held carry visible, share > 0) after the reviewer noted the view rule was tested only in the negative; a tests-only round, judged by the orchestrator from the diff without a second review.
- D7: Probe-2 runs on the planner's chain without waiting for the developer, as briefed for the unattended run.
- D8: Probe-2's two confirmed contract gaps (follow-turn wording, printed rank keys vs pick fields) were closed in a header-only round; it did not count against the budget, the tester pinned the new promise, no second review.

## Open points

- O1: Branch `worktree-agent-a659e884c23a00177` (the dropped hand-slot-1 wire implementation, unmerged) is kept; deleting it needs `git branch -D`, which is the developer's call.
- O2: The carry probe finds no candidate that passes every hard gap on all suits, and every stage-2 candidate (drops 300-350 mm) is unseen in first person at pitch 0 (90-degree vertical FOV). Shared rank 1 is drop 350 back 150 tilt 60 with 16 failing pairs; best light drop 300 back 150 tilt 60 with 1 failing pair (robot railgun vs `chaingun_s` at pitch -89, -18 mm). The grid needs smaller drops or the visibility rule needs revisiting; this decides Q1 of `PLAN-hand-carry-2-pose` (planner and developer).
- O3: Probe-2 found no carry clear at every pitch on all suits. Shared rank 1 (drop 350, back 150, tilt 60, lateral -100, follow 0) is clear inside the fire band on all 60 pairs but unseen at a level look; best visible (drop 350, back 0, tilt 0, lateral -100, follow 0.5) fails 6 in band; best light (drop 350, back 0, tilt 15, lateral -100, follow 0.5) is clear at every pitch but unseen for 2 guns; best heavy (drop 350, back 0, tilt 0, lateral -100, follow 0) fails only 4 out of band. Every leading entry sits at the grid edge, and `follow` adds to the torso's own pitch (follow 1 turns past the view). `PLAN-hand-carry-2-pose` Q1 is the planner's and developer's.

## Plans

### hand-carry-probe

`search --carry` ranks 125 lowered carry candidates per suit against body, robot guns, reach and view; the run report (in commit 2edeb83) found no candidate passing every hard gap, and the shortlist that reached stage 2 was all unseen at a level look, a property of the shortlist rather than the grid (the held carry is visible on every suit, tested). Stage times 0.8 s and 2.5 s.
MERGED d78dc75, 627 unit + 2 smoke.
Checklist: STATUS unchanged (tool only, no game behaviour); issues unchanged (no leftovers; review nits on the plan's tilt sentence and the undocumented `CarryWorst` defaults are superseded by probe-2); PLAYTEST unchanged (none); KEYS unchanged; MAP touched: tools `arm_layout` line; plan deleted; worktree and branch removed; no journals.

### hand-carry-1-record

The pure hand-slot rule (`kinematics/hand_slot.hpp`) and `AgentPresentation::hand_slot`, folded on every slot change and carried in the replay codec; nothing draws from it yet. Snapshot format 79; the kernel hash was re-pinned because the version byte is in the hashed header (the plan had said it would not change). Review nits only (a test pins the version literal, as the plan's criterion asked; the hand-slot smoke is a plain `cc_test`, not in `//:smoke`).
MERGED 11eaa03, 631 unit + 2 smoke.
Checklist: STATUS touched: version block (snapshot 79, kernel hash and its trigger), state/presentation bullet; issues unchanged (no leftovers); PLAYTEST unchanged (invisible); KEYS unchanged; MAP touched: kinematics line (`hand_slot.hpp`); plan deleted; worktree and branch removed; no journals.

### hand-carry-probe-2

`search --carry` gains a lateral offset, a view follow about the chest's right through the grip, and the fire-band split (in-band and out-of-band gaps, six rank keys, an identity sanity line, best-clear and best-visible picks) over 1750 candidates; the report is in commit 1cb6b24 (see O3). Stage times 10.8 s and 2.8 s. One header-only round closed two contract gaps.
MERGED ee107d1, 631 unit + 2 smoke.
Checklist: STATUS unchanged (tool only); issues unchanged (no leftovers); PLAYTEST unchanged; KEYS unchanged; MAP unchanged (the `arm_layout` `--carry` line still describes it); plan deleted; worktree and branch removed; no journals.

## Points of attention

- Plans: a snapshot version bump always re-pins the kernel hash (the version byte is in the hashed header); hand-carry-1-record said it would not. Probe plans' test contracts should ask for a positive case of every rule a report's conclusion rests on (round 1 tested visibility only in the negative). Both probe plans stated a 3D angle for a turn about an axis the forward is not square to.
- Agents: coders were not told that the tester's commits land between the report commit and later fixes; the "report in the final commit" criterion needs to read "in a named commit".
- Tools: every removed worktree carried an empty, read-only `.vscode` file that blocked `git worktree remove`; `.claude/worktrees/` also holds about 30 unregistered leftover directories from earlier sessions.
