# PLAN-buckler-break-stamp: the presentation records a buckler break

Status: ready
Pair: low
Backlog source: docs/backlog/hold-buckler-balance.md ("Buckler follow up: Blocks still give no feedback (no flash, sound or hit marker).")
Concept sources: guidance/unbound - numbers - weapons.csv row "buckler, no dmg, but absorbs frontal dmg at cost of energy". No deviation or under-playtest file touches the buckler.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The developer decided that the block that breaks a buckler gets a brighter, shorter flash than an ordinary block (PLAN-buckler-block-flash draws it). The renderer can only tell a break from a block if the presentation says so: today it stamps `last_buckler_block` on any block. Once the buckler is down, the state no longer shows why it fell (a hit, a shot, a release). This plan adds a second stamp, `last_buckler_break`, set on the step a `BucklerBlockEvent` with `dropped` lands on the agent. On its own it changes nothing a player sees.

## Scope

- In: `PresentationSample::buckler_broke`, `AgentPresentation::last_buckler_break`, their fold, and `stepWorld` setting the sample.
- Out:
  - any drawing (PLAN-buckler-block-flash);
  - a break by a hit the buckler absorbs nothing of. A blocking buckler with energy below `k_buckler_energy_per_hitpoint` absorbs 0 and raises no `BucklerBlockEvent` (`events.hpp` Doxygen), so it gets no break stamp. The pool sits at 1 energy for under a tenth of a second of drain, so this is accepted;
  - drops by a shot, by 0 energy from drain or jetting, by a reload or by release. These are not breaks.

## Current state

- `unbound/state/agent_presentation.hpp`:
  - `AgentPresentation` ends with `std::optional<TickPoint> last_buckler_block;` (Doxygen: "the tick of the latest buckler block ...; empty until the first, and cleared while the agent is spawn-held");
  - `PresentationSample` ends with `bool buckler_blocked = false;` (Doxygen: "true on the step the agent's raised buckler absorbed > 0 hitpoints (any `BucklerBlockEvent` with this `target_agent`)");
  - target `//unbound/state:agent_presentation`, 530 dependents. The header says it is never serialized.
- `unbound/kinematics/presentation_fold.hpp` `foldPresentation`:
  - stamps `if (sample->buckler_blocked) next.last_buckler_block = now;`;
  - clears it inside `if (after.live.vitals.spawn_hold_remaining_ns > 0 * ns) { next.last_dash_at.reset(); next.last_buckler_block.reset(); }`;
  - the `\detail` lists each stamp and each clear;
  - target `//unbound/kinematics:presentation_fold`, 119 dependents.
- `src/unbound/physics/world_step.cpp` (about line 805) sets the samples: `for (BucklerBlockEvent const& block : local_blocks) { for (PresentationSample& sample : samples) { if (sample.agent_id == block.target_agent) sample.buckler_blocked = true; } }`. Agents that died this tick get no sample.
- `src/unbound/physics/world_state.hpp` stepWorld Doxygen (lines 199-203): "... `buckler_blocked` = this tick's `events_out->buckler_blocks` hold one with that `target_agent`".
- `BucklerBlockEvent::dropped` (`unbound/state/events.hpp`): "true when this hit made the buckler fall (the rest reached the body, or the pool reached 0)". It is set from `FrontalDamage::dropped` (`physics/buckler_block.hpp`).
- Presentation is not part of `WorldState`, so `k_kernel_identity_hash` is unaffected.

## Design

- Modules: `state`, `kinematics`, `physics` (one loop line and Doxygen). No new edge.
- The sample is true when any of the agent's `BucklerBlockEvent`s this step has `dropped`. The fold stamps `last_buckler_break = now` from it and clears it on spawn hold, exactly like `last_buckler_block`. A break step also stamps `last_buckler_block` (it is a block too). The drawing gives the break precedence because the dome is down by then.

### Public API sketch

```cpp
// unbound/state/agent_presentation.hpp

struct AgentPresentation {
    // ... existing fields ...
    std::optional<TickPoint> last_buckler_break;
};
// \detail, after the last_buckler_block sentence: "`last_buckler_break`: the tick of the latest
//   block that broke the buckler (a `BucklerBlockEvent` on this agent with `dropped`); empty
//   until the first, and cleared while the agent is spawn-held."

struct PresentationSample {
    // ... existing fields ...
    bool buckler_broke = false;
};
// \detail, after the buckler_blocked sentence: "`buckler_broke` is true on the step a
//   `BucklerBlockEvent` with this `target_agent` and `dropped` set lands (so `buckler_blocked`
//   is true too)."
```

