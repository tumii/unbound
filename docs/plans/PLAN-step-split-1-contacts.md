# PLAN-step-split-1-contacts: the body's surface resolution out of step()

Status: ready (starts after PLAN-ski-lock-intent and PLAN-ski-lock-steer-feel are merged)
Pair: normal
Backlog source: developer request in planning: "further improve the architecture of the step() function by distributing the functionality (like we planned for skiing)"; GUIDELINES "Architecture": "the main loop shall be only minimal orchestration, everything that can be made into separate modules shall move there".
Concept sources: none (no behaviour change).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Series

`step()` (`src/unbound/physics/physics_world.cpp`, about 1435 lines at 8041898) is split into phase functions in five plans, run one after another (each edits `physics_world.cpp` and `physics_world.hpp`, so none runs in parallel with another):

1. **step-split-1-contacts** (this plan): integration of the position and every surface contact.
2. **step-split-2-drive**: move keys, tick-start support, jet, gravity share, jump, dash, flag-carry load; `AuthoredActions` into its own header.
3. **step-split-3-hand-weapons**: slot switch, slot cooldowns, magazines and reload, fire, melee.
4. **step-split-4-arm-vitals**: energy pool, shield regen, overcharge, arm pouch, arm commit/launch/cut/throw, grapple carry.
5. **step-split-5-action-ledger**: one shared helper for the repeated late / in-time authored-action pattern (behaviour-neutral).

Every move plan obeys the same guard: **a pure move**. The moved expressions keep their text and evaluation order, `kernel_identity_test` passes with the pinned `k_kernel_identity_hash`, and no `*_test.cc` file is edited in the move commits. A bug found on the way goes into the hand-off, not into a fix. After plan 4, `step()` keeps the phase order, the held-body override, the output assembly, the debug and presentation samples and the action record.

## Goal

The ~270 lines that move the body and resolve its surfaces (play area, region boundaries, structures, the pinch, ceiling and ground, the slice) become one function in their own header, with the contract text that today sits in the middle of `step()`'s Doxygen.
A reader of `step()` sees "resolve the body's contacts" as one phase; a reader of the contact rules no longer needs the rest of `step()`.

## Scope

- In: `resolveBodyContacts` in new `src/unbound/physics/body_contacts.{hpp,cpp}`; `step()` calls it; the contact rule text moves from `physics_world.hpp` into `body_contacts.hpp`.
- Out:
  - The whole-mm settle of the stored position on a circle (the `out.live.body.position` block after `PlayerState out;`) stays in `step()`'s output assembly; it reads `BodyContacts::bounds`.
  - `resolveLandingVelocity`, `resolveLandingWallVelocity`, `projectOntoSlice` stay declared in `physics_world.hpp` (tests include them from there).
  - The ski lock-line lift and the zero-velocity snap after the contacts stay where they are.
  - No behaviour change, no new test of `step()` behaviour beyond the contract below.

## Current state

At 8041898 (line numbers shift once the ski plans land; the coder finds the block by its content):

- The block runs from `Vec3<Length> new_pos = toLengthVec(prev.live.body.position) + new_v * k_physics_tick;` (`physics_world.cpp:1035`) to `if (constraint.clamped()) projectOntoSlice(constraint.slice(), &new_pos, &new_v);` (1304). It holds: the lambdas `rubber_contact`, `resolve_wall`, `resolve_impact`, `resolve_against_face`; the play-area clamp (`effectivePlayBounds`, `boundsLineCrossings`, rectangle, circle, chord); the region sweep and push-outs (`sweepBoundaries`, `boundaryPushOuts`); the structure sweep (`sweptStructureContacts`, `queryStructureContacts`); the pinch clip (`pinchDepth`, `clipPinch`, with `// ISSUE 26-10-27-02`); `contact1 = classifyVolumeContact(..., prev.live.body.position.z, contact0.face)`; the ceiling and ground clamps; the slice projection.
- Values the rest of `step()` reads afterwards: `new_pos`, `new_v`, `removed_speed_squared` (for `landingHitpoints`), `contact1` (`on_ground_out`, `debug.ground_height_mm`), `bounds` (the circle settle at output).
- Inputs it reads: `prev.live.body.position` (as `start_feet` and its z), `new_v` after the flag-carry load, `volume`, `cap_radius`, `center_offset` (all from `suitCapsule(prev suit)`), `contact0.face`, `now`, `map`, `constraint`, `solids`, `rubber_patches`.
- Contract text in `src/unbound/physics/physics_world.hpp`: the paragraph beginning "Landings: every agent surface contact this tick" (ends "stepWorld applies the demand."), the paragraph beginning "Play area: the body centre is confined" (to the end of the `\detail`), rule 11 "Contacts: the map edges, region boundaries, ..." of the ski-and-movement list, the `rubber_patches` paragraph of the eight-argument overload's `\detail`, and `/// \todo ISSUE 26-08-03-02` on the five-argument `step`.
- Types: `VolumeContact` (`physics/volume_contact.hpp:38`, `face` is `std::optional<FaceId>`), `PlayBoundsMm` and `effectivePlayBounds` (`src/unbound/world/map_data.hpp:117`), `RubberPatch` (`state`), `touchesRubberPatch`/`rubberBounce` (`physics/rubber_patch.hpp`).

