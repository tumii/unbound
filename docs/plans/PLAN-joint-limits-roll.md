# PLAN-joint-limits-roll: a limb roll reference that keeps a sagittal hinge at constant roll, so raised arms and skiing legs with bent elbows and knees are anatomical; a public anatomy predicate

Status: ready (approved by the developer 2026-10-05; runs after PLAN-joint-limits is merged; prerequisite of PLAN-held-arm-reach and of every later step 5 plan)
High pair: no (one formula and its bound change inside `animation`; the generator, format and tests exist)
Backlog source: docs/backlog/remodelling-prompt.md, "Step 5: Animate the weapon handover" ("More important is the correct animation of the real arms that shall not clip and move with reasonable speed to human-reachable positions"). This is the prerequisite plan 5-0 of step 5.
Concept sources: none beyond the draft line above. The anatomy table is PLAN-joint-limits' (AAOS ranges).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Developer decisions (planning session 2026-10-05, step 5)

- R1 "Small fix plan first": the roll-reference defect found by reviewer_high on PLAN-joint-limits is fixed in its own plan, before any step 5 plan relies on `limbAllowed`.
- R2 (step 5, applies to every plan of the step) "All the tests shall be compile-time/by test suite, NO runtime overhead for collision checking, ever." The tables are a test-time and tool-time promise only; nothing in the app loads them or clamps a pose.
- R3 (step 5) "edge cases might be checked by anatomy and greenlit". A pose that the conservative table rejects, but which is anatomical and whose limb clears the trunk by an exact check, may be accepted by a test. This plan provides the anatomy predicate for that (`limbWithinAnatomy`).

## The defect (reviewer_high, PLAN-joint-limits; reported by the orchestrator 2026-10-05)

- Today `n_ref(u) = R_{ℓ→u}(forward)`, the shortest-arc rotation from the lateral axis `ℓ = +right` to `u` applied to `forward`.
- For a limb whose upper segment `u` lies in the sagittal plane and which bends in that plane, `ψ = α_u − 90°` at every bend. So the measured roll grows one for one with shoulder or hip flexion, although the hinge does not roll at all.
- Legs: past roughly 21–38° of hip flexion, a knee bent 12° or more leaves the ±45° window. Skiing scores exactly 0.5 `all_ok` for that reason.
- Arms: an upper arm raised forward above about 80° with a natural elbow bend is blocked.
- The no-clip guarantee is unaffected (the occupancy test does not read `ψ`); only the anatomy rule is too strict.

## Goal

The anatomy rule measures hinge roll as a human would: a knee or elbow bending in the body's sagittal plane has the same roll whether the thigh or upper arm hangs down or is raised forward. The step 5 holds (a right arm raised to fire at +89°, the skiing crouch) then sit inside the tables. Step 5 tests can also call a public anatomy-only predicate for the developer's "greenlight" edge cases.

## Scope

- In:
  - The roll reference per limb kind (Design §1) in `limbBend`, which gains a `LimbKind` argument.
  - `LimbKind` moves to `joint_angles.hpp`.
  - The re-derived roll bound in the generator (Design §2) and its falsification test.
  - `limbWithinAnatomy` and `withinAnatomy` (public, pure).
  - The regenerated tables (automatic through the genrules), and the report re-run with its figures in the run log.
- Out:
  - Any change to the domains, windows, thresholds, trunk ranges, `k_max_depth`, the file format, the clamp or its speed.
  - Runtime loading of the tables (R2).
  - Wrist and ankle limits, limb-vs-limb tables.

## Current state (PLAN-joint-limits, merged)

- `src/unbound/animation/joint_angles.hpp`:
  - `LimbDirections`, `Limb`, `JointAngles`, `lateralDirection`, `jointAngles`, `limbJointsFrom`;
  - `LimbBend {phi, psi}`, `limbBend(LimbDirections const&)`, whose Doxygen gives `n_ref = R(u)(forward)` in closed form (`(-u.y, u.x + u.z²/(1+u.x), -u.y u.z/(1+u.x))`).
