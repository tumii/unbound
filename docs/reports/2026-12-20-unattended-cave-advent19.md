# Unattended run 2026-12-20: cave revamp and advent 19

Next: D10, O5

## Decisions (taken without the developer)

- D1: Capture-script plans (pieces 6a, 6b) ran without a tester: no header or C++ change, so there is nothing for the tester to write against.

- D2: Cave CR-1 (test retargeting only, no header change) ran without a tester.
- D3: Advent 6c (followed-team HUD colours) merged without its own art critic; piece 7 re-captures all footage with it and its critic judges those frames.

- D4: CR-2's only fix round moved four inline test comments (a reviewer guideline finding); the tester made it, since it owns the file.
- D5: CR-3 merged with the art critic's blocker B1 open. The plaza inside the highway's inner lip renders at the deep floor, because the renderer never draws a solid layer_gap refill. That comes from CR-2's shell plus the existing renderer, needs a renderer change beyond the data-only plan, and is filed as high-26-12-20-04; the planner is asked for a piece before the branch end.
- D6: CR-3's fix round (tunnel linings 5 cm proud of the wall faces, against z-fighting) was judged by me from two new 1920x1080 shots, without a second critic run and without a tester rerun (generator data only, tests green in the gate).

- D7: Ran CR-9 (the renderer refill piece the planner wrote for the plaza defect) in parallel with CR-4 and CR-5, since its files were disjoint; each lane got a quarter of the machine.
- D8: CR-4's last round only stated the orb's clearance in the generator's Contract (a reviewer-confirmed gap). I merged without rerunning the tester, since the existing test already pins that clearance.

- D9: CR-5 merged with the door, window and hatch legibility unsolved: the openings are real, but flat structure shading hides them. Colour is outside the plan's scope, so I filed it as high-26-12-20-06 for CR-6 or the renderer. The round-1 contract additions were not given a tester rerun, because the existing tests already pin those values.

## Open points (for the developer)

- O4: The cave runway now waits on you: the house sketch for CR-6 (which should also close ISSUE 26-12-20-06, openings not readable), and the orb size (O3). After those, CR-7 and the cleanup CR-8 come before the branch end.

- O3: Orb size and look. The critic finds the 3 m orb small for the only objective, and it reads as a ball on a stick in front of a wall edge. The planner recommends radius 5 m and a contrasting stand colour, then a small plan before the cleanup.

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

### Cave CR-4: orb

A 3 m orb floats at 26 m over the crater bowl and carries the team-0 stand. `ubd_cave` plays one_flag, and the `ftdm` preset uses it. The reviewer and critic both found it mergeable. The stand is not photographed (the scene viewer draws no stand on real maps), so it is a held MOD step.
MERGED into feature/cave-revamp: b715b66bb, 1099 unit tests.
Checklist: status/maps touched (cave bullet); runway touched (state, leftovers, held MOD step); issues, KEYS and MAP unchanged; plan deleted; worktree removed.

### Cave CR-9: refill render

The renderer now draws a solid layer_gap refill listed after a shaft, so the cave plaza is drawn at 10 m up to the walls and the inner lip. The reviewer and critic both found it mergeable. The critic's extra shots replaced three of mine that had cameras inside walls.
MERGED into feature/cave-revamp: 1aa40c252, 1100 unit tests.
Checklist: issues touched (26-12-20-04 closed by the coder; 26-12-20-05 shadow staircase filed, linked in `shadow_map.hpp`); status/maps touched; runway touched (state, leftovers, cave shot set); KEYS and MAP unchanged; plan deleted; worktree removed.

### Cave CR-5: houses

There is a dummy two-storey gable-roof house on each side of each wall, over cellars joined by a passage under the wall. The tester's runs cover every suit through the doors, a heavy dropping through the hatches, and a heavy skiing the passages. The reviewer found it mergeable, with contract gaps closed in round 1. The critic found three render blockers, all terrain drawn through the cellar void, fixed in map data in round 1; the openings' legibility is filed (D9).
MERGED into feature/cave-revamp: d0e0b50f2, 1100 unit tests.
Checklist: status/maps touched; issues touched (26-12-20-06 filed, linked in `structure_renderer.hpp`); runway touched (state, leftovers, held MAP step); KEYS and MAP unchanged; plan deleted; worktree removed.
