# Unattended run 2026-12-20: cave revamp and advent 19

Next: D7, O3

## Decisions (taken without the developer)

- D1: Capture-script plans (pieces 6a, 6b) ran without a tester: no header or C++ change, so there is nothing for the tester to write against.

- D2: Cave CR-1 (test retargeting only, no header change) ran without a tester.
- D3: Advent 6c (followed-team HUD colours) merged without its own art critic; piece 7 re-captures all footage with it and its critic judges those frames.

- D4: CR-2's only fix round moved four inline test comments (a reviewer guideline finding); the tester made it, since it owns the file.
- D5: CR-3 merged with the art critic's blocker B1 open. The plaza inside the highway's inner lip renders at the deep floor, because the renderer never draws a solid layer_gap refill. That comes from CR-2's shell plus the existing renderer, needs a renderer change beyond the data-only plan, and is filed as high-26-12-20-04; the planner is asked for a piece before the branch end.
- D6: CR-3's fix round (tunnel linings 5 cm proud of the wall faces, against z-fighting) was judged by me from two new 1920x1080 shots, without a second critic run and without a tester rerun (generator data only, tests green in the gate).

## Open points (for the developer)

- O2: Cave plaza render defect (high-26-12-20-04): walls and the highway show through the plaza down to 7 m until a renderer piece lands. Decide whether the branch may end without it.

- O1: Advent video 19 first render (`generated/advent/final/19.mp4`, 85.07 s) is merged; watch it and give the second-round notes. The critic's list is in the runway's planner notes; the top items are callouts vanishing before their number is spoken (issue 26-12-20-03) and the near-silent VR4 black card (a stand-in voice line).

## Plans

### Cave CR-1 fixture

Today's cave is frozen as the internal map `ubdev_cave_fixture`, and the cave geometry tests pin it. The reviewer found no defects and two nits, which are listed for the cleanup plan.
MERGED into feature/cave-revamp: 73763760d, 1096 unit tests (tree equal to the reviewed branch).
Checklist: status/maps touched (cave fixture bullet); runway touched (state, leftovers); issues, PLAYTEST, KEYS and MAP unchanged (no behaviour or module change); plan deleted; worktree removed.

### Advent 19 piece 6c: followed-team HUD colours

While the HUD follows an agent, its frames take that agent's team colours. The tester added 3 tests and the reviewer found one nit (an inline comment in a test).
MERGED: e14265bcc, 1096 unit + 30 smoke tests.
Checklist: status/network touched (HUD follow sentence); runway touched (6c merged); issues, PLAYTEST, KEYS and MAP unchanged (no new step: the colour is judged on piece 7's frames); plan deleted; worktree removed.

### Advent 19 piece 7: lesson and first render

The lesson file is in, and the first narrated render is 85.07 s. The reviewer found no defects; every on-screen number traces to a step file or a code table. The art critic found no blockers; its should-fix items are second-round work (one needs `lesson.py`, filed as an issue).
MERGED: 490e7b05b (scripts and README only; docs check green).
Checklist: issues touched (26-12-20-03 filed); runway touched (piece 7 merged, second-round notes); STATUS, status/presentation, PLAYTEST, KEYS and MAP unchanged (no behaviour change, video judged by the developer); plan deleted; worktree removed.

### Cave CR-2: shell

`ubd_cave` is regenerated from a frozen layout with a gen-check test, and a map test pins the layout's relations. The reviewer found no defects; one fix round moved 4 inline comments in the test file. Nits are on the runway's cleanup list.
MERGED into feature/cave-revamp: 74fb521c7, 1098 unit tests.
Checklist: status/maps touched on the branch (cave bullet); runway touched (state, held steps P-MAP-38 and P-MAP-43, leftovers); issues, KEYS and MAP unchanged; plan deleted; worktree removed.

### Cave CR-3: walls

Four axis walls, round highway and outer tunnels, and the ring highway. The tester added map tests and ski/ride runs (every suit through every outer tunnel; heavy and light keep at least 70 % of their speed through each wall). The reviewer found nits only. The critic found z-fighting at the tunnel linings, fixed in round 1, and a plaza render defect that predates the branch, filed (D5).
MERGED into feature/cave-revamp: 953d7a996, 1099 unit tests.
Checklist: status/maps touched (cave bullet); issues touched (26-12-20-04 filed, linked in `layer_clip.cpp`); runway touched (state, leftovers, held MAP steps); KEYS and MAP unchanged; plan deleted; worktree removed.