- `src/unbound/animation/joint_limits.hpp`:
  - `enum class LimbKind : U8 { k_arm, k_leg }` (line ~83);
  - `LimbDomain`, `k_arm_domain` (θu [0, 150], αu [-60, 200], bend [0, 145], roll ±80), `k_leg_domain` (θu [45, 120], αu [-30, 120], bend [0, 140], roll ±45);
  - `k_roll_rule_min_bend` 5°, `k_leg_roll_rule_min_bend` 12°, `rollRuleMinBend`, `limbDomain`;
  - `k_head_pitch_range` ±63°;
  - `LimbLimitTree::roll_rest`, `limbAllowed`, `withinJointLimits`, `clampToJointLimits`.
- `src/unbound/animation/joint_limit_build.hpp/.cpp`: `buildLimbLimitTree`, whose Doxygen bounds the roll change of a node by `e_ψ = asin(e / sin φ_min) + s_u / cos(θu_max / 2)`. Callers of `limbBend`: `joint_limit_build.cpp` (the rest roll, about line 466; the node test, about line 627) and `joint_angles_test.cc`.
- The run log's A7 report: the skiing family scores exactly 0.5.

## Design

### 1. Roll reference (joint_angles)

- Each limb kind has a reference direction `u0` and a reference hinge `n0`. They are given as spherical coordinates in the same convention as `LimbDirections`:
  - arm: `u0 = lateralDirection(90°, 70°)` (forward, 20° below horizontal);
  - leg: `u0 = lateralDirection(90°, 0°)` (straight down);
  - both: `n0 = ℓ = +right` (`u0` lies in the sagittal plane, so `ℓ ⟂ u0`).
- `n_ref(u) = R_{u0→u}(n0)`, the shortest-arc rotation from `u0` to `u` applied to `n0`. It is defined everywhere except `u = −u0`:
  - arm: `−u0 = (90°, −110°)`, outside the arm's `α_u` domain [−60°, 200°] by 50° on either side;
  - leg: `−u0` is straight up, outside the leg's `α_u` domain [−30°, 120°].
  - Both singular points therefore lie outside the anatomy, as the old `−ℓ` did.
- The property that fixes the defect: for `u` in the sagittal plane (`θ_u = 90°`) the rotation is about `±ℓ`, so `n_ref(u) = ℓ` exactly. A hinge `n = ±ℓ` (a sagittal bend) then has the same `ψ` (0° or 180°) at every flexion.
- `ψ = atan2(dot(u, cross(n_ref, n)), dot(n_ref, n))` as before, in degrees, with −180 becoming 180.
- Engineering source: the arm's `u0` is the antipode of the centre of the arm's excluded `α_u` band (−160° to −60°, centre −110°). The leg's `u0` is its rest direction. A swing-twist reference must be singular somewhere on the sphere; this choice puts the singularity farthest from the anatomy.
- Constants in `joint_angles.hpp`: `k_arm_roll_reference` = `{theta 90, alpha 70}` and `k_leg_roll_reference` = `{theta 90, alpha 0}` (a small `struct SphericalDirection { double theta; double alpha; }`), with `rollReference(LimbKind)`.
- `LimbKind` moves from `joint_limits.hpp` to `joint_angles.hpp` (a data enum both headers name; `joint_limits.hpp` already includes `joint_angles.hpp`).
- `ψ_rest` is recomputed by the generator, as today (`roll_rest` of the rest limb).

### 2. Roll bound (joint_limit_build)

- In the `e_ψ` term of `buildLimbLimitTree`, `s_u / cos(θu_max / 2)` becomes `s_u / cos(β_max / 2)`.
  - `β` is the angle between `u0` and a direction of the node.
  - `β_max = min(180°, angle(u0, u_c) + s_u)`, with `u_c` the node's centre direction.
