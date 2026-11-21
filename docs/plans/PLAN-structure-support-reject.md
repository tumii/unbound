# PLAN-structure-support-reject: bounding-sphere reject in the structure support query

Status: ready
Pair: low
Backlog source: ISSUE 26-07-31-02 item (a) (structure queries without broad phase), and the classic interior import (PLAN-classic-interior-shapes) that raises `t2_katabatic` to about 1350 structures. Developer decision in the planning session: fix the structure query cost before the import.
Concept sources: none (performance; no gameplay change)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

With 1352 structures on Katabatic, `classifyStructureSupport` alone costs 92 % of the sim tick. It runs the full capsule-structure overlap test on every solid, twice per agent per tick: from `step` and from `startSupport`, via `classifyFaceSupport`. The sibling query `queryStructureContacts` already rejects distant solids by bounding sphere first. The same reject here takes the Katabatic tick from 3.95 ms to 0.56 ms of the 10 ms budget, without changing a single result. The classic interior maps then become playable without a spatial index.

## Scope

- In:
  - The bounding-sphere reject in `classifyStructureSupport` (`src/unbound/physics/surface_contact.cpp`).
  - ISSUE 26-07-31-02 item (a) is marked done, with the measured numbers.
- Out (follow-ups, do not add):
  - A structure grid or other spatial index. Deferred: at 2692 structures the tick is still 1.16 ms (round 3 below).
  - Rejects in `nearestStructureSurface` or `sweptStructureContacts`. Callgrind shows them at 0.00 % and 4.99 % of `stepWorld`, the latter already pruned by `queryStructureContacts`.
  - The overlays thread's `clearanceAlong` recomputing `structureBounds` for every structure on every call (laser and ballistic previews). That is a client cost of 28 % of the bench's instructions; it gets an issue, not this plan.
  - Any header change.

## Current state

- **`classifyStructureSupport`** (`src/unbound/physics/surface_contact.cpp`):
  - It computes `probe_radius = radius + k_ground_epsilon_mm * mm`, then, for every solid in `solids`, calls `capsuleStructureOverlap(capsule_bottom, capsule_top, probe_radius, s, ...)`.
  - It then applies `ledgeAwareNormal` and `faceSupportsBody`, and keeps the deepest supporting face (strict `>` on penetration, so the first solid in span order wins a tie).
  - There is no reject.
- **`queryStructureContacts`** in the same file already does the reject:
  - `body_center = (capsule_bottom + capsule_top) * 0.5`;
  - `body_reach = magnitude(capsule_top - capsule_bottom) * 0.5 + radius`;
  - skip a solid when `dot(bound.center - body_center, bound.center - body_center) > (bound.radius + body_reach)^2`, with `bound = boundingSphere(s)`.
  - `boundingSphere` is documented as conservative: "the whole shape lies inside it" (`surface_contact.hpp`).
- **Call path.** `classifyFaceSupport` (`physics/volume_contact.cpp`) calls `classifyStructureSupport` with `map.structures`. Its callers are `step` and `agent_drive.cpp` `startSupport`.
- **ISSUE 26-07-31-02** (a) asks to "Measure before building" a grid. This plan records the measurement and the cheap fix.

## Design

### Probe results

All rounds are at `BASE` 857bd051ab6ffc14d00b43613fd1f6b6b87f3e79.

- **Setup.** 16 agents strafe at the two Katabatic bases with lasers, 6 s of game time (`tools/bench`).
  - "x1" is `katabatic_t2` plus the 1340 outer-shell interior boxes of PLAN-classic-interior-shapes (1352 structures).
  - "x2" doubles those boxes (2692 structures).
- **`generated/probe/broadphase-1/`.** The sim frame mean is 0.092 ms on base and 4.112 ms on x1. 99 % of the growth is in `sim.agents`. No client-thread scope grows by 1 ms or more.
- **`generated/probe/broadphase-2/`** (callgrind on x1).
  - `classifyFaceSupport` is 92.3 % of `stepWorld`'s instructions: 26.0 M `capsuleStructureOverlap` calls at about 1180 Ir each.
  - `queryStructureContacts` is 6.5 %, and its `boundingSphere` reject costs about 48 Ir per solid.