`foldPresentation` `\detail`:
- in the stamp list, after `last_buckler_block = now` when `buckler_blocked`: "`last_buckler_break = now` when `buckler_broke`";
- in the clear list: "`last_buckler_block` and `last_buckler_break` are cleared when `after.live.vitals.spawn_hold_remaining_ns > 0` (a respawned body does not show the previous life's block or break)".

`world_state.hpp` stepWorld Doxygen, after the `buckler_blocked` clause: "and `buckler_broke` = one of them has `dropped`".

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `unbound/state/agent_presentation.hpp` | `//unbound/state:agent_presentation` | 530 |
| `unbound/kinematics/presentation_fold.hpp` | `//unbound/kinematics:presentation_fold` | 119 |
| `src/unbound/physics/world_state.hpp` (Doxygen) | `//src/unbound/physics:types` | 249 |

`agent_presentation.hpp` rebuilds nearly half the tree (530 of 1263). This plan is that edit and nothing else, two additive defaulted fields, so the render plan after it stays in its subtree. Size: 4 files (`agent_presentation.hpp`, `presentation_fold.hpp`, `world_step.cpp`, `world_state.hpp`), three modules, about 20 coder turns.

### Derived data

- Kernel hash, snapshot version, wire, replays: unchanged (presentation is not serialized and not in `WorldState`).
- STATUS.md weapons bullet: the orchestrator adds `last_buckler_break` next to `last_buckler_block` at merge.

## Acceptance criteria

- `AgentPresentation::last_buckler_break` and `PresentationSample::buckler_broke` exist, last in their structs, with the Doxygen above.
- `foldPresentation` stamps and clears `last_buckler_break` as documented. All other fields behave as before.
- In `stepWorld`, for every suit as the wielder:
  - a hit the pool covers with energy to spare: sample `buckler_blocked` true, `buckler_broke` false;
  - a hit the pool covers only in part: both true;
  - a hit whose energy cost equals the pool exactly (pool reaches 0): both true;
  - a hit on a blocking buckler with energy 1: both false.
- `kernel_identity_test` passes with `k_kernel_identity_hash` unedited.

## Test contract

`foldPresentation`:
- a sample with `buckler_broke` (and `buckler_blocked`) sets both stamps to `now`;
- a later sample with `buckler_blocked` only moves `last_buckler_block` and keeps `last_buckler_break`;
- no sample keeps both;
- `after` spawn-held clears both;
- other fields as before.

`stepWorld` (setups of `buckler_block_smoke_test.cc` and the existing block-event tests, with the wielder's energy set before the hit; energies derived from `k_buckler_energy_per_hitpoint` and the observed hit, never literals):
- energy above `damage * k` → `buckler_broke` false;
- exactly `damage * k` → true;
- `damage * k - 1` → true;
- 1 → false;
- a disc whose direct hit is covered and whose blast in the same tick breaks it → true (any event of the step with `dropped`);
- an agent killed in the tick has no sample.

Smoke scenario: a chaingun stream on a raised, facing light wielder at full energy. The first step whose `buckler_blocks` hold an event with `dropped` has the wielder's sample `buckler_broke` true. Folding the run sets `last_buckler_break` to that step's tick, and every earlier step's sample has it false.

Do not test: energy or damage literals.

## Playtest steps

None (nothing visible; PLAN-buckler-block-flash carries the playtest).

## Sequencing

1. State and fold, alone:
   - add both fields and their Doxygen in `agent_presentation.hpp`;
   - add the stamp, the clear and the `\detail` in `presentation_fold.hpp`.

   Builds alone (defaulted fields; no producer yet).
2. Physics: in `world_step.cpp`'s block loop, also set `sample.buckler_broke = true` when `block.dropped`. Update the `world_state.hpp` Doxygen.

Parallel: disjoint from PLAN-buckler-block-marker and PLAN-buckler-block-sounds. PLAN-buckler-block-flash needs it merged first.

## Out of scope / follow-ups

- PLAN-buckler-block-flash draws the break flash from `last_buckler_break`.
- PLAN-buckler-block-net: a joiner learns of remote breaks from the `k_buckler_block` net event, which then needs to carry `dropped`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (Doxygen edits only).
- [x] Every number has a source; every criterion follows from `bucklerBlock` and `FrontalDamage::dropped` as documented.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none.
- [x] Playtest and issue IDs: none; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; the 530-dependent header edit is step 1 alone; 4 files.
- [x] Simulation invariants hold (`stepWorld` stays pure; no state change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