- When `β_max >= 179°` the node's roll is not bounded. A node may then not be decided by the roll rule (neither blocked nor allowed by it). It splits, and at `k_max_depth` it is blocked (conservative). Such nodes lie outside the domain anyway.
- The derivation stays in the header Doxygen, rewritten for `u0`:
  - `R_{u0→u}` turns a tangent vector at `u0` by the swing about `unit(cross(u0, u))`;
  - moving `u` by an angle `δ` changes the transported `n_ref` by at most `δ / cos(β/2)` about `u`, as the old term did with `β` measured from `ℓ`.
  - If the derivation yields a different factor, the coder uses the derived factor, states it in the Doxygen and the run log, and the falsification test below decides.

### 3. Anatomy predicate (joint_limits, public)

- `limbWithinAnatomy(kind, d, roll_rest)`: the anatomy part of the tree's node rule, exactly, for one direction pair. True iff:
  - `θ_u`, `α_u` lie in `limbDomain(kind)`'s intervals (closed);
  - `φ` lies in the bend range;
  - when `φ >= rollRuleMinBend(kind)` and `ψ` exists, `ψ` lies in `[roll_rest − half, roll_rest + half]` cyclically.
- `withinAnatomy(table, pose)`: per limb `limbWithinAnatomy` with the tree's `roll_rest`, plus the trunk test of `withinJointLimits`. It reports anatomy only, never clearance.
- The generator's anatomy test (step 1 of the node rule, at the node's centre) calls the same function, so there is one definition.

### Public API sketch

```cpp
// src/unbound/animation/joint_angles.hpp

/// \brief The two limb kinds: arms (parent: the chest) and legs (parent: the pelvis). Moved here
///   from joint_limits.hpp (PLAN-joint-limits-roll) so `limbBend` can name it.
enum class LimbKind : U8 { k_arm, k_leg };

/// \brief A direction as spherical coordinates about the lateral axis (degrees), the convention
///   of `LimbDirections` and `lateralDirection`.
struct SphericalDirection { double theta; double alpha; };

/// \brief The arm's roll reference direction (forward, 20 degrees below horizontal): the antipode
///   of the centre of the arm's excluded `alpha_u` band, so the reference's one singular
///   direction lies outside the arm's anatomy domain (PLAN-joint-limits-roll Design §1).
inline constexpr SphericalDirection k_arm_roll_reference{90.0, 70.0};
/// \brief The leg's roll reference direction (straight down); its antipode, straight up, lies
///   outside the leg's anatomy domain.
inline constexpr SphericalDirection k_leg_roll_reference{90.0, 0.0};

/// \brief `k_arm_roll_reference` or `k_leg_roll_reference`. Pure.
[[nodiscard]] constexpr SphericalDirection rollReference(LimbKind kind);

/// \brief The bend `phi` (degrees, [0, 180]) and roll `psi` (degrees, (-180, 180]; `nullopt` when
///   `sin phi < k_limb_straight_sine`) of a limb of kind `kind` with directions `d`.
/// \pre `d` finite; `u` is not the antipode of `rollReference(kind)` (within 1e-9 rad).
/// \detail `u`, `v` from `lateralDirection` in a frame with `right = (1,0,0)`, `forward =
///   (0,1,0)`, `up = (0,0,1)`; `phi = acos(dot(u, v))`; when `sin phi >= k_limb_straight_sine`:
///   `n = unit(cross(u, v))`, `u0 = lateralDirection(rollReference(kind))`, `n_ref =
///   R_{u0->u}(right)` (the shortest-arc rotation taking `u0` onto `u`, applied to `right`; unit
///   and orthogonal to `u`), `psi = atan2(dot(u, cross(n_ref, n)), dot(n_ref, n))` in degrees,
///   -180 becoming 180. Properties: for every `u` with `theta_u = 90` (the sagittal plane) `n_ref
///   = right` exactly, so every bend whose hinge is `+right` has the same `psi` at every
///   `alpha_u`, and likewise for `-right`; reversing the bend plane (`v` mirrored through the
///   line of `u`) changes `psi` by 180 (mod 360). Pure.
[[nodiscard]] LimbBend limbBend(LimbKind kind, LimbDirections const& d);

// src/unbound/animation/joint_limits.hpp

