# PLAN-step-dip-data: presentation carries a decaying step dip

Status: ready
Pair: normal
Backlog source: docs/backlog/add-stepping-height.md (part 3a; the step-up itself landed, see STATUS physics; 3b is docs/plans/PLAN-step-dip-draw.md)
Concept sources: guidance/unbound - movement.csv row "physics? / general: … no ""unphysical"" transitions": the step-up is a one-tick lift (`physics/step_up.hpp`); this pair of plans makes it read as a knee dip, not a pop. No guidance/deviation file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The sim lifts a body onto a step edge in one tick (up to `k_step_height_mm` = 150 mm). The draft wants the view and the legs to take it as "a bump while skiing, or a small step while walking": deeper into the knees, then back to normal within 100–200 ms. This plan adds the data for that: each step's lift reaches presentation as a sample. The fold keeps a decaying "step dip" per agent, and replays carry it. Drawing it is PLAN-step-dip-draw. After this plan nothing looks different yet; the dip is in the data, ready to draw.

Draft (quoted): "lifting the ego view gently (within 100-200ms?) up. Animation wise, this does not need any fancy stepping animation (for now), but results in a "deeper into the knees" -> normal kind-of transition, think of a bump while skiing, or a small step while walking."

## Scope

- In:
  - `PresentationSample::step_rise` (`unbound/state/agent_presentation.hpp`). PLAN-step-dip-draw fills it in `step()`; this plan only declares it (default 0).
  - `AgentPresentation::step_dip` and `step_dip_at`: the dip's depth at its latest step tick.
  - New leaf `unbound/kinematics/step_dip.hpp` (`//unbound/kinematics:step_dip`): the recovery time, the cap and `stepDipAt`, the dip at any time.
  - `foldPresentation`: adds a sample's rise to the decayed dip, idempotent for a re-folded tick, capped, cleared on respawn.
  - Replay serialization of the two fields (`k_presentation` section) and the `k_snapshot_format_version` bump 81 → 82.
- Out:
  - Filling `step_rise` in `step()`, and any drawing: PLAN-step-dip-draw.
  - Network snapshots: they never carry presentation (`serialization.hpp`: `k_presentation` is replay-only).
  - `GameClient`'s authoritative presentation changes (no step stamp from snapshots). A joined client's own predicted steps, remotes' included, fold through its `predict()` as every sample does.

## Current state

- `unbound/state/agent_presentation.hpp`: `AgentPresentation`, the per-agent values only presentation reads (`last_dash_at`, `slot_paths`, …), and `PresentationSample`, one step's report (`dashed`, `shield_blocked`, …). `step()` builds the sample in `physics/physics_world.cpp`; `WorldStepEvents::presentation` carries it.
- `unbound/kinematics/presentation_fold.hpp` `foldPresentation(prev, before, after, sample, now)`: copies or stamps sample fields (`last_dash_at = now` when `dashed`) and clears them on a spawn hold (`after.live.vitals.spawn_hold_remaining_ns > 0`). `foldWorldPresentation` runs it per agent.
  - The client re-folds replayed steps after every snapshot (`client/game_client.hpp` `presentation()` doc, step (3)), so a tick can be folded twice. Today's stamps are idempotent (`= now`); an accumulating field must be too.
- `src/unbound/sync/serialization.cpp` `putAgentPresentation` / `getAgentPresentation`: per agent `ski_axis` … `spin_rising`, then `slot_paths`. The layout is documented in `serialization.hpp` (the `k_presentation` paragraph). `k_snapshot_format_version = 81` (`serialization.hpp:42`) is written at byte 4 of every serialized world. `replay/recorder.cpp` records presentation with `k_presentation`; the replay header checks the snapshot version (`replay/replay_codec.hpp`).
- The dash flash pattern this mirrors: `kinematics/jet_ground_effect.hpp` `dashFlashActive(presentation, now)` over `last_dash_at`, `k_dash_flash_ticks` = 15 (150 ms).

## Design

Modules: `state` (one header), `kinematics` (new leaf + fold), `sync` (serializer). Kinematics already depends on state; sync on both. No new package edge.

Numbers (in `step_dip.hpp`; engineering choices):
- `k_step_dip_recover_ns = 150'000'000` (150 ms): the middle of the draft's 100–200 ms.
- `k_step_dip_cap_mm = 150.0`: one step height (`physics/step_up.hpp` `k_step_height_mm`). Physics may include kinematics, so PLAN-step-dip-draw adds a `static_assert` tying them. A run of steps never sinks the body more than one step.

