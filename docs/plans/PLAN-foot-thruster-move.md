# PLAN-foot-thruster-move: foot thrusters leave the lane behind the heel

Status: ready
Pair: low
Backlog source: docs/backlog/improve-visual-fidelity-body-modelling.md (thruster firing); developer decisions of 2026-11-17 in `docs/plans/PLAN-RUNWAY-visual-fidelity.md` (decision 21: foot thruster to the back-outward diagonal; for the heavy a pair, forward on the boot is fine)
Concept sources: none (orb centres are presentation: `derivedThrusterLayout`, "An orb may lie outside the hit capsule (presentation only)"; no `guidance/` row places them, no deviation file touches them)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The rear foot thruster sits directly behind the shin, in the lane the main thrusters fire down through: it stops the medium's mains at 0 to 1 degrees of forward lean and two of the heavy's at 2 and 7.
It moves out of that lane: on the medium to the back-outward diagonal, on the heavy both foot thrusters become a pair on the boot's outer side, ahead of the ankle. This is the second prerequisite of `PLAN-flight-seated-pose`.

## Scope

- In: `derivedThrusterLayout`'s two foot rules; the fields of fire of the two foot roles on a suit with a foot pair.
- Out: every other orb, the firing rule, leg poses, the foot roots' rule (`thrusterRoots` casts from the pod toward the shin, whatever the pod's place), opening new directions for the moved pods (see Design).

## Current state

- `unbound/modelling/suit/thruster_placement.hpp` `derivedThrusterLayout`: `k_foot_rear = (hip_half_width, floor5(min(-(shin_radius.end + inflation / 2 + R), foot_forward - foot_half.forward - inflation - c)), ankle_up)`; `k_foot_outer = (hip_half_width + outer_off, f, ankle_up)` with `outer_off = ceil5(max(shin_radius.end + inflation / 2 + R, foot_half.right + inflation + c))` and `f` set back to clear the waist's column. Shipped: medium rear (98, -125, 115); heavy rear (120, -145, 140), outer (270, 0, 140). The light has no foot pod.
- `unbound/modelling/suit/thruster_field.hpp` `thrusterForbiddenMask(suit, role)`: `k_foot_rear`: `f == 1 || (f == 0 && o == -1) || (o, f, u) == (0, 0, 1)` (13 allowed); `k_foot_outer`: `o == -1 || u == 1` (11 allowed); "Only the bottom-row roles depend on `suit`".
- `unbound/modelling/suit/thruster.hpp`, the role list: "`k_foot_rear` behind the shin at the ankle (medium, heavy); `k_foot_outer` outside the shin at ...".
- The backpack prune has merged (`backpack_bottom_up` 1131 and 1211 on `main`).

## Design

Two headers of `//unbound/modelling:suit` and one comment in a third. No sim, wire or config change.

**Placement.** With `outer_off` as today and four new constants:

- A suit without `k_foot_outer` (medium): `k_foot_rear = (hip_half_width + k_foot_diagonal_offset, -k_foot_diagonal_offset, ankle_up)`.
- A suit with `k_foot_outer` (heavy): `k_foot_rear = (hip_half_width + outer_off + k_foot_pair_outset, k_foot_pair_lead, ankle_up)` and `k_foot_outer = (the same right, k_foot_pair_lead + k_foot_pair_pitch, ankle_up)`.

The variables `heel`, `outer_right`, `outer_forward` and the waist-column loop go. Shipped results: medium rear (203, -105, 115); heavy rear (290, 15, 140), outer (290, 145, 140).

**Fields.** A suit "has paired feet" when `thrusterRoles(suit)` holds `k_foot_outer`. `k_foot_rear`: `f == 1 || (o == -1 && (f == 0 || paired)) || (o, f, u) == (0, 0, 1)` (13 allowed unpaired, 10 paired: the paired pod sits outside the boot, so every inward direction runs into its own leg). `k_foot_outer`: `o == -1 || u == 1 || (o, f, u) == (0, -1, 0)` (10 allowed: straight back runs into the rear pod of the pair). The moved pods could also fire in some directions their roles forbid today (forward ones on the heavy); those stay forbidden here: a firable column is one armour must keep out of, and that was not measured.

