# PLAN-rope-lip-by-winding: a rope goes on over the lip it left the pipe by

Status: ready
Branch: feature/physics-exact
Pair: normal
Backlog source: none; piece PX-11a of `PLAN-RUNWAY-physics-exact.md`, from ISSUE 26-12-22-65
Concept sources: none
Owner of the plan: planner + developer.

## Goal

A rope that lies over the lip of a wide, sloped pipe and swings on round its shell holds instead of snapping.
On sloped 270-degree pipes that move snaps 6 to 11 % of the ropes today, at 2 m/s too, and 1 % on level ones.

## Scope

- In: which end of the sweep a shell contact is said to have passed (`shellWithRims`, `passedSweepEnd` in `src/unbound/physics/grapple_step.cpp`); the Doxygen of `updateRopePivots` that describes it, with three wording leftovers in the same block; the rope tests the leftovers list asks for; ISSUE 26-12-22-65 cut down to what is left.
- Out:
  - the rest of that issue: the rim that comes and goes at rest, the joint that does not slide along the rim, the 1.0 m the rope shortens when the rim goes, the box edge after a rim;
  - bends (ISSUE 26-12-22-59) and steep slopes (ISSUE 26-12-22-64);
  - `k_arc_turned_rad` and `k_sweep_end_rad`: values stay.

## Current state

- Step 2 of `updateRopePivots` solves the pivots from the far end to the owner. `shellWithRims` handles a shell pivot of which a contact lies past an end of the sweep: it turns the contact back to that end and adds that end's rim.
- `passedSweepEnd` names the end: that of the rim beside the contact when there is one (sloped arcs), else the nearer one.
- The nearer one is wrong when the contact lies past the middle of the opening. That happens
  - when the rim beside lets go in the same tick: it is solved first, no longer holds, and the shell's contact then lies as far past the lip as the rope runs over the opening;
  - when an end crosses more than half the opening in one tick (seen from 150 m/s on).
  The contact is turned back towards the lip it left, by the angle from the other one. It then lies off the shell and the pivot goes, or within 0.1 rad of an end and is stored on the wrong lip.
- Asking for "the end it was turned to" there, as the runway's list says, only drops the pivot: the rope snaps, or step 3 takes the wrong lip. Measured below, worse than today.

## Design

One file of code. No new constant, dependency, thread, config key or wire change.

The winding says which end a contact can have passed. A pipe's axis (`ropePivotAxis`) runs along local +y, and the wrap goes from the far contact to the owner's by `winding` about it. So with winding -1 the owner's contact leaves the shell at the sweep's end and the far contact at its start; with +1 the other way round. This holds for arcs and bends.

1. `passedSweepEnd(pipe, point_mm, at_end, beside_rim)`, both new parameters `bool`. With `past` = (`at_end` ? a : -a) - half the sweep, a the point's angle from the sweep's middle (`sectionPoint`):
   - on the sweep (|a| <= half the sweep): `{at_end, past}` when `beside_rim` and `past > -k_sweep_end_rad`, else nullopt;
   - off it: `{at_end, past}`, plus 2 pi when `past` is not positive. So `past_rad` runs from 0 to the whole opening.