## Design

- New `src/unbound/physics/body_contacts.hpp` and `body_contacts.cpp` in `:sim` (`hdrs`, `srcs`). Includes only headers `:sim` already depends on; no new edge.
- `step()`: `BodyContacts const contacts = resolveBodyContacts(start_feet, new_v, volume, contact0.face, now, map, constraint, solids, rubber_patches);` then `new_pos = contacts.feet; new_v = contacts.velocity;` (both stay mutable for the ski lift and the snap), and `contacts.removed_speed_squared`, `contacts.end_contact`, `contacts.bounds` replace `removed_speed_squared`, `contact1`, `bounds`.
- `physics_world.hpp`: the moved paragraphs are replaced by one sentence in `step()`'s `\detail`: "Contacts: `resolveBodyContacts` (body_contacts.hpp) integrates the position and resolves the play area, region boundaries, structures and deployables, the pinch, ceiling and ground and the slice; `AgentStepOutput::impact_hitpoints = landingHitpoints(suit armor, removed_speed_squared)` (0 on a held tick)." The circle whole-mm settle sentence ("The stored position is rounded to whole mm; on a circle ...") stays in `step()`'s doc. The `\todo ISSUE 26-08-03-02` line moves to `resolveBodyContacts`.
- No sentence may say where text came from (`scripts/check_docs_refs.py`).

### Public API sketch