Dip curve: smoothstep recovery, `dip × (1 − u²(3 − 2u))` with `u = clamp(elapsed / k_step_dip_recover_ns, 0, 1)`. It starts at the full dip with zero slope and ends at 0 with zero slope, so neither the dip's start nor its end reads as a jolt.

Fold rule:
- With `sample->step_rise > 0` and (`prev.step_dip_at` empty or `now > *prev.step_dip_at`): `step_dip = min(stepDipAt(prev, now) + sample->step_rise, k_step_dip_cap_mm)` and `step_dip_at = now`.
- A sample at or before the stamped tick changes nothing, so the client re-folding a replayed tick does not deepen the dip.
- Both fields clear on a spawn hold, as `last_dash_at` does.

Serialization: after `slot_paths`, each agent entry adds `f64 step_dip` (mm) and `step_dip_at` (presence byte + tick, as `last_dash_at`). The decoder throws `std::runtime_error` when `step_dip` is not finite or is negative. Bump `k_snapshot_format_version` to 82.

### Public API sketch

`unbound/state/agent_presentation.hpp`:

```cpp
// AgentPresentation, new members (Doxygen added to the struct's \detail list):
//   `step_dip`: how far below its simulated height the body reads at `step_dip_at` after its
//   latest step-up, mm, in [0, k_step_dip_cap_mm] (kinematics/step_dip.hpp); 0 and
//   `step_dip_at` empty until the first step-up, and cleared while the agent is spawn-held.
    MilliMeterF64 step_dip{};
    std::optional<TickPoint> step_dip_at;

// PresentationSample, new member (Doxygen added to its \detail):
//   `step_rise`: the total upward lift this step's step contacts gave the body
//   (physics/body_contacts.hpp BodyContacts::step_lift), >= 0; 0 on a step without one.
    MilliMeterF64 step_rise{};
```

`unbound/kinematics/step_dip.hpp` (namespace `unbound`):

```cpp
/// \brief How long a step dip takes to recover, ns (150 ms; engineering, backlog "within
///   100-200ms").
inline constexpr std::int64_t k_step_dip_recover_ns = 150'000'000;

/// \brief The deepest a step dip gets, mm: one step height (physics/step_up.hpp
///   k_step_height_mm).
inline constexpr double k_step_dip_cap_mm = 150.0;

/// \brief How far below its simulated height `presentation`'s agent reads at `now` after its
///   latest step-up.
/// \detail 0 when `step_dip_at` is empty. Otherwise, with e = now - *step_dip_at in ns and u =
///   clamp(e / k_step_dip_recover_ns, 0, 1): `step_dip * (1 - u * u * (3 - 2 * u))`. So it equals
///   `step_dip` for e <= 0 (a time before the stamp reads as the stamp), is 0 for e >=
///   k_step_dip_recover_ns, is `step_dip / 2` at e = k_step_dip_recover_ns / 2, and never increases
///   with e. `now` may lie between ticks (a frame's pose time). Pure.
[[nodiscard]] MilliMeterF64 stepDipAt(AgentPresentation const& presentation, TickPoint now);
```

`foldPresentation` (`presentation_fold.hpp`) Doxygen, added to `\detail`, in this order:
- With `sample` and `sample->step_rise > 0`, and `prev.step_dip_at` empty or `now > *prev.step_dip_at`: `step_dip = min(stepDipAt(prev, now) + sample->step_rise, k_step_dip_cap_mm)` and `step_dip_at = now`. A sample whose `now` is at or before `prev.step_dip_at` keeps both fields.
- Then both fields are cleared when `after.live.vitals.spawn_hold_remaining_ns > 0`.

`serializeWorldState` Doxygen (`serialization.hpp`), `k_presentation` paragraph: insert after the slot paths "`f64 step_dip` (mm) and `step_dip_at` (presence byte + tick)". The `deserializeWorldState` throw list gains "a presentation `step_dip` that is not finite or is negative".

### Blast radius