2. `shellWithRims`: `owner_end` with `at_end = pivot.winding < 0`, `far_end` with `at_end = pivot.winding > 0`; `beside_rim` = `sloped_arc` and the rim beside on that side is there, as today.
3. `shellWithRims`, no wrap left: the rim that stands alone is that of the contact that has passed its end by less (the owner's on a tie), when both have. Today it is always the owner's.

Everything else in both functions stays. `probes/rope-lip-winding-1/winding.patch` holds the logic against `a7b535b73`; it is not formatted and lacks the Doxygen.

### Doxygen of `updateRopePivots` (`src/unbound/physics/grapple_step.hpp`)

- Step 2, the shell rule: "of which a contact lies past an end of the sweep" gets: the end is the one the winding leads to, for the owner's contact the sweep's end at winding -1 and its start at +1, for the far contact the other one; e is measured from there across the whole opening. The sentence "On a sloped arc a contact on whose side the neighbour is a rim ... is measured from that end, not from the nearer one, and lies at it from 1e-3 rad before it on" keeps only its second half: beside a rim of that end on a sloped arc the contact lies at the end from 1e-3 rad before it on.
- Same place: "No wrap left: the rim alone" gets: with both contacts past, the rim of the one that is less far past its end.
- Same place: "(seen up to 26 degrees past a flat rim, 5 past a rounded lip)" becomes the bound: up to about acos(r / (r + 1.7 mm)), r the radius the rope wraps the rim at: 26 degrees at a flat rim (15 mm), 8 at the lip of a 300 mm wall (165 mm).
- Step 3: "without a snap on a level arc and on a gently sloped half pipe ... On a sloped arc with a sweep end at another angle it can snap" becomes: without a snap on a level or gently sloped arc.
- After step 6: with both ends at rest no contact creeps: each stays within 3 mm of where it came to rest. Within about 0.7 degrees of a sloped arc's sweep end the rim beside the shell can come and go from tick to tick.
- `\todo ISSUE 26-12-22-65`: the issue's new title.

### ISSUE 26-12-22-65

It stays open. The coder leaves the file alone; the orchestrator retitles it "The joint of a rope's shell and rim bends sticks and trembles on sloped pipes", drops its first two paragraphs and the bullet on the opposite lip, and sets "Done when a rope at rest at a sloped pipe's lip does not tremble and its joint slides along the rim, as tests, or the developer accepts it."

### Evidence

`probes/rope-lip-winding-1`, BASE `a7b535b73`. "Listed" is the condition of the runway's list (`listed-condition.patch`).

| | today | listed | this plan |
|---|---|---|---|
| Rim first, then the shell (`rimfirst.cc`), 270 degrees, slope -0.152, 8,464 ropes, 2 and 30 m/s: snapped | 923 | not run | 87 |
| same, slope 0.092 | 488 | not run | 86 |
| same scene, fixed places (`fixed.cc`): pipes of 32 on which a rope is cut | 14 | not run | 0 |
| An end crosses the opening in steps of 1.5 or 3 m (`lip.cc`), 2,880 ropes: snapped although they hold in 20 mm steps | 229 | 253 | 2 |
| same: a rope on the lip it did not leave by | 74 | 98 | 0 |

On a level 270-degree pipe `rimfirst.cc` snaps 85, all before a bend exists (the figure of ISSUE 26-12-22-65).
Bit for bit as today: `rimfirst.cc` on a level half pipe, `contract.cc`, `back.cc`, `sweep.cc` (180, 225, 270 degrees; slopes 0 and +-0.152), `world.cc` and `trial.cc` on eight maps (7,669 ropes).
With the change loaded `grapple_step_test` (132), `grapple_test`, `rope_deployable_test`, `kernel_identity_test`, `tutorial_map_test` and `director_test` pass.
Not measured: the cost of one update; the change adds no sweep and no solve.

### Blast radius

`grapple_step.hpp` belongs to `//src/unbound/physics:sim` (472 dependents); only comments change there. Two code files, one test file each for the rope and the cast. About 20 coder turns.

### Derived data

None. Both kernel hashes stay; one that moves is a finding.

## Acceptance criteria

- `passedSweepEnd` takes the end from its caller, and `shellWithRims` derives it from `pivot.winding` alone.
- The scene "rim first" of the test contract holds on all its pipes.
- Both kernel hashes and all existing rope tests are unchanged.
- The Doxygen names no nearer end and no observed angle.

## Test contract

`grapple_step_test`, through `updateRopePivots`:

- Rim first, then the shell, on sloped pipes: outer radius 6000 and 12,500 mm, wall 300, length 40,000, centre height twice the outer radius R, sweep 225 and 270 degrees about straight down, slope +-0.092 and +-0.152, flat and rounded. One end rests 1500 mm above the height of the sweep's ends, x = +-0.2 R; the other goes from (R + 1000, 1000 above that height) straight down to R below the centre, then to (0, R + 1000 below the centre), all at y = 0, in steps of 20 and 300 mm. Either end moves. No snap; at the end one shell and one rim pivot with the same winding, the rim that of the +x lip.
- Across the opening in one tick, same pipes: a rope from (-R - 2000, R / 2 below the centre) round the bottom of the shell; the other end moves 500 mm outside the shell in small steps to a tenth of the opening past the +x lip, then in one step to six tenths. No snap, and the rim is that of the +x lip. Either end moves.
- A rope on a rounded lip that then reaches the edge of a box snaps (one `k_edge`).
- A far leg behind a round pivot that meets another structure bends there, or snaps when that needs a second `k_edge`.

`grapple_test`, `grappleCast`: a plate in front of a dropped flag's pole wins, one behind it loses.

Not to be tested: the 0.1 rad limit, the angle at which the rim joins, anything on a bend.

## Playtest steps

None of its own; P-WPN-108 in the runway covers ropes at pipes.

## Sequencing

1. `passedSweepEnd` and `shellWithRims`.
2. The Doxygen.

Before `PLAN-physics-exact-cleanup.md`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no public signature changes).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (`probes/rope-lip-winding-1`, `BASE`); derived data is listed.
- [x] Playtest steps hold only what a human must see: none.
- [x] Playtest and issue IDs are free or exist; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
