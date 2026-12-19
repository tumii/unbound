# Unattended run 2026-12-20: cave revamp and advent 19

Next: D4, O1

## Decisions (taken without the developer)

- D1: Capture-script plans (pieces 6a, 6b) ran without a tester: no header or C++ change, so there is nothing for the tester to write against.

- D2: Cave CR-1 (test retargeting only, no header change) ran without a tester.
- D3: Advent 6c (followed-team HUD colours) merged without its own art critic; piece 7 re-captures all footage with it and its critic judges those frames.

## Open points (for the developer)

## Plans

### Cave CR-1 fixture

Today's cave is frozen as the internal map `ubdev_cave_fixture`, and the cave geometry tests pin it. The reviewer found no defects and two nits, which are listed for the cleanup plan.
MERGED into feature/cave-revamp: 73763760d, 1096 unit tests (tree equal to the reviewed branch).
Checklist: status/maps touched (cave fixture bullet); runway touched (state, leftovers); issues, PLAYTEST, KEYS and MAP unchanged (no behaviour or module change); plan deleted; worktree removed.

### Advent 19 piece 6c: followed-team HUD colours

While the HUD follows an agent, its frames take that agent's team colours. The tester added 3 tests and the reviewer found one nit (an inline comment in a test).
MERGED: e14265bcc, 1096 unit + 30 smoke tests.
Checklist: status/network touched (HUD follow sentence); runway touched (6c merged); issues, PLAYTEST, KEYS and MAP unchanged (no new step: the colour is judged on piece 7's frames); plan deleted; worktree removed.