```cpp
// src/unbound/physics/body_contacts.hpp
// One tick of a body's motion against the world's surfaces: the position integration, the play
// area, region boundaries, structures and deployables, the layer pinch, ceiling and ground, and
// the slice projection, with the landing energy every contact removed.

/// \brief A body's end-of-tick feet and velocity after its surfaces, and what they took.
struct BodyContacts {
    Vec3<Length> feet;
    Vec3<Speed> velocity;
    /// The tick sum `E` of `|before|^2 - |after|^2` over every landing resolution (the wall
    /// variant: horizontal parts only); a rubber bounce adds nothing. >= 0.
    SpeedSquaredF64 removed_speed_squared{};
    /// `classifyVolumeContact` at the end feet's column, judged at the START z and with the start
    /// face, after the region, structure and pinch steps (the support the ceiling and ground
    /// clamps used).
    VolumeContact end_contact;
    /// `effectivePlayBounds(map)`.
    PlayBoundsMm bounds;
};

/// \brief Moves a body from `start_feet` by `velocity` for one tick and resolves every surface it
///   meets, in a fixed order.
/// \pre `volume` is the body's capsule; `start_face` is `classifyVolumeContact(map, footprint at
///   start_feet, start_feet.z).face` (the face bearing the body at tick start).
/// \detail Order: (1) `feet = start_feet + velocity * k_physics_tick`; (2) the play area;
///   (3) region boundaries: a swept footprint stops at the first boundary crossing, a footprint
///   already touching one slides in pieces, then push-outs; (4) structures and deployables in
///   `solids`: a swept capsule stops at its first contact and is pushed out of each contacted
///   face, one already overlapping at the start is pushed out at the end pose; (5) the layer
///   pinch clip (only while `start_face` is a layer face); (6) the ceiling, then the ground, of
///   `end_contact`; (7) in a clamped session, `projectOntoSlice`.
///   [The "Landings:" paragraph, the "Play area:" paragraph (up to the whole-mm settle, which stays
///   on step()), rule 11's contact text and the `rubber_patches` paragraph move here unchanged.]
///   Every contact resolves with `resolveLandingWallVelocity` (a face with `|n.z| <
///   k_structure_wall_max_normal_z`, the map edge, the pinch) or `resolveLandingVelocity`
///   (everything else) and only removes velocity into the face; a contact on an active rubber
///   patch (`touchesRubberPatch` at the resolved pose, capsule axis from `radius` to `height -
///   radius` above the feet) where `rubberBounce` has a value reflects instead. An empty
///   `rubber_patches` gives exactly the result without patches. Pure.
/// \todo ISSUE 26-08-03-02 Capsule and projectile map-collision backstop and ordering
[[nodiscard]] BodyContacts resolveBodyContacts(Vec3<Length> const& start_feet,
                                               Vec3<Speed> const& velocity, Capsule const& volume,
                                               std::optional<FaceId> start_face, TickPoint now,
                                               GameMap const& map,
                                               MovementConstraint const& constraint,
                                               std::span<StructurePrimitive const> solids,
                                               std::span<RubberPatch const> rubber_patches);
```

Bit identity: the four lambdas move into `resolveBodyContacts` as they are, capturing its locals; `center_offset` and `cap_radius` are derived from `volume` exactly as `step()` derives them; `contact1`'s z argument is `start_feet.z` (the same `prev.live.body.position.z` value).

### Blast radius

| Changed header | Target | Reverse deps (of 1160) |
|---|---|---|
| `physics/body_contacts.hpp` (new) | `//src/unbound/physics:sim` | 203 |
| `physics/physics_world.hpp` (doc only) | `//src/unbound/physics:types` | 210 |

Files: `body_contacts.hpp`, `body_contacts.cpp`, `physics_world.cpp`, `physics_world.hpp`, `physics/BUILD.bazel` (5), one module. About 40 coder turns.

### Derived data

- Kernel hash: unchanged (the acceptance). Snapshot, replay, wire, maps: none.
- `// ISSUE 26-10-27-02` moves with the pinch code into `body_contacts.cpp`; `\todo ISSUE 26-08-03-02` moves to `resolveBodyContacts`. The orchestrator updates the "Where:" lines of `low-26-10-27-02-pinch-depth-coincident-layers.md`, `low-26-08-03-02-capsule-projectile-solid-backstop.md`, `low-26-08-03-01-region-boundary-edge-cases.md` and `low-26-09-30-08-slice-clamp-handling.md` if they name `physics_world.cpp` for this code, and MAP's `:sim` header list.

## Acceptance criteria

1. The body of `step()` (the eight-argument definition in `physics_world.cpp`; `projectOntoSlice` itself stays defined in that file) no longer calls `sweepBoundaries`, `boundaryPushOuts`, `sweptStructureContacts`, `queryStructureContacts`, `pinchDepth`, `clipPinch`, `boundsLineCrossings`, `clampToBounds`, `touchesRubberPatch`, `rubberBounce` or `projectOntoSlice` (grep).
2. The move commit edits no `*_test.cc`; `kernel_identity_test` passes with the pinned hash; `tools/run_tests.sh` is green.
3. `body_contacts.hpp` carries the moved contract text; `step()`'s Doxygen names `resolveBodyContacts` for the contacts and keeps the whole-mm settle sentence.
4. `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`resolveBodyContacts` (new `body_contacts_test.cc`; the fixtures of `src/unbound/testing/map_fixtures.hpp`), each class asserting the documented relation, not values:
- Free flight inside the play area, nothing near: `feet == start_feet + velocity * tick`, velocity unchanged, `removed_speed_squared == 0`.
- Falling onto flat terrain: the feet end at the ground height, the velocity has no component into the ground, `removed_speed_squared > 0`.
- Rectangle play area crossed on +x: x clamped to the bound, vx no longer outward, vz unchanged.
- Circle play area crossed: the feet end on the circle along the ray from the centre, no outward radial velocity.
- Clamped session: the end feet lie on the slice line.
- A thin structure wall crossed at ski speed (e.g. 60 m/s): the feet end on the near side (no tunnelling).
- The same wall contact on an active rubber patch: the into-face velocity is reflected (`rubberBounce`), `removed_speed_squared == 0`; with an empty patch span, the result equals the patch-free call.
- `end_contact` equals `classifyVolumeContact` at the end column against the start z and `start_face`.
Must not be tested: exact restitution or dissipation numbers, internal ordering beyond the documented order.

No smoke scenario: `step()`'s behaviour is unchanged, and the existing suite (with the kernel hash) is the end-to-end check.

## Playtest steps

None: no behaviour change.

## Sequencing

1. Add `body_contacts.hpp/.cpp` with `BodyContacts` and `resolveBodyContacts`, the body copied from `step()`; add both to `:sim`. Nothing calls it yet. Commit.
2. Replace the block in `step()` with the call; move the contract text and the issue links. Run `kernel_identity_test`: it must pass unchanged; a failure means the move is not exact and is fixed, never re-pinned. No test file edited. Commit "physics: body contact resolution out of step() into body_contacts".

Not in parallel with any plan that edits `physics_world.*` or `physics/BUILD.bazel`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (No premise: a pure move.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
