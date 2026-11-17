# PLAN-pack-box-prune: the box model's backpack ends at the stow floor

Status: ready
Pair: low
Backlog source: docs/backlog/improve-visual-fidelity-body-modelling.md (thruster firing); developer decision of 2026-11-17 in `docs/plans/PLAN-RUNWAY-visual-fidelity.md` ("the backpack should have been pruned back to go not deeper than the light stow")
Concept sources: none (body model geometry; no `guidance/` row gives the pack's extent, no deviation file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The box model's `k_backpack` part reaches below the stow floor on the medium (bottom 915 mm, floor 1131 mm) and on the heavy (1163 against 1211), where nothing of a pack is drawn any more.
The thruster firing rule treats that box as an obstacle, so on the medium it stops both mains' straight-down flames 70 to 100 mm below the pods at 2 to 3 degrees of forward lean, before the legs do.
Both bottoms move up to the stow floor, as the light's already is. This is the prerequisite of the flight-pose and foot-thruster plan: after it the medium's mains are limited by the same things as the other suits'.

## Scope

- In: `backpack_bottom_up` of the medium and heavy rows equals their stow floor.
- In: the three comments that describe the old extent, and the tasset's exhaust bound, which the medium's newly firable column touches.
- Out: `derivedStowFloor`, the stow floor's value (unchanged on every suit), `k_pack_bottom_up_cap`, the light row.
- Out: the pack spine (`packSpinePart`), the drawn pack and ridge: their geometry does not change (see Design).
- Out: foot thrusters, leg poses, the firing rule itself.

## Current state

- `unbound/modelling/suit/suit_geometry.hpp`, `k_suit_geometry_inputs`: `.backpack_bottom_up = 1010 * mm` (light), `915 * mm` (medium), `1163 * mm` (heavy); each literal occurs once. `k_pack_bottom_up_cap` is `{1090, 1215, 1345}` and static_asserted per row.
- `derivedStowFloor(body, layout)` (same file) is `max(bodyLandmarks(body).backpack_bottom, highest main centre + pod radius)`, capped below the pack's top: 1010, 1131, 1211. The medium's and heavy's come from their mains (1091 + 40, 1171 + 40), so raising the pack bottom to exactly these values leaves the floor where it is.
- `unbound/modelling/suit/body.hpp` builds the `k_backpack` box from `bodyLandmarks(p).backpack_bottom` to `backpack_top`; `animation/thruster_exhaust.hpp` `isThrusterObstacle` includes `k_backpack`.
- `unbound/modelling/suit/body_proportions.hpp`, the `BodyProportions` comment: "its bottom face at `backpack_bottom_up` (on the inner mains)".
- `src/unbound/animation/pack_shell.hpp`, `packSpinePart`: the spine's bottom face is moved to the lowest chest main's centre whatever the pack's bottom is: "lowered where the mains hang below the pack (light, heavy), raised where the pack reaches below them (medium: ...)".
- `src/unbound/render/suit_mesh.hpp`: `k_tasset_column_overlap_mm = 8.0`, "an accepted overlap (the heavy's tassets beside its waist orbs)"; the torso clearance clause of `buildSuitMeshes` names it.

## Design

Two literals in one row table, three comments, one bound. No new code.

- Medium `.backpack_bottom_up = 1131 * mm`, heavy `.backpack_bottom_up = 1211 * mm`.
- The pack spine does not move: its bottom face is set to the lowest chest main's centre (1021 and 1101), and the offsets it is built from stay even (medium `1131 - 1021 = 110`, heavy `1211 - 1101 = 110`), so `packSpinePart` returns the same part as before; only the direction named in its comment changes (every shipped suit is now "lowered").
- With the box gone from under the medium's pods, more of the medium's rest exhaust columns are firable (`suitExhaustRays`), and its rigid tasset reaches up to 12.1 mm into one of them. The developer accepted a slight reach of the tasset into an exhaust column (runway decision 19); the bound rises from 8 to 14 mm.

Probe `generated/probe/pack-prune-1/` (BASE `4d8a370`, both literals changed, `bazel test //...`): the tree compiles, every static_assert holds, the stow floors print 1010 / 1131 / 1211 as before, 730 of 733 targets pass. Failing: `pack_shell_test` (one case, a coverage guard that wants a suit whose pack is raised to its mains: none is any more), `suit_mesh_test` (one case, the medium's tasset 9.4 to 12.1 mm inside a firable column against the 8 mm bound), `region_test` (a timeout under load; passes alone in 70 s). No hash, hold table, tube table or layout test moved. Lean a main tolerates for a straight-down flame under the production functions with the foot pods ignored: medium 4 and 4 degrees (stopped by the body, as the light's 4; before the change 3 and 2, stopped by the backpack box); with the foot pods the medium's mains are still stopped at 1 and 0 degrees by its rear foot pod, which the follow-up plan moves.

### Public API sketch

`unbound/modelling/suit/body_proportions.hpp`, in the `BodyProportions` comment: "never inflated: its bottom face at `backpack_bottom_up` (the stow floor on every shipped row: nothing of the pack reaches below the stowed guns), its top face at `yoke_bottom_up`".

`src/unbound/animation/pack_shell.hpp`, `packSpinePart`, last sentence: "... and its bottom face lies at or below every chest main's centre, less than 2 mm below the lowest: lowered where the mains hang below the pack (every shipped suit), raised where a pack reaches below them. Pure."

`src/unbound/render/suit_mesh.hpp`:

```cpp
/// \brief How deep (mm) a hip tasset vertex may lie inside a firable rest exhaust column: an
///   accepted overlap (the heavy's tassets beside its waist orbs, the medium's beside its
///   mains).
inline constexpr double k_tasset_column_overlap_mm = 14.0;
```

and in the torso clearance clause "(the heavy's waist orbs fire down beside the tassets)" becomes "(the heavy's waist orbs and the medium's mains fire down beside the tassets)".

### Blast radius

- `suit_geometry.hpp` and `body_proportions.hpp` (`//unbound/modelling:suit`): included by almost the whole tree; this plan is that one small step and nothing else. `pack_shell.hpp` and `suit_mesh.hpp`: comment and one constant.
- Size: 4 files, about 15 coder turns; one full rebuild.

### Derived data

- Kernel hash, snapshot version, hold tables, tube tables, arm layouts, baked maps: unchanged (the probe's full suite pins them and passed).
- The thruster clearance tables and `suitExhaustRays` are computed at start-up; they change for the medium.
- Tests whose contract changes (the tester's): `src/unbound/animation/pack_shell_test.cc` `PackSpinePartTest.ThePackIsLoweredToOrRaisedToItsLowestChestMain` (its guard that a raised pack is exercised on a shipped suit), `src/unbound/render/suit_mesh_test.cc` `NoPelvisOrThighArmourVertexMeetsAnExhaustAStowOrAnOrb` (reads the constant; margin on the medium 1.9 mm, on the heavy 8.0 mm).

## Acceptance criteria

- `bodyLandmarks(row.body_proportions).backpack_bottom == stow_floor_up` on the light, medium and heavy rows.
- `suitGeometry(s).stow_floor_up` is 1010, 1131, 1211 mm as before (the commit changes no other field of any row).
- `packSpinePart(s)` equals the parent commit's on every suit.
- On the medium, `exhaustClearsBody` holds for both right mains along the straight-down exhaust tilted forward by 0 to 4 degrees; on the parent commit it fails at 4 degrees (pod 1) and from 3 degrees (pod 3).
- Every pelvis and thigh armour vertex meets the torso clearance clause with `k_tasset_column_overlap_mm` on every suit.
- The three comments read as sketched.

## Test contract

- `bodyLandmarks` / `suitGeometry`: the relation "pack bottom equals the stow floor" for every shipped row (a relation, not the literals); the stow floor still equals `derivedStowFloor`.
- `packSpinePart`: bottom face at or below every chest main's centre, less than 2 mm below the lowest, on every suit; the "raised" class is exercised with a constructed part or proportions where the header allows it, else dropped with the guard (no shipped suit has it).
- `exhaustClearsBody`: for each suit's right mains, the straight-down exhaust and the same tilted forward by 2 and 4 degrees clear the body (the feet's pods are not part of this function).
- `buildSuitMeshes`: the torso clearance clause as documented, tasset vertices against `k_tasset_column_overlap_mm`.
- Smoke: `buildThrusterClearance` and `suitExhaustRays` for every suit return without violating `suitThrusterFieldViolations`' existing expectation.
- Not to be tested: the row literals, the measured 12.1 mm, the count of firable columns.

## Playtest steps

- P-REN-97 Medium tasset and mains (DEEP medium, `tools/scene_viewer/scenes/thruster_b_jet_up.sh` and in game, jetting straight up while standing, from behind and from the side): the mains' flames run down behind the hips as before. Correct: at most a brush of a main's flame along the rear edge of the hip tasset. Wrong: a flame visibly through the middle of a tasset plate; a pack or ridge drawn lower or shorter than before. Nothing else should look different: the mains still go dark as soon as the body leans forward (the follow-up plan).

## Sequencing

1. The two literals, the three comments and the constant, in one commit. `bazel build //...` rebuilds most of the tree once.

Not in parallel with another plan that edits `suit_geometry.hpp` or `suit_mesh.hpp`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no simulation input changes; the suite's hash tests passed on the probe).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established: which of the medium's jet directions the tasset now reaches into and how it looks (the prober cannot render); whether anything else is still drawn from the box's old lower part (every mesh test but the tasset one passed, which says no test knows of it).
