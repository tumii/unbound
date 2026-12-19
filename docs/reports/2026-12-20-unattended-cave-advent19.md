# Unattended run 2026-12-20: cave revamp and advent 19

Next: D3, O1

## Decisions (taken without the developer)

- D1: Capture-script plans (pieces 6a, 6b) ran without a tester: no header or C++ change, so there is nothing for the tester to write against.

- D2: Cave CR-1 (test retargeting only, no header change) ran without a tester.

## Open points (for the developer)

## Plans

### Cave CR-1 fixture

Today's cave is frozen as the internal map `ubdev_cave_fixture`, and the cave geometry tests pin it. The reviewer found no defects and two nits, which are listed for the cleanup plan.
MERGED into feature/cave-revamp: 73763760d, 1096 unit tests (tree equal to the reviewed branch).
Checklist: status/maps touched (cave fixture bullet); runway touched (state, leftovers); issues, PLAYTEST, KEYS and MAP unchanged (no behaviour or module change); plan deleted; worktree removed.