- `//unbound/state:agent_presentation`: 604 reverse deps. Its edit is step 1 alone, adding members with defaults only.
- `//unbound/kinematics:presentation_fold`: 147. `//src/unbound/sync:serialization`: 180.
- New `//unbound/kinematics:step_dip`: deps `//unbound/state:agent_presentation`, `//unbound/common:units`. `:presentation_fold` adds it.
- Size: about 9 files (state header; new step_dip.hpp + kinematics BUILD; presentation_fold.hpp; serialization.hpp/.cpp; the two codec tests' version pins; `kernel_identity_test.cc` hashes), 3 modules, about 40–60 coder turns.

### Derived data

- `k_snapshot_format_version` 81 → 82. It is written into every serialized world, so:
  - both `k_kernel_identity_hash` and `k_ski_lock_identity_hash` (`physics/kernel_identity_test.cc`) change; the coder re-pins both to the values the test prints;
  - `sync/hand_slot_codec_test.cc:112` and `sync/slot_path_codec_test.cc:100` pin 81; the coder updates them to 82;
  - replays recorded before this plan no longer load (the header's version check). That is expected: dev formats are unversioned.
- Network snapshots: no layout change (they never set `k_presentation`), beyond the version byte every peer of the same build shares.
- STATUS's version block names the snapshot version; the orchestrator updates it at landing.

## Acceptance criteria

- `AgentPresentation` has `step_dip` (default 0) and `step_dip_at` (default empty); `PresentationSample` has `step_rise` (default 0); each is documented in its struct's `\detail`.
- `unbound/kinematics/step_dip.hpp` exists as `//unbound/kinematics:step_dip` with `k_step_dip_recover_ns`, `k_step_dip_cap_mm` and `stepDipAt` as sketched; `:presentation_fold` depends on it.
- `foldPresentation` implements the rule above.
- A replay world with presentation round-trips `step_dip` and `step_dip_at` bit for bit. `k_snapshot_format_version` is 82.
- Both kernel hashes are re-pinned, and `kernel_identity_test` passes.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

- `stepDipAt`:
  - empty `step_dip_at` → 0 for any `now` and `step_dip`;
  - `now == step_dip_at` → `step_dip`; `now` 1 ns before it → `step_dip`;
  - `now` at `step_dip_at + k_step_dip_recover_ns` and 1 ns before or after it → 0, a value > 0, 0;
  - at half the recovery → `step_dip / 2`;
  - non-increasing over a sweep of `now`;
  - a pose time between two ticks is accepted.
- `foldPresentation`:
  - no sample, or `step_rise == 0` → both fields equal `prev`'s;
  - a first rise r ≤ cap → `step_dip == r`, `step_dip_at == now`;
  - a second rise r2 at a later tick t2 → `step_dip == min(stepDipAt(prev, t2) + r2, cap)`;
  - two rises at consecutive ticks that sum above the cap → the cap;
  - a sample with `now` equal to or before `prev.step_dip_at` → unchanged (the re-folded replay tick);
  - `after` spawn-held → both cleared, whether or not a rise came with it;
  - the other fields keep their documented behaviour (the existing fold tests).
- Serialization:
  - round trip with `step_dip_at` empty and set;
  - `step_dip` 0 and the cap;
  - a decoder fed a negative or NaN `step_dip` throws `std::runtime_error`;
  - the version byte at offset 4 equals `k_snapshot_format_version`.
- Smoke: fold a sequence of samples (rise 120 mm at tick T, rise 80 mm at T + 5 ticks, a replayed sample at T + 5 again). Then `stepDipAt` at T + 5 equals `min(stepDipAt(after T, T + 5) + 80, cap)`, and the replayed fold left it unchanged.
- Do not test: the value 150 ms or 150 mm, beyond the relations stated; the shape of the curve beyond its endpoints, midpoint and monotonicity.

## Playtest steps

None: nothing is drawn by this plan (PLAN-step-dip-draw carries the playtest).

## Sequencing

1. `agent_presentation.hpp`: the three members with their Doxygen. Nothing reads them yet; green.
2. `kinematics/step_dip.hpp` + its BUILD target; `presentation_fold.hpp` rule and Doxygen, plus the `:step_dip` dep. Green.
3. `serialization.hpp/.cpp`: the two fields, the decoder checks, the version bump to 82. Update the two codec tests' version pins and re-pin both kernel hashes in `kernel_identity_test.cc`. Green.

Step 1 rebuilds most of the tree (604 dependents); keep it alone. It is disjoint from physics' `body_contacts` work, but not from another plan editing `agent_presentation.hpp` or `serialization.cpp`.

## Out of scope / follow-ups

- PLAN-step-dip-draw (next): `step()` fills `step_rise` from a new `BodyContacts::step_lift`, and the 3D renderer lowers the first- and third-person eye and the drawn body (`BodyMotion::drop`) by the dip.
- PLAN region steps (after the dip): region tops as steps. Support there is per centre column, so it needs its own design and probes (see STATUS physics and ISSUE 26-08-03-01).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here (data and a fixed curve); derived data is listed.
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (presentation is neither state nor wire; `stepWorld` unchanged).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