- **`generated/probe/broadphase-3/`** (this plan's change, applied verbatim).
  - The sim frame mean, min of 3 repeats: base 0.054 ms, x1 0.561 ms, x2 1.155 ms. Before the change, measured in the same session: base 0.074 ms, x1 3.952 ms.
  - The new function against a verbatim copy of the old loop, on 73 008 capsules around all 1352 structures of x1: 42 610 supported, 0 mismatches in `supported`, normal and height.
  - All 98 physics tests pass.
  - The base row is noisy at 0.02 ms (round 1's base was 0.092 ms).

### Change

In `classifyStructureSupport`, before the loop, compute the body's bounding sphere at the inflated radius. Then skip every solid whose bounding sphere does not meet it, exactly as `queryStructureContacts` does but with `probe_radius`:

```cpp
    double best_penetration_mm = -1.0;
    // The body's bounding sphere at the inflated probe radius, the same reject
    // queryStructureContacts uses: an overlap with the probe capsule implies the spheres meet.
    Vec3<Length> const body_center = (capsule_bottom + capsule_top) * 0.5;
    Length const body_reach = magnitude(capsule_top - capsule_bottom) * 0.5 + probe_radius;
    for (StructurePrimitive const& s : solids) {
        BoundingSphere const bound = boundingSphere(s);
        Length const sum = bound.radius + body_reach;
        if (dot(bound.center - body_center, bound.center - body_center) > sum * sum) continue;
        SurfaceContact contact;
        // ... unchanged
```

The reject is conservative. The probe capsule lies inside the body sphere, the solid inside its bounding sphere, and an overlap needs the two to meet. So the set of solids that reach the unchanged test is a superset of those that can support, in the same span order. The result, including tie order, is identical. The header and its Doxygen are unchanged: the contract does not change.

### Public API sketch

Unchanged. `classifyStructureSupport(std::span<StructurePrimitive const>, Vec3<Length> const&, Vec3<Length> const&, Length)` keeps its declaration and Doxygen in `src/unbound/physics/surface_contact.hpp`.

### Blast radius

- Only `src/unbound/physics/surface_contact.cpp` (target `//src/unbound/physics:sim`) changes. No header changes.
- One file compiles; the 285 dependents of `physics:sim` relink.
- Size: 1 code file plus the issue file, about 10 to 20 coder turns.

### Derived data

None:
- no wire, snapshot, map or kernel-hash change;
- results are identical by construction and by probe;
- replays and client prediction are unaffected.

## Acceptance criteria

1. `classifyStructureSupport` skips a solid exactly when `dot(boundingSphere(s).center - body_center, same) > (boundingSphere(s).radius + body_reach)^2`, with `body_reach = |capsule_top - capsule_bottom| / 2 + radius + k_ground_epsilon_mm`. Nothing else in the function changes.
2. `src/unbound/physics/surface_contact.hpp` is unchanged.
3. `tools/run_tests.sh` is green.
4. ISSUE 26-07-31-02 item (a) is checked off and states the measurement:
   - 1352 structures: sim frame 3.95 ms before, 0.56 ms after; 2692 structures: 1.16 ms;
   - the probe paths `generated/probe/broadphase-1/` to `-3/`;
   - "a structure grid is not needed below about 2700 structures".
   The issue file stays open for item (b).
5. A new low issue records the overlays-side `clearanceAlong` cost: `structureBounds` for every structure on every call, 15.2 M calls in a 6 s bench on 1352 structures, 28 % of the bench's instructions on the overlays worker (`generated/probe/broadphase-2/`). It is linked from `world/jet_clearance.cpp` `clearanceAlong` with `// ISSUE <id> ...`.

## Test contract

`classifyStructureSupport`'s contract is unchanged. The new tests pin that the reject uses the inflated radius and keeps results:
- **Sphere structure (its bounding sphere is exact, so the reject is tight).** A capsule degenerate to a sphere of radius 300 mm, directly above the sphere structure's pole:
  - feet 1 mm above the pole (`k_ground_epsilon_mm - 1`): supported, normal (0, 0, 1);
  - feet 3 mm above (`k_ground_epsilon_mm + 1`): not supported.
- **A far solid listed before a supporting one.** A far solid first, then a box the capsule stands on: supported by the box, the same height as with the box alone.
- **Equal-penetration tie between two identical boxes.** The result equals the single-box result. This guards span-order tie behaviour.
- **Empty span:** not supported.
- **Not tested:** timing, `boundingSphere` radii.

## Playtest steps

None. Behaviour is identical by construction. The classic interior plan's playtest covers frame rate on the large maps.

## Sequencing

1. The edit in `surface_contact.cpp` (one commit).
2. ISSUE 26-07-31-02 (a) update, the new `clearanceAlong` issue and its code link (one commit).

This plan can run in parallel with any plan that does not touch `physics/surface_contact.cpp`. It must land before PLAN-classic-interior-shapes.

## Out of scope / follow-ups

- **Structure grid.** Revisit when a map passes about 2700 structures, or when a bench shows `classifyStructureSupport` over 1 ms.
- **`clearanceAlong` bounds.** Per-call `structureBounds` on the overlays thread (the new issue). A per-map bounds cache would fit there.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No API change.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] The performance premise carries probe results (`generated/probe/broadphase-1/` to `-3/`, BASE 857bd051) with passed sanity lines; derived data is listed.
- [x] No playtest; issue 26-07-31-02 exists; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; no header edit.
- [x] Simulation invariants hold (pure, identical results).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