/// \brief Whether directions `d` of a `kind` limb are inside its anatomy (PLAN-joint-limits
///   Design §Anatomy domains, PLAN-joint-limits-roll): `theta_u` and `alpha_u` in
///   `limbDomain(kind)`'s closed intervals (`alpha_u` taken in [-180, 180) and also tested as
///   `alpha_u + 360` against an upper end above 180), `limbBend(kind, d).phi` in the bend range,
///   and, when `phi >= rollRuleMinBend(kind)` and `psi` exists, `psi` within
///   `roll_half_window` of `roll_rest` (cyclic, closed). Says nothing about clearance. The tree
///   generator's anatomy test is this function at a node's centre. Pure.
/// \pre `d` finite; `roll_rest` in (-180, 180].
[[nodiscard]] bool limbWithinAnatomy(LimbKind kind, LimbDirections const& d, double roll_rest);

/// \brief The anatomy verdict for one pose: `trunk_ok` exactly as `withinJointLimits`;
///   `limb_ok[i]` iff `limbWithinAnatomy` of limb `i`'s kind and directions with the table's
///   `roll_rest` of that kind; `all_ok` iff all five. Anatomy only: a limb may be `limb_ok` here
///   and still clip the trunk (use `withinJointLimits` or `bodySelfOverlaps` for clearance). For
///   every pose, `withinJointLimits(t, p).limb_ok[i]` implies `withinAnatomy(t, p).limb_ok[i]`
///   whenever the pose's directions lie strictly inside an allowed leaf. Pure.
/// \pre as `withinJointLimits`.
[[nodiscard]] JointLimitCheck withinAnatomy(JointLimitTable const& table, SkeletonPose const& pose);

// src/unbound/animation/joint_limit_build.hpp
/// \brief (changed Doxygen only) ... `e_psi = asin(e / sin phi_min) + s_u / cos(beta_max / 2)`,
///   `beta_max = min(180, angle(u0, u_c) + s_u)` with `u0 = rollReference(kind)`; a node with
///   `beta_max >= 179` is not decided by the roll rule ... (derivation kept in the header).
[[nodiscard]] LimbLimitTree buildLimbLimitTree(suit::SuitType suit, LimbKind kind, int max_depth);
```

## Acceptance criteria

For every suit:

- A1 `limbBend` uses the reference of Design §1, and every caller passes its limb kind.
- A2 Sagittal invariance: for `θ_u = 90°`, `α_u` in {0, 30, 60, 90, 120, 150, 180} (arm) or {−30, 0, 30, 60, 90, 120} (leg), and a bend of 10°, 45°, 90° and 135° in the sagittal plane toward `forward` of the bent limb, `ψ` is the same value within 1e-9 across `α_u`.
- A3 Rest and the old defect cases are anatomical:
  - `withinAnatomy` of the rest pose is `all_ok`.
  - `limbWithinAnatomy` is true for the arm with the upper arm raised forward to `α_u` 90°, 120° and 150° (θ_u 90°) and an elbow bend of 90° in the sagittal plane, and for the leg at hip flexion `α_u` 30°, 60° and 90° with a knee bend of 30°, 60° and 90° in the sagittal plane.
- A4 The roll-bound falsification test passes (Test contract).
- A5 PLAN-joint-limits' A1 to A6 still hold on the regenerated tables: determinism, the node and time budget, the round trip, the rigor test A4, rest `all_ok` (A5) and the clamp (A6).
- A6 The A7 report is re-run. Its figures (per suit, limb and family, old against new) are in the run log, and the skiing family is no longer exactly 0.5 on every suit. That is printed, not asserted.
- A7 `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.

## Test contract

Never pin `ψ_rest`, node counts or which cells are allowed.

- `rollReference`: returns the two constants; their antipodes lie outside `limbDomain(kind)`'s `α_u` interval (the relation, not the literals).
- `limbBend(kind, d)`:
  - `φ` classes as before (straight, 90°, folded);
  - straight gives `psi == nullopt`;
  - reversing the bend plane changes `ψ` by 180 (mod 360), for both kinds;
  - sagittal invariance (A2);
  - mirror: the left and right limbs of a mirrored pose give equal `ψ` (through `jointAngles`);
  - for a `u` within 1e-3° of the reference's antipode, the result is finite (it is outside the precondition; only "no NaN" is asserted).
