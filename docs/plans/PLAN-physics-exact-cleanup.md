# PLAN-physics-exact-cleanup: comments and tests left over from the exact-contact series

Status: ready
Branch: feature/physics-exact
Pair: low
Backlog source: none; piece PX-11 of `PLAN-RUNWAY-physics-exact.md`, its section "Leftovers for the cleanup plan"
Concept sources: none
Owner of the plan: planner + developer.

## Goal

The comments of the series say what the code does, and the tests its reviews missed exist, before the branch merges.

## Scope

- In: the comment edits under "Design" (coder) and the test edits under "Test contract" (tester).
- Out: any change of behaviour. The rope entries of the list are in `PLAN-rope-lip-by-winding.md`.

Entries of the list that are dropped:

| Entry | Why |
|---|---|
| `ballisticFlight` on `freeFlightStep` instead of its own integration | its results change in the last bits and the scan takes 1.7 times as long (`probes/rope-lip-winding-1/ba.cc`, `ba2.cpp`); a test ties the two instead |
| Rounding to stored units in three files; `asLengths` and `toLength` in three | three lines each; a shared helper would be one more header for them |
| `readSection` beside `arcSectionOf` | the comment and `first_hit_march_test` tie them |
| `SolidSet::single` without a production caller | it has seven, in `projectile.cpp` and `touched_solids.cpp` |
| Step 4 of `updateRopePivots`, "clip slightly" | the sentence is gone; the present one is right |
| `touchedSolids` and a motion parallel to a face; comments broken in `touched_solids.cpp` and `.hpp` | both already right in the code |
| The grenade smoke probes half the radius | on purpose, its comment gives the reason |
| The 1.3 us point in `ubd_rabbit_hole`; commit b22c3f3f6; PX-1's speed-up | nothing to edit |

## Current state

Each place was read at `a7b535b73`; the edits below name it.

## Design

Comments only. Say the content, wrapped by the formatter; do not break a sentence.

1. `tools/bench/scenarios/skatepark_rope.sh`, header: `UNTIL_MS` "(10000, at least 2700: the ropes' step back ends there)".
2. `src/unbound/physics/ski_field.hpp`, `SkiSurface::distance_exact`: "whose distance can read longer the longer the range". `skiSurfaceWithin`, end of the `\detail`: the gap formula holds over such an arc's length; beside its end face and where the normal is level the distance reads exact.
3. `src/unbound/physics/ski_approach.hpp`, `skiApproachIsIdle`: "because its distance can read longer".
4. `src/unbound/physics/body_contacts.cpp`, `endContacts`: put the `\detail` back into whole lines ("... is grazing when its solid is neither in `touched`, the solids the last leg started at, nor the one it hit.").
5. `src/unbound/physics/collision.hpp`:
   - `capsuleArcOverlap`, "the normal from the nearest solid point toward the axis": add "(+z in the cross-section when the two coincide within the arc's length)".
   - `capsuleFrustumOverlap`, "on the frustum's own axis (d == 0) world +x stands in for it": add that a level way out then leads along world -x.
   - `capsuleSphereOverlap`, after "can still be inside after the push": with b the length of the axis below the centre, ceil(b / (`sphere.radius_mm` + `radius`)) + 1 pushes part the two.
6. `unbound/state/agent.hpp`, `hook_velocity`: "`k_attached` to a `k_deployable`: the velocity at which `anchor` moved with the deployable over the last tick (`carryRopeAnchors`), zero at rest". A commit of its own.

### Blast radius

Six headers and sources and one script, comments only. `//unbound/state:agent` has 966 dependents, so step 6 rebuilds most of the tree once. The tests touch nine files. That is more than a dozen files in all, but every edit is one place. About 15 coder turns.

### Derived data

None. Both kernel hashes stay.

## Acceptance criteria

- `git diff` of the coder's commits holds comment lines only.
- Every entry of the runway's list is done here, done in `PLAN-rope-lip-by-winding.md`, or in the table above.

## Test contract

Changes to existing tests:

- `ballistic_aim_test`, `TheStoredMortarShellPassesAReachableMarkWithinCentimetres`: drop `EXPECT_GE(f.height_error_mm, 0.0)` and its comment; `ballisticLaunchDirection` allows a stored round below the mark ("No midpoint above"). The bound of 25 mm either way stays.
- `free_flight_test`, `EqualsTheRoundStepProjectileFliesOnEveryTick`: a round that leaves the map early no longer passes by itself: when the loop ends before `k_ticks`, the next `storedFlightStep` lies outside the map's extent.
- `surface_contact_test`, `ABodySphereTouchingABoundingSphereAndOneMillimetreFartherMatch`: the grid files a structure by `structureGridBox`, so the body touches that box, not the bounding sphere: at the middle of each of its faces, touching and 1 mm farther. Rename it accordingly.
- `structure_grid_test`: `shapeOf` gets `k_capsule` (radius `size` / 3, half height `size`, pitch `tilt`, roll 0), `allKinds` lists it, "six kinds" becomes "seven kinds".
- `authored_actions_test`, `AStraightUpDashCostsTheSuitDashCostForEverySuit`: one tick of regeneration rounds up (a medium suit's 7.5 can add 8).
- `agent_push_test`, `TwoAgentsOnOneSpotEndSideBySideOnTheFloorForEverySuitPair`: drop `again` and the second `collide`; GUIDELINES forbids the call-twice test.
- `round_first_hit_test`, `round_joint_test`, `round_on_deployable_test`: each trailing comment goes on the line above.

New tests:

- `ballisticFlight` with `k_none`: `closest_mm` and `height_error_mm` equal those read off a loop of `freeFlightStep` from the same launch, within 1e-3 mm, for a body with gravity and drag and one with neither. (The two differ by at most 2.1e-8 mm over 11,316 flights of up to 1000 ticks.)
- `ballisticFlight` with `k_stored`: `closest_mm` and `range_mm` equal those read off a loop of `storedFlightStep` from the rounded launch, reached and out of reach.
- `rope_deployable_test`, through `stepWorld`: a rope on a mine that detonates out of reach of the rope, and one on a protector its owner replaces, let go when `applyGrappleTethers`' Doxygen says so, without the arm's cooldown.

Not to be tested: anything the comment edits describe that has a test already.

## Playtest steps

None.

## Sequencing

After `PLAN-rope-lip-by-winding.md`. Steps 1 to 5 in one commit, step 6 in another.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no API changes).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed.
- [x] Playtest steps hold only what a human must see: none.
- [x] Playtest and issue IDs are free or exist; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the size limit is exceeded in files, not in work, and the plan says so.
- [x] Simulation invariants in GUIDELINES.md hold.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
