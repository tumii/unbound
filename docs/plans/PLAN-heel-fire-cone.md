# PLAN-heel-fire-cone: the thruster field gets its own target, and heel orbs fire only within 55° of their main directions

Status: ready
Pair: normal
Backlog source: none (the developer's request in the planning session, the follow-up named in `PLAN-carved-heel-boots`)
Concept sources:
- guidance/unbound - movement CSV, the jet-direction row: "'direction' is the linear combination of x,y and z-axis, meaning you can jet/dash in 26 different directions" (quoted in `thruster_field.hpp`). The 26 lattice jets of every role stay as they are.
- The developer's decisions in planning:
  - "all sub directions should fire in 45 degree, 5 degree slack ... (could be extended to 60 degree ...)", then "Fire 55°, carve 60°": a heel orb fires within 55° of its main-direction hull, and the boot is carved at 60° (`PLAN-carved-heel-boots`);
  - "Separate plan that investigates / cleans up architectural debt: why does a firing direction change of the feet change 500 headers? Shouldn't this be purely visual?"

Owner of the plan: planner + developer.

Starts after `PLAN-carved-heel-boots` has merged (step 3 edits its `boot_form`).

## Goal

1. A change to a field of fire rebuilds the presentation code that reads it, not the simulation. `thruster_field.hpp` leaves `//unbound/modelling:suit`, which 573 of 1520 targets depend on, for a target of its own with 72 dependents.
2. A heel orb never fires a flame that its carved boot does not clear. `k_heel_outer` fires only within 55° of the hull spanned by out, back and down; `k_heel_inner` only within 55° of the hull spanned by back and down. The rule is one shared function that the field and the boot carve both use.

## Scope

- In: new target `//unbound/modelling:thruster_field` holding `suit/thruster_field.hpp`. The header is removed from `:suit`'s `hdrs`, and every target that includes it depends on the new target.
- In: `k_heel_fire_cone` and `heelHullNearest` in `thruster_field.hpp`.
- In: `thrusterForbidden` (`src/unbound/animation/thruster_exhaust.cpp`, doc in `.hpp`): heel roles use the hull rule instead of the 20° cones.
- In: `render/boot_form`'s `heelConeCarveMm` uses `heelHullNearest`. `k_heel_carve_cone_deg` is tied to `k_heel_fire_cone` by a `static_assert`.
- Out: `thrusterForbiddenMask`. Its 19 and 15 allowed lattice jets stay. Every allowed jet lies within 54.74° of its hull, and every forbidden jet has no main component.
- In: the `k_heel_inner` rising-cell exception in `suitExhaustRays` (`src/unbound/animation/thruster_firing.cpp` line 111, doc in `thruster_firing.hpp`) is removed. Every direction a heel orb can fire then has its rest column again. This is the developer's decision after probe `heel-fire-cone-1` run 2; it overrides the probe brief's own decision rule, which did not tell a test pinning the exception from a defect.
- Out: moving the thruster layout and the stow floor out of `SuitGeometry`. This is the real architectural cost; it is the next plan (follow-ups).
- Out: every non-heel role's field, the firing rule, orb positions and meshes.

## Current state

- `unbound/modelling/BUILD.bazel` `cc_library(name = "suit")` lists 13 headers, `suit/thruster_field.hpp` among them.
  - Nothing in `:suit` includes `thruster_field.hpp`; `suit_geometry.hpp` includes `thruster.hpp` and `thruster_placement.hpp`, not the field.
  - `thruster_field.hpp` includes `thruster.hpp` and `thruster_placement.hpp` (both stay in `:suit`) and common headers.
  - The package's `default_visibility` covers `//src`, `//tests`, `//tools` and `//unbound`. Dependency rules are per package for `modelling`, `animation` and `tests` (`scripts/dependency_rules.txt`), so a new modelling target needs no rule.
- The 17 files that include `thruster_field.hpp` lie in 16 targets (`bazel query`):
  - `//src/unbound/animation:` `pack_shell`, `pack_shell_smoke_test`, `pack_shell_test`, `pack_wings_test`, `thruster_exhaust`, `thruster_firing`, `thruster_firing_test`, `thruster_housing`, `thruster_housing_test`, `thruster_layout_check`, `thruster_layout_check_test`, `thruster_mount_test`;
  - `//tests/render_sim:` `pack_shell_contract_test`, `suit_mesh_step_world_test`, `thruster_orbs_step_world_test`;
  - `//unbound/modelling:thruster_field_test`.
- Rebuild set: `rdeps(//..., //unbound/modelling:suit)` = 573. `rdeps` of the 16 targets above = 71, so 72 with the new target.
- Why a thruster change still costs 573 after this plan: `SuitGeometry` (`suit_geometry.hpp`) stores `thrusters`, `thruster_entries` and `stow_floor_up`, all derived from `derivedThrusterLayout` (`suitGeometry` around line 313). `body_proportions.backpack_bottom_up == stow_floor_up` on every shipped row (line 654). The simulation reaches `suit_geometry.hpp` through `unbound/kinematics` (3 files). Only animation, render, `tools/arm_layout` and modelling read `suitThrusters` (50 files) or `stow_floor_up` (28 files).
- `thrusterForbidden` (`thruster_exhaust.cpp` line 239): forbidden iff the direction is under `k_thruster_forbidden_cone` (20°) from a jet whose bit is set in `thrusterForbiddenMask`. `thrusterCellOpen`, `buildThrusterClearance`, `suitExhaustRays`, `thrusterPodAllows` and the dark-pod pose in `thrusterPodPoses` all read it. So the clearance tables and the rest columns follow the new rule with no other edit.
- The flame follows the wanted exhaust continuously (`thrusterFiring` case 2). Today the outer heel orb fires up to 73.1° from its hull, as far forward as `forward = 0.956` (probe `heel-fire-cone-1`, baseline).
- `suitExhaustRays` (`thruster_firing.cpp` line 111) skips every cell representative `e` with `e.up > 0` of a `k_heel_inner` orb: `if (pod.role == ThrusterRole::k_heel_inner && e.z > 0.0) continue;`.
  - It was added when the heel orbs merged: under the 20° rule the inner orb's near-level forward cells rose slightly and ran through the heavy's toe armour.
  - Such a cell stays set in the clearance table, so the orb can fire along it, but no clearance clause or carve sees its column.
  - Its doc clause in `thruster_firing.hpp` reads "except every `e` with `e.up > 0` on a `k_heel_inner` orb (its field fires only down or back; such a cell stays set in `T` and can still fire, but gives no column here, so no slightly rising column runs through the boot's front)".
  - Two tests pin it: `thruster_housing_test.cc` `SuitExhaustRaysTest.TheCountIsTheJetsPlusTheOpenClearCellsLessDuplicates` (its expected count leaves the rising cells out) and `SuitExhaustRaysTest.ARisingInnerHeelCellStaysSetInTheTableButGivesNoRay`.
- `PLAN-carved-heel-boots` (merged before this plan) has `boot_form.hpp`:
  - `k_heel_carve_cone_deg = 60.0`;
  - `heelConeCarveMm`, which computes the hull's nearest point `P` inline.

## Design

- Step 1, the target split (API-stable, no behaviour change):
  - `cc_library(name = "thruster_field", hdrs = ["suit/thruster_field.hpp"], deps = [":suit", "//unbound/common:fundamental_types", "//unbound/common:suit", "//unbound/common:units"])`, with the comment `# The 26 jet directions and the per-role fields of fire (presentation only; read by animation and render).`;
  - remove the header from `:suit`;
  - add `//unbound/modelling:thruster_field` (`:thruster_field` inside the package) to the 16 targets above;
  - where a target then no longer uses `:suit`, `scripts/unused_deps.py --check` says so, and the coder removes that dep.
- Step 2, the rule:
  - In `thruster_field.hpp`:
    - `inline constexpr DegreeI32 k_heel_fire_cone = 55 * deg;`
    - `constexpr Vec3<double> heelHullNearest(ThrusterRole role, Vec3<double> const& w)`, with `w` in the pod's `(out, forward, up)` axes. It returns `(o, min(w.y, 0), min(w.z, 0))`, with `o = max(w.x, 0)` for `k_heel_outer` and `0` for `k_heel_inner`: the Euclidean projection onto the convex hull cone, so `w - P ⟂ P` and the angle from `w` to the hull is `acos(|P| / |w|)`.
    - The target gains `//unbound/common:vec3`.
  - `thrusterForbidden`: for a heel role, with `σ = -1` for `k_left` and `+1` otherwise, `w = (σ d.x, d.y, d.z)` and `P = heelHullNearest(role, w)`, forbidden iff `|P| < |w| cos(k_heel_fire_cone)`. Every other role keeps the 20° rule.
    - Exactly 55° is allowed. A direction with no main component (`P = 0`) is forbidden.
    - The left side mirrors the right exactly, as the existing mirror rule demands.
  - `suitExhaustRays`: delete the `k_heel_inner` rising-cell line, and delete its doc clause (quoted in Current state) from the `thruster_firing.hpp` contract. Every heel orb then gets one column per allowed jet and per open clear cell, like every other role.
    - With the 55° rule the only rising cells left to the inner orb lie within 55° of straight back. They climb backward, away from the boot.
  - Consistency with the mask: allowed lattice jets lie at most 54.74° from their hull (a corner touching one main axis), so `cos 54.74° = 0.5774 > cos 55° = 0.5736`. Forbidden lattice jets have `P = 0`. So `thrusterForbidden(jet k) == bit k` holds for every heel jet (probe: 19 and 15 allowed).
- Step 3, one shared hull: `boot_form.cpp`'s `heelConeCarveMm` computes `P` through `heelHullNearest`, and `boot_form.hpp` gains `static_assert(k_heel_carve_cone_deg == k_heel_fire_cone.numerical_value_in(deg) + 5.0)`.
  - `//src/unbound/render:boot_form` gains `//unbound/modelling:thruster_field`. `render:boot_form -> modelling` is already allowed.
  - Carve values do not change: same formula, same numbers.
- Measured, probe `heel-fire-cone-1` (`generated/probe/heel-fire-cone-1/`, BASE ecd6bc8, code-identical to eacb8d7; sanity passed: baseline rays 713 / 723 / 446 and jets 19 / 15 reproduced; no fixes):

  | Right heel orb | Allowed jets | Open cells | Rest columns | Largest column angle from hull | Largest column forward |
  |---|---|---|---|---|---|
  | medium and heavy outer, before | 19 | 888 | 713 / 723 | 73.1° | 0.956 |
  | medium and heavy outer, after | 19 | 663 | 640 | 57.6° | 0.844 |
  | heavy inner, before | 15 | 798 | 446 | 90.0° | 0.956 |
  | heavy inner, after, exception kept | 15 | 486 | 355 | 57.6° | 0.793 |
  | heavy inner, after, exception removed (this plan) | 15 | 486 | 467 | 57.6° | 0.793 |

  - A column at 57.6° is a clearance cell's representative: the cell is open because some of its sample directions lie within 55°. It is inside the 60° carve.
  - Tests: all 213 tests under `//src/unbound/animation/...`, `//src/unbound/render/...`, `//unbound/modelling/...` and `//tests/render_sim/...` pass on the baseline.
    - With the rule alone, exactly one test fails: `ThrusterForbiddenTest.FarFromEveryForbiddenDirectionIsAllowedAndNearOneIsForbidden` (`thruster_firing_test.cc` line 543), which pins the 20° rule for every role. The 334 failing directions are all heel roles (enum 6 and 7).
    - With the rule and the exception removed, two more fail, and only the exception's own tests: `SuitExhaustRaysTest.TheCountIsTheJetsPlusTheOpenClearCellsLessDuplicates` (orb 14, 467 rays against an expected 355) and `SuitExhaustRaysTest.ARisingInnerHeelCellStaysSetInTheTableButGivesNoRay`.
    - In both runs the thruster coverage tests (A6) and every armour, pack, housing and seat clearance test pass. That includes the heavy's foot-armour test against the 112 added rising columns.

### Public API sketch

```cpp
// unbound/modelling/suit/thruster_field.hpp (target //unbound/modelling:thruster_field)

/// \brief A heel orb fires only within this angle of its main-direction hull (developer's
///   decision); its boot is carved 5° wider (render/boot_form.hpp `k_heel_carve_cone_deg`).
///   Above 54.74°, the largest angle of an allowed heel jet direction from its hull, so every
///   allowed jet stays allowed.
inline constexpr DegreeI32 k_heel_fire_cone = 55 * deg;

/// \brief The point of heel role `role`'s main-direction hull nearest `w`, in a pod's `(out,
///   forward, up)` axes: `(o, min(w.y, 0), min(w.z, 0))` with `o = max(w.x, 0)` for
///   `k_heel_outer` (hull: the octant of out, back and down) and `o = 0` for `k_heel_inner`
///   (hull: the quarter plane of back and down).
/// \detail Both hulls are convex cones and this is the Euclidean projection onto them, so `w - P`
///   is orthogonal to `P`, `|P| <= |w|`, and the angle from `w` to the hull is `acos(|P| / |w|)`
///   (90° when `P = 0`). Scale-equivariant: `heelHullNearest(role, s w) = s heelHullNearest(role,
///   w)` for `s > 0`. Pure.
/// \pre `role` is `k_heel_outer` or `k_heel_inner`.
[[nodiscard]] constexpr Vec3<double> heelHullNearest(ThrusterRole role, Vec3<double> const& w);
```

`thrusterForbidden` doc (`src/unbound/animation/thruster_exhaust.hpp`) becomes:

```cpp
/// \brief Whether exhaust `d` (bone axes, non-zero, any length) is forbidden for an orb of `role`
///   on `side` of `suit`. For `k_heel_outer` and `k_heel_inner`: with `σ = -1` on `k_left`, else
///   `+1`, `w = (σ d.x, d.y, d.z)` and `P = heelHullNearest(role, w)`
///   (modelling/suit/thruster_field.hpp), true iff `|P| < |w| cos(k_heel_fire_cone)`: the
///   direction lies more than `k_heel_fire_cone` from the role's hull (exactly at it is allowed;
///   a direction with no main component, `P = 0`, is forbidden). For every other role: true iff
///   the angle between `normalized(d)` and `thrusterJetDirection(k, side)` is strictly below
///   `k_thruster_forbidden_cone` for some bit `k` of `thrusterForbiddenMask(suit, role)`. Every
///   role: jet direction `k` is forbidden iff bit `k` of the mask is set. Mirror rule: `k_left`
///   with `d` equals `k_right` with `d`'s x negated. Scale-invariant.
/// \pre `d != 0`; `suit` valid; `role` one of `thrusterRoles(suit)`.
```

`suitExhaustRays` doc (`src/unbound/animation/thruster_firing.hpp`): the sentence "one per cell `c` in index order with `thrusterCellOpen(suit, role_i, side_i, c)` and bit `c` of `T.clear[i]` set, along `e = thrusterClearanceCellRepresentative(c)`, except every `e` with `e.up > 0` on a `k_heel_inner` orb (...), skipping an `e` equal to one of the orb's jets or to an earlier cell's `e`" loses its "except ..." clause and the parenthesis, and reads:

```cpp
///   in `k` order, then one per cell `c` in index order with `thrusterCellOpen(suit, role_i,
///   side_i, c)` and bit `c` of `T.clear[i]` set, along `e = thrusterClearanceCellRepresentative(c)`,
///   skipping an `e` equal to one of the orb's jets or to an earlier cell's `e`. ...
```

The rest of the contract is unchanged. So every role, the heel roles included, has a column for every direction it can fire at rest.

`boot_form.hpp` (from `PLAN-carved-heel-boots`) gains, beside `k_heel_carve_cone_deg`:

```cpp
static_assert(k_heel_carve_cone_deg == k_heel_fire_cone.numerical_value_in(deg) + 5.0);
```

`heelConeCarveMm`'s doc names `heelHullNearest` as its `P`. Its formula and values are unchanged.

### Blast radius

| Target | Dependents | Change |
|---|---|---|
| `//unbound/modelling:suit` | 573 | one header leaves `hdrs`; no source change (step 1 only) |
| `//unbound/modelling:thruster_field` | new; 72 with its users | the header, plus step 2's constant and function |
| `//src/unbound/animation:thruster_exhaust` | 70 | `.cpp` rule, `.hpp` doc |
| `//src/unbound/animation:thruster_firing` | 66 | one line removed from `.cpp`; one clause from the `.hpp` doc |
| `//src/unbound/render:boot_form` | 2 | `.cpp` calls the shared function; `.hpp` `static_assert`; one BUILD dep |

- Step 1 rebuilds the 573 once: a BUILD-only change, kept as its own commit. Steps 2 and 3 rebuild at most 72 and 38 targets.
- Files:
  - step 1: `unbound/modelling/BUILD.bazel`, `src/unbound/animation/BUILD.bazel`, `tests/render_sim/BUILD.bazel`;
  - step 2: `thruster_field.hpp`, `thruster_exhaust.{hpp,cpp}`, `thruster_firing.{hpp,cpp}`;
  - step 3: `boot_form.{hpp,cpp}`, `src/unbound/render/BUILD.bazel`.

  That is 11 files in three packages, all BUILD edits, one-function edits or one deleted line.
- Rough cost: 30–50 coder turns.

### Derived data

- Nothing baked. `buildThrusterClearance` and `suitExhaustRays` are built at start-up and follow the rule: heel columns 713 → 640 (outer) and 446 → 467 (inner: 91 fewer from the rule, 112 rising-backward ones restored by removing the exception).
- Every surface carved by `suitExhaustRays` may change slightly where a heel column used to reach: the pack shell, housings and the seat form. No such surface lies near a heel, and every clearance test passes in the probe.
- Snapshot version, hold tables, `tools/arm_layout` output: not affected. The simulation does not read the field.

## Acceptance criteria

1. After step 1, `thruster_field.hpp` is not in `//unbound/modelling:suit`'s `hdrs`, and `bazel query 'rdeps(//..., //unbound/modelling:thruster_field)' | wc -l` is at most 80 (72 measured, plus room for step 3's `boot_form` and its user). The commit message states both numbers.
2. On every suit, for every heel orb, the jets that `thrusterForbidden` allows are exactly the mask's: 19 for `k_heel_outer`, 15 for `k_heel_inner`.
3. No heel orb's rest column (`suitExhaustRays`) points more than `k_heel_carve_cone_deg` from its hull.
3a. `suitExhaustRays` has no role exception: `thruster_firing.cpp` has no `k_heel_inner` test in it, and every heel orb's rising open clear cell gives a column (test below).
4. Every non-heel role's `thrusterForbidden` is unchanged: the existing 20° test still holds for those roles.
5. `boot_form`'s carve values are unchanged by step 3. The existing `boot_form` tests pass unchanged.
6. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are clean.

## Test contract

- `heelHullNearest`:
  - outer: `(2, -3, -1)` gives itself (inside the octant); `(1, 2, -1)` gives `(1, 0, -1)`; `(-1, 1, 1)` gives `0`;
  - inner: `(2, -3, -1)` gives `(0, -3, -1)`; `(0, 1, 1)` gives `0`;
  - for sampled `w`: `dot(w - P, P) == 0` within 1e-12 and `|P| <= |w|`;
  - scale: `heelHullNearest(role, 3 w) == 3 heelHullNearest(role, w)`;
  - usable in a constant expression (a `static_assert` on one value).
  - A non-heel role is a precondition violation (undefined); do not test it.
- `thrusterForbidden`, heel roles, both sides:
  - every lattice jet: forbidden iff its mask bit is set (19 and 15 allowed);
  - in the down–forward plane of a right outer orb, directions at `55° - 1°` and `55° + 1°` from straight down: allowed and forbidden;
  - the same at `55° ± 1°` from straight back in the back–up plane, and for the inner orb at `55° ± 1°` from straight down in the down–inward plane;
  - straight forward, straight up and straight inward (outer) are forbidden; straight outward is allowed for outer and forbidden for inner;
  - mirror: `k_left` with `x` negated equals `k_right`;
  - scale invariance.
- The existing `ThrusterForbiddenTest.FarFromEveryForbiddenDirectionIsAllowedAndNearOneIsForbidden` keeps its 21°/19° classes for every non-heel role and skips the heel roles, which the cases above cover.
- `suitExhaustRays`, medium and heavy: every heel orb's ray direction lies within `k_heel_carve_cone_deg` of its hull (`acos(|P|/|w|)` through `heelHullNearest`).
- `suitExhaustRays`, the exception gone:
  - `SuitExhaustRaysTest.TheCountIsTheJetsPlusTheOpenClearCellsLessDuplicates` drops its `k_heel_inner` rising-cell carve-out, so the count rule is the same for every role;
  - `SuitExhaustRaysTest.ARisingInnerHeelCellStaysSetInTheTableButGivesNoRay` is replaced by: on the heavy, for every right `k_heel_inner` cell that is open, clear in the table and has a representative with `up > 0`, there is a ray of that orb along the representative, and that representative lies within `k_heel_carve_cone_deg` of the hull.
- `boot_form`: the `static_assert` compiles. The existing `heelConeCarveMm` cases hold unchanged.
- Smoke: on the heavy at rest, a wanted world exhaust straight forward fires no heel orb, while a wanted exhaust straight down fires both heel orbs of each foot exactly along it (`thrusterFiring` through `thrusterCheckFiring`, as in `thruster_orbs_step_world_test.cc`).
- Do not test: open-cell or column counts, `k_heel_fire_cone`'s value, or the probe's angles.

## Playtest steps

- `P-REN-120` Heel flames stay in their cone:
  - `./play --host` as the medium and as the heavy, chase camera, each faction (`--ego-team 0`, `1`, `2`).
  - Jet forward, forward-down and sideways-inward, then back, down and outward; dash in each direction.
  - Correct: heel flames appear only for back, down and outward exhausts (the inner heel orb only for back and down), and always leave through the carved bevel of the heel. For forward exhausts the heel orbs stay dark and the other orbs carry the thrust.
  - Wrong: a heel flame aimed toward the toe or through the boot; a heel orb flickering on and off while the exhaust sweeps slowly across 55° from down.

## Sequencing

1. The target split: the three BUILD files, nothing else. Run `bazel build //...`, `python3 scripts/unused_deps.py --check` and `tools/run_tests.sh`. Commit with the two rdeps counts.
2. `k_heel_fire_cone` and `heelHullNearest` in `thruster_field.hpp` (plus the `//unbound/common:vec3` dep), then the heel branch and the new doc in `thrusterForbidden`. Then delete the `k_heel_inner` rising-cell line in `suitExhaustRays` and its doc clause. Rule and exception go in together: without the rule, the exception's removal would put near-level forward columns through the heavy's toe armour.
3. `boot_form`: call `heelHullNearest`, add the `static_assert` and the BUILD dep, and update `heelConeCarveMm`'s doc. Run `tools/run_tests.sh`.

Each step builds and passes on its own. Step 2 changes behaviour and is covered by the tester's updated `ThrusterForbiddenTest` and the new cases.

This plan cannot run in parallel with another plan that edits `unbound/modelling/BUILD.bazel`'s `:suit` target or `thruster_exhaust.cpp`.

## Out of scope / follow-ups

- **Next plan, the real debt: thruster layout and stow floor out of `SuitGeometry`.**
  - `thrusters`, `thruster_entries` and `stow_floor_up` move from the constexpr `SuitGeometry` row into a presentation target, `//unbound/modelling:thruster_layout`, holding `thruster.hpp`, `thruster_placement.hpp`, `thruster_mount.hpp` and a new `suit_thrusters.hpp` with `suitThrusters(t)` and `suitStowFloor(t)`. `suit_geometry.hpp` stops including the thruster headers.
  - The `backpack_bottom_up == stow_floor_up` check moves with them.
  - Then an orb position or a field change rebuilds only presentation code.
  - Cost: about 50 `suitThrusters` and 28 `stow_floor_up` users (animation, render, `tools/arm_layout`, `modelling/tube_arms.hpp`): include and dep edits only, but over the size limit. Split it by package: first the new target, with `suit_geometry.hpp` forwarding for one step; then animation, then render and tools; then remove the forwarding.
- The orchestrator updates `docs/MAP.md`'s modelling entry (`thruster_field.hpp` is now `:thruster_field`) and the presentation status (the heel field rule).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source: rdeps counts from `bazel query`; jets, cells, columns, angles and test results from probe `heel-fire-cone-1` (BASE ecd6bc8, sanity passed, no fixes); 54.74° and the cosines recomputed.
- [x] Current-state claims cited from `unbound/modelling/BUILD.bazel`, `thruster_field.hpp`, `suit_geometry.hpp`, `thruster_exhaust.{hpp,cpp}`, `thruster_firing.hpp`, `thruster_firing_test.cc`, `scripts/dependency_rules.txt` and `PLAN-carved-heel-boots`.
- [x] Probe result with a passed sanity line; derived data listed.
- [x] P-REN-120 is free (P-REN-119 is reserved by `PLAN-carved-heel-boots`); no "with tests" in coder steps.
- [x] No new package edge; no include cycle (`thruster_field` → `suit`, never back).
- [x] Shared-header edit (step 1) is a step of its own, BUILD-only; 11 files.
- [x] Simulation untouched; the simulation reads no field.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
