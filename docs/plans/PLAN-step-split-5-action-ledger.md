# PLAN-step-split-5-action-ledger: one helper for the late / in-time authored-action pattern

Status: ready (starts after PLAN-step-split-4-arm-vitals is merged)
Pair: normal
Backlog source: developer decision in planning: after the moves, fold the repeated late/in-time/decided pattern into one shared helper.
Concept sources: none (no behaviour change).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Series

Plan 5 of 5 (see `PLAN-step-split-1-contacts.md` "Series"). Behaviour-neutral: `kernel_identity_test` passes with the pinned hash and the existing `authored_actions_test.cc` (65 tests of `step()`'s apply mode) passes unchanged; no `*_test.cc` is edited in the refactor commit.

## Goal

Every action kind's authored half (a loop over late actions that gates, admits and applies each, then one in-time action gated, admitted and applied) is written once, in `AuthoredActions`, instead of nine times across the phase files.
A new action kind then needs only its gates and its effect, and the late-before-in-time rule, the admission order and the refusal bookkeeping cannot drift between kinds.

## Scope

- In: three template members of `AuthoredActions` (`forLate`, `forInTime`, `forKind`) in `src/unbound/physics/authored_actions.hpp`; the authored halves of dash and jump (`agent_drive.cpp`), slot switch, reload and fire (`hand_weapons.cpp`), melee swing (`melee_step.cpp`), grapple cut and arm throw (`arm_step.cpp`) use them.
- Out:
  - The decided path of each kind stays where it is (`else if (decided && gate)`): its gate and effect differ per kind and are already one line or two.
  - The arm's commit/release sequence (`takeLate(k_arm_commit, release_kind)` with two `takeInTime` calls before `stepArm`) stays explicit: it mixes two kinds in one late sequence and takes both in-time actions before the arm state they gate exists.
  - No change to `takeLate`, `takeInTime`, `admit`, `refuseRest` or to any gate.
  - Issue `low-26-10-19-13-late-action-back-dating.md` is not addressed here.

## Current state

After plans 1-4 (the shape is today's code at `physics_world.cpp:811-838` dash, `975-997` jump, `1421-1439` switch, `1478-1503` melee, `1567-1595` reload, `1626-1647` late fire and `1677-1683` in-time fire, `1793-1807` cut, `1840-1851` throw, moved verbatim into the phase files):

```cpp
if (authored.applying()) {
    for (AgentAction const* late : authored.takeLate(kind)) {
        if (authored.admit(late, late_gate(*late))) late_apply(*late);   // or: if (!admit) continue; apply
    }
    AgentAction const* const in_time = authored.takeInTime(kind);
    if (authored.admit(in_time, in_time != nullptr && in_time_gate(*in_time))) in_time_apply(*in_time);
} else if (decided_gate) { decided_apply(); }
```
Fire differs only in that its late loop runs before the fire-gate inputs are computed and its in-time admit sits in a ternary with the decided path; the in-time `takeInTime(k_fire)` is the next ledger call after the late fire loop. The cut sets `cut_requested = false` before its authored half.

## Design

- The members are templates defined in the header (no `std::function`, no allocation).
- Each fold keeps every gate and effect expression verbatim, moved into lambdas capturing the caller's locals by reference; the gate of an action is evaluated after the previous action's effect, exactly as the loops do today.
- Fire: `forLate(k_fire, gate, apply)` replaces the late loop in place; the in-time half becomes `authored.applying() ? authored.forInTime(k_fire, in_time_gate, [](AgentAction const&) {}) : decided` at the ternary's position (the shared fire effect after `fire_requested` stays as it is).

### Public API sketch

```cpp
// src/unbound/physics/authored_actions.hpp, members of AuthoredActions

/// \brief Works through every late action of `kind`: in `takeLate(kind)`'s order, each is
///   admitted when `gate(action)` holds (else refused with `k_gate_closed`) and, when admitted,
///   passed to `apply(action)` before the next action's gate is read.
/// \detail Returns the number admitted. For a deciding step (`!applying()`) it calls neither
///   functor and returns 0. `gate` takes `AgentAction const&` and returns bool; `apply` takes
///   `AgentAction const&`.
template <typename Gate, typename Apply>
int forLate(ActionKind kind, Gate&& gate, Apply&& apply);

/// \brief Takes the first in-time action of `kind`; when there is one, admits it when
///   `gate(action)` holds (else refuses it) and, when admitted, calls `apply(action)`.
/// \detail Returns whether it was admitted: false when there is no in-time action of `kind`
///   (nothing recorded, no functor called) and always for a deciding step.
template <typename Gate, typename Apply>
bool forInTime(ActionKind kind, Gate&& gate, Apply&& apply);

/// \brief `forLate(kind, late_gate, late_apply)`, then `forInTime(kind, in_time_gate,
///   in_time_apply)`; returns the number admitted (late plus in-time).
template <typename LateGate, typename LateApply, typename InTimeGate, typename InTimeApply>
int forKind(ActionKind kind, LateGate&& late_gate, LateApply&& late_apply,
            InTimeGate&& in_time_gate, InTimeApply&& in_time_apply);
```

### Blast radius

| Changed header | Target | Reverse deps (of 1160) |
|---|---|---|
| `physics/authored_actions.hpp` | `//src/unbound/physics:sim` | 203 |

Files: `authored_actions.hpp`, `agent_drive.cpp`, `hand_weapons.cpp`, `melee_step.cpp`, `arm_step.cpp` (5), one module. About 40 coder turns.

### Derived data

Kernel hash unchanged (the acceptance). No data shape changes.

## Acceptance criteria

1. Outside `authored_actions.hpp/.cpp`, `takeLate(` and `takeInTime(` appear only in `arm_step.cpp`'s commit/release sequence (grep).
2. Each of dash, jump, slot switch, melee swing, reload, grapple cut and arm throw uses `forKind`; fire uses `forLate` and `forInTime`.
3. The refactor commit edits no `*_test.cc`; `kernel_identity_test` and `authored_actions_test.cc` pass unchanged; `tools/run_tests.sh` is green.
4. The three merge-gate scripts pass.

## Test contract

In `authored_actions_ledger_test.cc` (added by plan 2):
- `forLate`: functors called in tick order (list order among equal ticks); a gate sees the effect of every earlier admitted action (a counter incremented by `apply` and read by `gate`); a refused action is not applied and lands in `refuseRest()` with `k_gate_closed`; returns the admitted count; a deciding ledger calls nothing and returns 0; in-time actions and other kinds are untouched.
- `forInTime`: with no in-time action of the kind, returns false, records nothing, calls nothing; with one, the gate decides admission and `apply` runs only when admitted; a second in-time action of the kind stays untaken (refused by `refuseRest`).
- `forKind`: the late functors run before the in-time ones; the count adds both; `performed()` lists the admitted actions in that order.
Must not be tested: the template's internal loop shape.

No smoke scenario: behaviour unchanged; the suite and the kernel hash are the end-to-end check.

## Playtest steps

None: no behaviour change.

## Sequencing

1. Add the three members to `authored_actions.hpp` (unused). Commit.
2. Fold dash and jump (`agent_drive.cpp`); run `kernel_identity_test` and `authored_actions_test.cc`. Commit.
3. Fold slot switch, reload, late and in-time fire (`hand_weapons.cpp`) and melee (`melee_step.cpp`); run the same two. Commit.
4. Fold grapple cut and arm throw (`arm_step.cpp`); run the same two and `tools/run_tests.sh`. Commit.
Any failure of the two tests is fixed in the fold, never by re-pinning or editing a test.

Not in parallel with any plan that edits the phase files or `authored_actions.*`.

## Out of scope / follow-ups of the series

For the developer to put on the backlog when wanted:
- `physics_world.hpp` sits in the data target `:types` but declares algorithms (`stepArm`, `stepMagazine`, `ArmTick`, `MagazineTick`, `shieldRegenRateHpPerSecond`, `resolveLandingVelocity`, `projectOntoSlice`, `applyDamage`, ...). Moving each next to its phase header (`arm_step.hpp`, `hand_weapons.hpp`, `vitals_step.hpp`, `body_contacts.hpp`) needs the tests' includes to follow, so it is its own plan.
- `:sim` is one library with 203 reverse dependencies: every header edit in any phase rebuilds most of the tree. Splitting the phase files into leaf targets would only help tests that depend on a leaf alone; worth measuring before planning.
- `step()`'s output assembly and held override (~150 lines of `out.*` assignments) could become `assembleAgentState(...)`; left in `step()` because it is the orchestration's own product.
- `stepWorld` (`world_step.cpp`, ~690 lines) already calls phase functions; a review of it against the same rule is a separate question.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (No premise: a behaviour-neutral refactor.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