- `limbWithinAnatomy`:
  - Classes per kind: inside every interval; `θ_u` and `α_u` each just outside either end; bend above the range; roll just inside and just outside the window at a bend above the threshold; the same roll outside the window at a bend below the threshold (true); the A3 cases (true).
  - The roll window is cyclic: with `roll_rest` near 180, a `ψ` near −180 within the window is inside.
- `withinAnatomy`: rest `all_ok`; a pose with one arm's elbow bent backward (roll about 180° from rest) gives false only at that limb; the trunk verdict equals `withinJointLimits`'.
- Implication: for 2,000 random poses inside allowed leaves (the baked tables), `withinJointLimits(..).limb_ok[i]` implies `withinAnatomy(..).limb_ok[i]`.
- Roll-bound falsification (generator library, as the movement-bound test): for 10,000 random nodes per kind at every depth with `β_max < 179°` and 100 random direction pairs in each node, whenever both the centre and the sample have `φ >= rollRuleMinBend(kind)`, the cyclic `|ψ − ψ_c|` never exceeds the node's `e_ψ`.
- Everything PLAN-joint-limits' test contract names keeps passing; tests that called `limbBend(d)` are rewritten to `limbBend(kind, d)` with unchanged assertions, except assertions on `ψ` values that encoded the old reference (they are replaced by the relations above).
- Smoke: the PLAN-joint-limits smoke (three suits walking, skiing, looking at ±89°, holding guns under `stepWorld`) also calls `withinAnatomy` on every frame: finite, and the rest frame of each suit is `all_ok`.
- Must not be tested: `ψ_rest`, node counts, the report's shares, generation time.

## Playtest steps

None. Nothing a player sees changes (the tables are test-time only, R2). The art critic gets no shots.

## Sequencing

1. **Move `LimbKind` (green).** Into `joint_angles.hpp`; `joint_limits.hpp` keeps compiling through its include. No behaviour change.
2. **Reference and bound (green).** `SphericalDirection`, the two constants, `rollReference`, `limbBend(kind, d)`, the callers, the bound in `buildLimbLimitTree` with its Doxygen derivation, and the falsification test. The tables regenerate through the genrules. Re-measure PLAN-joint-limits' A2 budget and stop if it is exceeded.
3. **Anatomy predicate (green).** `limbWithinAnatomy`, `withinAnatomy`, the generator's anatomy test routed through it, and their tests.
4. **Report (green).** Re-run the A7 report; record the old and new figures in the run log.

Not parallel with any plan touching `src/unbound/animation/joint_*`, `body_motion.hpp`, `skeleton_frame.hpp` or `unbound/modelling/suit/`.

Stop conditions:
- (1) PLAN-joint-limits' A2 budget is exceeded with the new reference.
- (2) The rigor test (PLAN-joint-limits A4) finds an overlap. A bound is wrong; do not loosen the test.
- (3) The roll-bound falsification fails and the coder cannot derive a factor that passes. Report the worst node (kind, depth, box, `β_max`, measured and bound).
- (4) A rest pose is not `all_ok` under the new reference (the rest roll lies outside its own window only if the reference is singular near rest; report the limb and `ψ`).

## Out of scope / follow-ups

- Adopting the tables in step 5's tests (PLAN-held-arm-reach and its successors).
- The clamp's speed (~4–14 ms per call): irrelevant while nothing clamps at runtime (R2).
- A per-kind `n0` other than `+right`, if a later playtest shows abducted arms rolling wrongly. Not needed for any defect known today.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source: the two references (antipode of the excluded band's centre, the leg's rest direction), the 179° cut-off (engineering margin before the singular point), the A2/A3 sample angles (engineering), the falsification sizes (PLAN-joint-limits' pattern).
- [x] No new dependency edge: everything stays in `animation:joint_angles`, `:joint_limits`, `:joint_limit_build`.
- [x] Simulation invariants untouched (presentation tables, test-time only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