Probes:
- `generated/probe/thruster-layout-2/` (BASE `3149d16`), `foot-pair-1/`, `-2/` (BASE `4d8a370`; exact flame test, straight legs and seated). Medium diagonal pod: 6 mm clear of the boot, straight-down fire clear to 24 degrees of lean (today 5), 73 % of the sphere clear (today 56 %), shoulder pod unchanged; further out than about 190 mm from the shin it blocks the shoulder pod. Heavy: the back-outward diagonal lies under the upper main, a pair fore and aft of the ankle under the waist pod (waist stopped at 2 degrees, today 5); the forward pair clears the boot by 15 mm, has 50 mm between the pods, each clear to 40 degrees with 57 to 64 % of the sphere (today 56 and 59 %), waist pod 6 degrees, no main stopped by a foot pod in any pose.
- `generated/probe/foot-move-2/` (BASE `6917b0a`, this plan's two edits applied): the pods land on the centres above; every allowed direction of every pod is clear at rest (`allowed_blocked = 0` on all 14 right-side pods; heavy foot roles 10 allowed each); `bazel test //...` finished, 731 of 733 targets pass. Failing: `//unbound/modelling:thruster_field_test` (three cases that state the old field rule and its counts) and `//unbound/modelling:suit_geometry_test` (two cases that state the old placement rule: the rear pod behind the shin, the outer pod set back for the waist column). No hash, hold table, tube table, layout, root or armour test moved.

Numbers (engineering, from the probes), in `thruster_placement.hpp`:

| Constant | Value |
|---|---|
| `k_foot_diagonal_offset` | 105 mm |
| `k_foot_pair_outset` | 20 mm |
| `k_foot_pair_lead` | 15 mm |
| `k_foot_pair_pitch` | 130 mm |

### Public API sketch

`unbound/modelling/suit/thruster_placement.hpp`:

```cpp
/// \brief How far out and how far back of the shin axis a lone rear foot orb sits: on the
///   back-outward diagonal, clear of the boot and outside the lane the mains fire down through
///   (engineering).
inline constexpr MilliMeterI32 k_foot_diagonal_offset = 105 * mm;
/// \brief How far a foot pair sits further out than the outer foot rule's offset (engineering).
inline constexpr MilliMeterI32 k_foot_pair_outset = 20 * mm;
/// \brief How far ahead of the shin axis the rear orb of a foot pair sits (engineering).
inline constexpr MilliMeterI32 k_foot_pair_lead = 15 * mm;
/// \brief How far ahead of the pair's rear orb its front orb sits (engineering).
inline constexpr MilliMeterI32 k_foot_pair_pitch = 130 * mm;
```

`derivedThrusterLayout` Doxygen, the two foot bullets become:

```cpp
///   - `k_foot_rear` on a suit without `k_foot_outer`: `(hip_half_width + k_foot_diagonal_offset,
///     -k_foot_diagonal_offset, ankle_up)`: behind and outside the shin, the orb's centre at the
///     ankle joint's height.
///   - On a suit with `k_foot_outer` the two foot orbs are a pair on the boot's outer side, ahead
///     of the ankle: with `x = hip_half_width + ⌈max(shin_radius.end + inflation / 2 + R,
///     foot_half.right + inflation + c)⌉₅ + k_foot_pair_outset`, `k_foot_rear = (x,
///     k_foot_pair_lead, ankle_up)` and `k_foot_outer = (x, k_foot_pair_lead + k_foot_pair_pitch,
///     ankle_up)`.
```

and the closing sentence keeps "every `right` and `forward` is a multiple of 5 except the foot pods' `right`".

`unbound/modelling/suit/thruster_field.hpp`, `thrusterForbiddenMask` Doxygen, the foot part becomes: "`k_foot_rear`: `f == 1 || (o == -1 && (f == 0 || paired)) || (o, f, u) == (0, 0, 1)`, `paired` true when `thrusterRoles(suit)` has `k_foot_outer` (13 allowed unpaired: every backward direction, down, and the three outward ones; 10 paired: no inward one); `k_foot_outer`: `o == -1 || u == 1 || (o, f, u) == (0, -1, 0)` (10 allowed). The bottom-row roles and `k_foot_rear` depend on `suit`."

`unbound/modelling/suit/thruster.hpp`, the role list: "`k_foot_rear` at the ankle: behind and outside the shin (medium), the rear orb of the foot pair on the boot's outer side (heavy); `k_foot_outer` the pair's front orb (heavy)".

The code is the probe's (`generated/probe/foot-move-2/probe.patch`, the two modelling headers) with the literals 105, 20, 15, 145 replaced by the constants (`15 + 130` for the front orb).

### Blast radius

- All three headers belong to `//unbound/modelling:suit`, which almost the whole tree includes: this plan is that one step and nothing else.
- Size: 3 files, about 20 coder turns, one full rebuild.

### Derived data

- Kernel hash, snapshot version, hold tables, tube tables, arm layouts, baked maps, thruster roots, armour clearances: unchanged (the probe's full suite pins them and passed).
- The thruster clearance tables and `suitExhaustRays` are computed at start-up and change with the pods.
- Tests whose contract changes (the tester's): `unbound/modelling/thruster_field_test.cc` (`EveryBitIsTheRolesDocumentedPredicate`, `EachRoleAllowsItsDocumentedCount`, `OnlyTheBottomRowRolesDifferBetweenSuits`), `unbound/modelling/suit_geometry_test.cc` (`FootOrbsSitAtTheAnkleTheOuterLevelWithAndOutwardOfTheRear`, `TheOuterFootOrbIsSetBackJustFarEnoughToClearTheWaistColumn`).
- `docs/background/suit.md` if it says where the foot thrusters sit (developer's file; the orchestrator flags it).

## Acceptance criteria

- `suitThrusters(medium)`'s right `k_foot_rear` centre is `(hip_half_width + k_foot_diagonal_offset, -k_foot_diagonal_offset, ankle_up)`; the heavy's right foot pair is as the two rules give; left twins mirror; no other orb of any suit moves.
- For every suit, every pod and every jet direction its role allows: the exhaust clears the body, the pack and every other orb at rest (`suitThrusterFieldViolations(suit, k_thruster_flame_length)` is empty).
- The heavy's `k_foot_rear` and `k_foot_outer` each allow 10 directions, the medium's `k_foot_rear` 13.
- On the medium and the heavy, no main thruster's straight-down exhaust, tilted forward by 0 to 3 degrees, is stopped by a foot orb (`flameClearsOrb` against the foot pods holds).
- `tools/run_tests.sh` passes.

## Test contract

`derivedThrusterLayout` / `suitThrusters`: the two rules as relations to `hip_half_width`, `ankle_up` and the constants; a suit with a pair has both foot orbs at one `right` and one `up`, the outer ahead of the rear by `k_foot_pair_pitch`, both ahead of the shin axis; a suit without has its rear orb behind and outside the shin by equal amounts; the light has none; mirror twins.

`thrusterForbiddenMask`: each foot role's documented predicate bit for bit, per suit; the allowed counts as documented; `k_foot_rear` differs between a paired and an unpaired suit exactly in the three inward-backward directions; every other role as before.

Strict field (existing behaviour, new places): every allowed direction of every pod clear at rest on every suit.

Smoke: `buildThrusterClearance` for every suit builds, and `thrusterRoots` returns a root for every foot pod without throwing.

Not to be tested: the four constants' values, the pods' coordinates as literals, the measured shares and leans.

## Playtest steps

- P-REN-98 Foot thrusters (medium and heavy, each faction, `tools/scene_viewer/scenes/thruster_a_idle.sh`, `thruster_d_jet_down.sh` and in game from behind, the side and above; walking, jetting up, backpedalling with the jet): the medium carries one thruster per foot behind and outside the ankle; the heavy carries two per foot side by side along the boot's outer edge, ahead of the ankle. Correct: nothing behind the heel; the trunks reach the pods from the shin without crossing the boot; when jetting straight up while standing, the mains' flames pass the feet freely. Wrong: a pod sunk in the boot or the shin armour; the heavy's pair touching each other; a foot flame through the other foot or the boot. Over: the pods standing so far out that the feet read as outriggers.

## Sequencing

1. The four constants, the two rules and the Doxygen in `thruster_placement.hpp`; the field rule and its Doxygen in `thruster_field.hpp`; the role comment in `thruster.hpp`. One commit; `bazel build //...` rebuilds most of the tree once.

Not in parallel with another plan that edits `//unbound/modelling:suit` headers.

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
- [x] Simulation invariants in GUIDELINES.md hold (the suite's hash tests passed on the probe).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established: the look of the pods and their trunks (the prober cannot render); the pods on a posed body (walking, crouching, ski stance: they ride the shin, which was not swept against the other leg or the ground); the directions the moved pods could additionally fire.
