# PLAN-unstructured-collision: capsule contact in the sim, no lock on unstructured terrain

Status: ready (starts after `PLAN-unstructured-data` is on `main`)
Pair: normal
Backlog source: none (the developer's draft, quoted in `PLAN-unstructured-data.md`)
Concept sources: none. No `guidance/` row covers natural terrain or the wall lock's surfaces.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 2 of the unstructured-terrain series (part 1: `PLAN-unstructured-data`, which adds `StructureKind::k_capsule`, `StructureSurface`, `MapFeature` and the capsule's world geometry).

Decisions taken with the developer:
- Bodies stand and ski on unstructured terrain exactly as on any structure.
- "You cannot attach to them" means the wall lock only. A lock never opens on the face of an unstructured solid, and a held lock ends when its surface becomes one.
- The grapple hook still hooks unstructured solids, and its rope wraps round them.

## Goal

A capsule solid is as real to the sim as every other structure kind. Bodies collide with it; rounds, the grapple hook and rope legs hit it; the rope wraps round its side. A wall lock never forms on rocks, cliffs or crystals. After this plan the authoring plan can put rocks into maps and they play correctly.

## Scope

- In:
  - `capsuleCapsuleSolidOverlap` and its case in `capsuleStructureOverlap`. Every body, round, hook, rope-leg, support, ski-surface and nearest-surface query reaches capsules through that one dispatcher.
  - Capsule `k_round` rope pivots in `kinematics/rope.cpp` `ropePivotAxis`.
  - Capsule cases in `physics/grapple_step.cpp` (owner and far leg classification, anchor-structure entry).
  - `SkiSurface::solid_surface` and the one lock-face predicate `skiSurfaceTakesLock`, read by `skiTickStart` (lock opening), `skiTickEnd` (lock holding) and `skiLockFaceNear` (the attach arrow).
- Out (the coder must not touch these):
  - Spawn heights, column span, 2D slice, 3D mesh (part 3, `PLAN-unstructured-draw`).
  - Manifest, bake, dev map (part 4). Meshes, glow, light (part 5).
  - The step-up and support rules: they are geometric (`classifyLedgeContact` reads `structureContainsPoint` and `nearestStructureSurface`) and take the capsule unchanged. A capsule's curved side behaves as a sphere's or a lying pipe's does today (ISSUE 26-11-18-15 stays open).
  - `unbound/state/rope.hpp`'s `RopePivotKind` comment ("`k_round` the side of a frustum or a sphere"). Editing it rebuilds nearly the whole tree; it is recorded below as a follow-up.
  - Rope edges on tilted boxes and wedges (`rope.cpp` `localToWorld` is yaw-only). This is a separate gap, see follow-ups.

## Current state

- `physics/collision.cpp:1194` `capsuleStructureOverlap` switches on `structure.kind` (box … bend) and returns `false` for any other kind. So after part 1 a capsule is not solid to bodies or rounds, and the build warns there.
- Every structure contact in the sim goes through that dispatcher:
  - `physics/surface_contact.cpp` lines 46, 81, 106: `queryStructureContacts`, `classifyStructureSupport`, `nearestStructureSurface`. A round is the degenerate capsule `bottom == top`.
  - `sweptStructureContacts` (body sweeps, round sweeps), `physics/grapple.cpp:71` (hook flight) and `grapple_step.cpp` `sweepLeg` (rope legs) use those.
  - `ski_field.cpp` `skiSurfaceWithin` reads `queryStructureContacts` plus `ledgeAwareNormal`.
- `physics/collision.cpp:304` `capsuleCapsuleOverlap` already finds the closest points of two arbitrary segments (Ericson's ClosestPtSegmentSegment, `double` math, degenerate segments handled). Parallel axes take `s = 0`, a deterministic choice. `collision.cpp` includes `world/structure_frame.hpp` (line 15), so `structureAxes` is reachable with no new BUILD edge.
- `kinematics/rope.cpp:120` `ropePivotAxis`:
  - `k_edge` for box and wedge, through a yaw-only `localToWorld`;
  - `k_round` feature 0 for frustum (`frustumSide`: vertical axis, extent `[0, 2 hz]`) and sphere;
  - `std::nullopt` otherwise.
  - `//unbound/kinematics:rope` depends only on `common`, `state` and `structure`; kinematics may not depend on `world` (MAP, assertion 10).
- `physics/grapple_step.cpp`:
  - `classifyContact` (line 300) switches on kind: frustum `k_round` inside its z-range less a rope radius, else `k_point`; sphere `k_round`; arc and bend `k_point`. It returns `nullopt` (a snap) for any other kind.
  - `insertionSolve` (line 250) tries one winding for a sphere, both otherwise.
  - `wrapAnchorStructure` (line 384) switch: arc and bend snap; frustum caps get a rim point; box, wedge, frustum side and sphere go through `classifyContact`.
  - The contract is `updateRopePivots` in `grapple_step.hpp` lines 73–133.
- Lock gating (`physics/ski_step.cpp`):
  - `skiTickStart` line 33: `lock_wanted = … && ski0.found && isSkiLockFace(ski0.normal, up) && …`.
  - `skiTickEnd` line 187: `end.locked = start.lock && !jumped && end.surface.found && isSkiLockFace(end.surface.normal, start.up) && attach_held`.
  - `ski_field.cpp:232` `skiLockFaceNear` (the attach arrow): `!surface.found || !isSkiLockFace(surface.normal, up)`.
  - `SkiSurface` (`ski_field.hpp:22`) is `{found, kind, normal, distance}`. `skiSurfaceWithin` builds it positionally (`SkiSurface{true, kind, normal, distance}`) and records the winning solid's index only in its private `SkiCandidate`.
- Baseline for the smoke test: `physics/ski_step_test.cc` `SkiStepTest.SkiAndAttachBesideAPlumbWallLock`. With the `flatWithWall()` box, `besideWall(suit, layerMm())` and `skiAttach(k_yaw_py)`, one step locks for every suit.
- Kernel identity scenarios (`physics/kernel_identity_test.cc`) contain no capsule and no unstructured solid.

## Design

Modules: `src/unbound/physics` (`:types` header `collision.hpp`; `:sim` `collision.cpp`, `ski_field`, `ski_step`, `grapple_step`) and `//unbound/kinematics:rope`. There are no new BUILD edges and no new targets.

### Capsule contact (one formula for outside and inside)

- Solid axis `[P−, P+]`, `P± = centre ± half_z_mm · a`, with `a = structureAxes(capsule).z` (part 1).
- Let A (on the body's axis segment) and B (on `[P−, P+]`) be the closest pair, found by the same segment-segment routine `capsuleCapsuleOverlap` uses (factor it into a private helper both call; `capsuleCapsuleOverlap`'s results must stay bit-identical). Let `d = |A − B|`.
- Overlap when `d < radius + capsule.radius_mm`, strictly. Then:
  - `normal = (A − B) / d`, or world `+z` when `d == 0`;
  - `penetration = radius + capsule.radius_mm − d`;
  - `contact = B + normal · capsule.radius_mm`.
- This is the other kinds' outside rule (`radius − distance to the solid`, with distance `d − capsule.radius_mm`). It is also their inside rule (`radius + depth`, with depth `capsule.radius_mm − d`, the exit point on the surface). One formula covers both.

### Rope round a capsule

- `ropePivotAxis(capsule, k_round, 0, …)`:
  - `origin = centre − half_z_mm · a`;
  - `direction = a`;
  - extent `[0, 2·half_z_mm]`;
  - `radius = radius_mm + rope_radius_mm`.
- The axis formula `a = (cos yaw · sin pitch, sin yaw · sin pitch, cos pitch)` is written out in `rope.cpp`, because kinematics cannot reach `world/structure_frame`. A physics test pins it equal to `structureAxes(s).z`.
- `grapple_step.cpp` `classifyContact`, capsule case: take `axis = ropePivotAxis(capsule, k_round, 0, A, P, k_rope_radius_mm)` and `t = dot(c − axis.origin, axis.direction)`.
  - When `k_rope_radius_mm < t < 2·half_z_mm − k_rope_radius_mm`, the result is `insertionSolve(…, k_round, 0, …)` with both windings.
  - Otherwise it is `pointPivot(index, c + n · k_rope_radius_mm)`.
  - This mirrors the frustum's side-or-cap rule. A capsule with `half_z_mm` at or below `k_rope_radius_mm` always takes the point pivot.
- `wrapAnchorStructure`: `k_capsule` joins the box/wedge/sphere group (`classifyContact`).

### Lock rule

- `SkiSurface` gains `solid_surface`. In `skiSurfaceWithin`, a `k_structure` candidate carries `solids[contact.solid_index].surface`. Terrain, region and "nothing found" carry `k_structured`. The nearest-surface choice and its tie-breaks are unchanged.
- `skiSurfaceTakesLock(surface, up) = surface.found && isSkiLockFace(surface.normal, up) && surface.solid_surface != StructureSurface::k_unstructured`.
- It replaces the three `found && isSkiLockFace` tests above (`skiTickStart`, `skiTickEnd`, `skiLockFaceNear`). `isSkiLockFace` stays as the geometric part it uses.
- Consequences:
  - A lock never opens on an unstructured face.
  - A held lock ends on the tick its end-of-tick surface is an unstructured face, by the existing `skiTickEnd` rule.
  - The attach arrow never points at one. Client prediction runs the same `step()`, and the arrow reads the same predicate, so there is no second copy of the rule.
  - With attach held next to an unstructured face, the body behaves exactly as with attach released (the ski field, support and ski approach are unchanged).

Numbers: none new. `k_rope_radius_mm`, `isSkiLockFace`'s 60° band and every ski constant are reused as they are.

Wire, snapshot, replay, config, keys: none. `SkiSurface` is per-tick scratch, not state.

### Public API sketch

```cpp
// src/unbound/physics/collision.hpp
/// \brief Whether the capsule from `capsule_bottom` to `capsule_top` (radius `radius`) overlaps
///   `capsule` (a solid StructureKind::k_capsule).
/// \detail The solid is every point within capsule.radius_mm of its axis segment [P-, P+],
///   P+- = centre +- half_z_mm * a, a = structureAxes(capsule).z (world/structure_frame.hpp). With
///   A on the body's axis segment and B on [P-, P+] the closest pair of the two segments (the pair
///   capsuleCapsuleOverlap uses; for parallel overlapping axes, where several pairs are equally
///   close, that routine's deterministic choice) and d = |A - B|: true when d < radius +
///   capsule.radius_mm; then `*normal` = (A - B) / d (world +z when d == 0), `*penetration` =
///   radius + capsule.radius_mm - d, and `*contact_point` (when non-null) = B + normal *
///   capsule.radius_mm, the solid's surface point toward the body. So a body outside is pushed by
///   radius minus its axis's distance to the solid, and a body whose axis is inside by radius plus
///   the depth, out through the nearest surface point, as for the other kinds. Any orientation of
///   either axis; a sphere body (capsule_bottom == capsule_top) included. With half_z_mm == 0 the
///   results equal capsuleSphereOverlap's for the k_sphere of the same centre and radius (to
///   1e-9 mm and 1e-12). Outputs are written only on a true return.
/// \pre `capsule.kind == StructureKind::k_capsule`, `capsule.radius_mm > 0`,
///   `capsule.half_z_mm >= 0`, all fields finite.
bool capsuleCapsuleSolidOverlap(Vec3<Length> const& capsule_bottom,
                                Vec3<Length> const& capsule_top, Length radius,
                                StructurePrimitive const& capsule, Vec3<double>* normal,
                                Length* penetration, Vec3<Length>* contact_point);

// capsuleStructureOverlap: unchanged doc ("Returns exactly what the per-kind call returns");
// gains the k_capsule case.
```

```cpp
// unbound/kinematics/rope.hpp, ropePivotAxis \detail adds before "Every other ... nullopt":
///   Capsule (`k_capsule`), `k_round`, feature 0 (its side): origin = centre - half_z_mm * a,
///   direction = a = (cos(yaw_rad) sin(pitch_rad), sin(yaw_rad) sin(pitch_rad), cos(pitch_rad))
///   (the capsule's axis, structureAxes(s).z of world/structure_frame.hpp; roll_rad ignored),
///   extent [0, 2 half_z_mm], radius = radius_mm + rope_radius_mm.
```

```cpp
// src/unbound/physics/grapple_step.hpp, updateRopePivots \detail:
//   rule 3 adds, after "sphere: `k_round` feature 0.":
///      - capsule: with (origin, direction) of its `ropePivotAxis(k_round, 0)` and t = dot(c -
///        origin, direction): `k_round` feature 0 when t lies more than `rope_radius` inside
///        [0, 2 half_z_mm], else `k_point` at round(c + n * rope_radius).
//   rule 5's first bullet reads "box/wedge/frustum side/sphere/capsule".
//   The insertion-solve line keeps "(sphere +1 only)": a capsule tries both windings.
```

```cpp
// src/unbound/physics/ski_field.hpp
struct SkiSurface {
    bool found = false;
    SkiSurfaceKind kind = SkiSurfaceKind::k_none;
    Vec3<double> normal{0.0, 0.0, 1.0};
    Length distance{};
    /// For `kind == k_structure`, the `surface` of the solid that bears the field (a map structure
    /// or a deployable); k_structured for terrain, a region and when nothing is found.
    StructureSurface solid_surface = StructureSurface::k_structured;
};

// skiSurface / skiSurfaceWithin \detail add: "A structure candidate carries its solid's
//   `surface` as `solid_surface`; terrain and region candidates carry k_structured. The choice
//   and tie-breaks do not read it."

/// \brief Whether the ski surface `surface` can take a lock: `surface.found`,
///   `isSkiLockFace(surface.normal, up)`, and not the face of an unstructured solid
///   (`surface.solid_surface != StructureSurface::k_unstructured`).
/// \pre `up` is a unit vector.
/// \detail The one lock-face rule: step()'s lock opening (`skiTickStart`), lock holding
///   (`skiTickEnd`) and the attach arrow (`skiLockFaceNear`) all read it. Unstructured terrain
///   (rocks, cliffs, crystals) never takes a lock; bodies still stand and ski on it. A surface not
///   found is false whatever its other fields hold. Pure.
[[nodiscard]] bool skiSurfaceTakesLock(SkiSurface const& surface, Vec3<double> const& up);

// skiLockFaceNear \detail: "... when that surface skiSurfaceTakesLock, otherwise empty. ..."
```

```cpp
// src/unbound/physics/ski_step.hpp
// skiTickStart rule 4: `lock_wanted = !constraint.clamped() && attach && skiSurfaceTakesLock(s0,
//   up) && (prev.live.body.ski_locked || ...)`, the rest unchanged; add the sentence "An
//   unstructured face never takes a lock (skiSurfaceTakesLock)."
// skiTickEnd: `locked = start.lock && !jumped && skiSurfaceTakesLock(s1, up) &&
//   input.controls.attach_held`; add "so a lock riding onto an unstructured face ends on that
//   tick."
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/physics/collision.hpp` | `//src/unbound/physics:types` | 306 |
| `ski_field.hpp`, `ski_step.hpp`, `grapple_step.hpp` | `//src/unbound/physics:sim` | 296 |
| `unbound/kinematics/rope.hpp` | `//unbound/kinematics:rope` | 307 |

The union is 317 of 1600 targets. All four header edits are step 1, so that rebuild happens once; steps 2–4 change `.cpp` files only.

Size: 10 files (`collision`, `ski_field`, `ski_step`, `grapple_step`, `rope`, each `.hpp` and `.cpp`), 2 modules, about 60 coder turns.

### Derived data

- Kernel hash and ski-lock hash: unchanged. No scenario holds a capsule or an unstructured solid, and every structured path computes what it did (`solid_surface` is `k_structured` there, so `skiSurfaceTakesLock` equals the old test). `kernel_identity_test` passes unedited.
- Snapshot version, replay version, `.fpsmap`, STATUS version block: unchanged.
- Relation tests: none of body or placement numbers move.

## Acceptance criteria

1. `capsuleCapsuleSolidOverlap` exists as sketched, and `capsuleStructureOverlap` dispatches `k_capsule` to it. `capsuleCapsuleOverlap`'s existing tests pass unedited.
2. `ropePivotAxis` returns the capsule side axis for `(k_capsule, k_round, 0)` and `nullopt` for `(k_capsule, k_edge, any)` and `(k_capsule, k_round, 1)`.
3. `updateRopePivots` classifies a capsule contact as documented (rule 3 and rule 5). No contact with a capsule snaps the rope for being an unknown kind.
4. `SkiSurface::solid_surface` and `skiSurfaceTakesLock` exist as sketched. `skiTickStart`, `skiTickEnd` and `skiLockFaceNear` read the predicate, and `grep -n 'isSkiLockFace(' src/unbound/physics/ski_step.cpp` finds no call.
5. For every suit, the `flatWithWall` lock scenario locks with the wall structured and does not lock with the same wall `k_unstructured` (`ski_step_test`).
6. `skiTickEnd` with `start.lock` true ends the lock when the end surface is an unstructured lock face and keeps it on the structured twin (`ski_step_test`).
7. `kernel_identity_test` passes unedited. No pre-existing test expectation is edited.
8. No file listed under "Out" is changed. The merge-gate scripts pass.

## Test contract

`capsuleCapsuleSolidOverlap` (`collision.hpp`):
- Classes: body beside the side of an upright capsule; above its top cap; below its bottom cap; beside a pitched capsule (pitch ±0.6, yaw 1.0); on top of a lying capsule (pitch pi/2); body axis inside the solid; body axis crossing the solid's axis (`d == 0`, normal `+z`); a sphere body (`bottom == top`).
- Boundary at the strict `<`: separation `radius + capsule.radius_mm − 1e-3` mm overlaps, `+ 1e-3` mm does not.
- Relations:
  - normal is unit;
  - `contact` lies on the capsule surface (its distance to `[P−, P+]` equals `radius_mm` within 1e-6 mm);
  - moving the body by `normal · (penetration + 1e-3 mm)` makes the call return false;
  - `half_z_mm == 0` equals `capsuleSphereOverlap` for the same-centre sphere within 1e-9 mm and 1e-12;
  - a body beside the middle of an upright capsule gets the same normal and penetration as beside a cylinder (`k_frustum` with `top_radius_mm == radius_mm`) of the same radius and axis, within 1e-9.
- `capsuleStructureOverlap` on a capsule returns what `capsuleCapsuleSolidOverlap` returns.
- Precondition violations (radius 0, negative half_z) are undefined; do not test them.

`ropePivotAxis` (capsule):
- `direction == structureAxes(s).z` within 1e-12 for several yaw/pitch (a physics test, which reaches both `kinematics:rope` and `world:structure_frame`). Roll does not change the result.
- `origin == P−`; extent `[0, 2·half_z_mm]`; `radius == radius_mm + rope_radius_mm`.
- `nullopt` for `k_edge` and for feature 1.

`updateRopePivots` (capsule), through the public function with a hand-built `AgentGrapple` as the existing rope tests do:
- An owner leg passing round the middle of an upright capsule inserts one `k_round` pivot naming the capsule.
- A leg grazing the capsule within a rope radius of an end (`t` outside the band) inserts a `k_point` pivot.
- A capsule with `half_z_mm` at or below the rope radius inserts a `k_point`.
- The rope does not snap for any of these.
- Unwrapping: moving the owner end back to the straight line removes the `k_round` pivot (`holds` false).

`skiSurfaceWithin` / `skiSurface`:
- The `solid_surface` of a found structure surface equals that solid's `surface` (both values), and is `k_structured` for terrain, a region and not-found.
- With an unstructured solid replacing a structured one of the same geometry, `found`, `kind`, `normal` and `distance` are bit-identical.

`skiSurfaceTakesLock`:
- True for a found, structured face in the lock band.
- False for:
  - the same face unstructured;
  - not found;
  - a face outside the band (a floor, `dot(n, up) = 1`; a 55° slope);
  - an overhang beyond the slack.
- Terrain and region surfaces (always `k_structured`) follow `isSkiLockFace` alone.

`skiTickStart` / `skiTickEnd` / `skiLockFaceNear`:
- The twin scenario of criterion 5: the `flatWithWall` map with the wall's `surface` set to `k_unstructured` (the sim does not read `map.features`), `besideWall(suit, layerMm())`, `skiAttach(k_yaw_py)`, every suit. The baseline is the existing `SkiAndAttachBesideAPlumbWallLock`, which locks.
- Assert only `ski_locked == false`, not `skiing`: below `k_ski_min_speed` with a direction held, the body runs on its legs unless a lock is wanted.
- `skiLockFaceNear` returns the wall normal for the structured wall and empty for the unstructured one.
- `skiTickEnd` with a `SkiStart` whose `lock` is true: `locked` false on the unstructured wall, true on the structured twin, `attach_held` true and no jump in both.

Smoke (through `stepWorld`, the entry point every session uses):
1. Map: `flatFloor`-style ground plus one upright capsule rock (`radius_mm` 1000, `half_z_mm` 1500, standing on the ground, `k_unstructured`, with a `MapFeature` naming it).
2. Run each suit for 300 ticks walking straight at the rock from 5 m away.
3. Assert at every tick:
   - the body's axis segment never comes within `radius_mm` of the rock's axis (the axis never enters the solid);
   - `ski_locked` stays false.
4. Assert at the end: the body stands short of the rock (its x below the rock's centre x minus `radius_mm`).

Do not test exact contact-point heights for parallel axes, tuning constants, or the private helpers (`classifyContact`, `insertionSolve`).

## Playtest steps

None in this plan. No map can hold a capsule or an unstructured solid until part 4. Part 4 carries the playtest steps for rocks, the cliff lock refusal and grappling a rock (`P-MAP-87` onward).

## Sequencing

1. **Headers, one step.**
   - Edits: the `collision.hpp` declaration; the `rope.hpp`, `grapple_step.hpp`, `ski_step.hpp` Doxygen; the `ski_field.hpp` `SkiSurface::solid_surface` member, `skiSurfaceTakesLock` declaration and doc edits.
   - `bazel build //...`. This is the one ~317-target rebuild.
2. **Capsule contact.**
   - `collision.cpp`: factor the segment-pair routine out of `capsuleCapsuleOverlap` (results unchanged), then add `capsuleCapsuleSolidOverlap` and the dispatcher case.
   - `bazel test //src/unbound/physics:collision_test //src/unbound/physics:surface_contact_test //src/unbound/physics:kernel_identity_test`.
3. **Rope and grapple.**
   - `rope.cpp` capsule `k_round` axis; `grapple_step.cpp` `classifyContact` and `wrapAnchorStructure` capsule cases.
   - `bazel test //unbound/kinematics/... //src/unbound/physics/...`.
4. **Lock rule.**
   - `ski_field.cpp` fills `solid_surface` and defines `skiSurfaceTakesLock`; `skiLockFaceNear` reads it; `ski_step.cpp` replaces its two tests.
   - `tools/run_tests.sh` and the merge-gate scripts.

Each step builds and passes on its own; step 1 leaves two declarations without definitions and no caller.

Parallel work:
- Disjoint from part 3 (`world/structure_section`, `world/spawn_surface`, `render/*`), so the two may run side by side after part 1.
- Conflicts with any plan editing the five physics/kinematics pairs above.

## Out of scope / follow-ups

- The series continues with part 3 (`PLAN-unstructured-draw`), part 4 (`PLAN-unstructured-authoring`, with the dev map and the playtest steps), part 5 (`PLAN-unstructured-meshes`, art-ultra) and part 6 (editor). See `PLAN-unstructured-data.md`.
- Nit for the orchestrator: `unbound/state/rope.hpp` `RopePivotKind` says "`k_round` the side of a frustum or a sphere". It also covers a capsule's side after this plan. Fold the word into the next plan that edits that header anyway, or file it as a nit. Editing it alone rebuilds nearly the whole tree.
- Gap noticed, not in this series: `kinematics/rope.cpp` `localToWorld` is yaw-only, so `k_edge` pivots on a pitched or rolled box or wedge sit on the untilted edges. No authored map tilts a box near a grapple route yet. Worth an issue for the developer to rank.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where real.
- [x] No new numbers. The overlap formula was checked against the other kinds' outside (`radius − distance`) and inside (`radius + depth`) rules: with distance `d − R` and depth `R − d`, both give `radius + R − d`.
- [x] Current-state claims cited from code read at `9f34a57` (line numbers there).
- [x] No probe run, because part 1 is not on `main` and no tree has a capsule to measure. The design adds no geometric search or manoeuvre premise. The smoke's lock premise is the existing passing test `SkiAndAttachBesideAPlumbWallLock`. The walk-into-rock smoke asserts only non-penetration and stopping short, which hold by the contact rule, not by tuning.
- [x] No playtest IDs claimed; issue IDs named exist (`26-11-18-15`). No "with tests" in coder steps.
- [x] No new dependency edge; kinematics stays off `world`.
- [x] Blast radius filled in; header edits are step 1; 10 files, 2 modules.
- [x] Simulation invariants hold: pure `step()`, `double` geometry as in every other kind, no new state. Kernel hash unchanged by construction.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
