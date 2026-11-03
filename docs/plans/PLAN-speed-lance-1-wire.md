# PLAN-speed-lance-1-wire: the melee key's level and the melee slot's deployed bit on the wire

Status: ready
Pair: normal (a wire-format change; small and fully specified otherwise)
Backlog source: docs/backlog/ZZZ-housekeeping.md, bullet "add weapon: speed lance", refined with the developer in planning (draft quoted in `PLAN-speed-lance-4-sim.md`).
Concept sources: guidance/unbound - numbers - weapons.csv row "speedlance,damage dependent on current velocity"; guidance/unbound - weapons - public summary.csv row "(speed) lance,weapon with a bit of range, damage proportional to relative speed"; guidance/unbound - gunplay.csv row "melee- / throw-keys,direct-use shortcuts available". No deviation file touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 1 of 5 of the speed lance. Series: **1 wire** (this) -> 2 row (`PLAN-speed-lance-2-row.md`) -> 3 rules (`PLAN-speed-lance-3-rules.md`) -> 4 sim (`PLAN-speed-lance-4-sim.md`) -> 5 visuals (`PLAN-speed-lance-5-visuals.md`, draft).

## Goal

The speed lance is held out for as long as the melee key is held. The sim therefore needs the key's *level* on the wire (today only the rising edge `melee_pressed` exists, and intents never reach the server) and one replicated bit saying the melee weapon is held out. This plan adds only the two fields, their codec and the key mapper's level. Nothing reads them yet. Doing it as its own step keeps the edits to `state:agent` (481 dependents) and `state:controls` (284) small and stable, so that plan 4 can stay inside `physics`.

## Scope

- In: `PlayerControls::melee_held` (control level, on the wire every tick); `AgentMelee::deployed` (live state, in every snapshot); both in the sync codec; `k_snapshot_format_version` + 1; `KeyMapper::map` sets `melee_held` from `InputAction::k_melee_attack`.
- Out: any reader of either field (plan 4); the weapon row (plan 2); bots, the tutorial boss, `scene_script`, `stress_client` and `course_dims` keep the default `false` and are not edited.

## Current state

- `unbound/state/controls.hpp`: `PlayerControls` (levels and view, on the wire every tick: `fire_held`, `laser_held`, ...) and `PlayerIntents` (edges, `melee_pressed`). Intents are encoded for replays and local paths, but the sim decides actions from them and the server learns of a swing only through the authored `ActionKind::k_melee_swing`.
- `unbound/state/agent.hpp`: `AgentMelee { swing_remaining_ns, cooldown_remaining, swing_yaw, swing_pitch }`.
- `src/unbound/sync/serialization.cpp`: `putControls`/`getControls`/`getCheckedControls` (field order: ..., `laser_held`, `fire_held`, `view_yaw`, ...), `putMelee`/`getMelee`; `serialization.hpp`: `k_snapshot_format_version = 72` (bump on any layout change, no back-compat reader: GUIDELINES "On-disk formats are unversioned in dev"). Replays reuse this codec, so old replays are rejected by the same byte.
- `src/unbound/input/keymap.cpp`: `out.controls.fire_held = at(InputAction::k_fire);`, `out.intents.melee_pressed = risingEdge(at(InputAction::k_melee_attack), m_prev_melee);`. The tutorial's gate masks `k_melee_attack` in the action levels before `map()` (`shell/tutorial_input.hpp`), so the new level is gated with no extra code.
- `shell/debug_spectate.cpp` `routedBodyControls` copies whole `PlayerControls`, so the new field travels with it without an edit.

## Design

- Modules: `state` (two headers), `sync` (codec), `input` (keymap). No new dependency edge.
- `PlayerControls`: add `bool melee_held = false;` directly after `fire_held`.
- `AgentMelee`: add `bool deployed = false;` after `swing_pitch`.
- Codec: `putBool`/`r.boolean()` of `melee_held` directly after `fire_held` in all three control functions; `putBool`/`r.boolean()` of `deployed` after `swing_pitch` in `putMelee`/`getMelee`. Bump `k_snapshot_format_version` by one (72 -> 73 at the time of writing; if another plan landed first, its value + 1).
- Keymap: `out.controls.melee_held = at(InputAction::k_melee_attack);` beside the `fire_held` line. Edge detection is unchanged.
- No config, binding, KEYS.md or map-format change.

### Public API sketch

```cpp
// unbound/state/controls.hpp, in PlayerControls after fire_held
/// The direct-use melee key's level this tick (`InputAction::k_melee_attack`); its rising edge is
/// `PlayerIntents::melee_pressed`. On the wire every tick, like `fire_held`; false for every
/// producer without a melee key (bots, scripted agents).
bool melee_held = false;

// unbound/state/agent.hpp, AgentMelee: extend the struct's \detail with
///   `deployed`: whether the melee slot's weapon is held out this tick (a weapon that is held out
///   while its key is held, instead of being swung); false in a freshly spawned state and for
///   every swung melee weapon. Replicated in every snapshot.
bool deployed = false;

// src/unbound/input/keymap.hpp, KeyMapper::map's \detail: add after the melee_pressed sentence
///   `controls.melee_held` is the level of `k_melee_attack` this frame (true on every frame the
///   key is down, including the frame of its rising edge), independent of `fire_held`.
```

`serializeWorldState`/`deserializeWorldState`, `serializePlayerInput`/`deserializePlayerInput`, `serializeWorldInput`/`deserializeWorldInput` and `serializePlayerControls`/`deserializePlayerControls` keep their signatures. Their round-trip contract now also covers the two fields.

### Blast radius

| Header | Target | Dependents (`rdeps`, of 993 cc targets) |
|---|---|---|
| `unbound/state/agent.hpp` | `//unbound/state:agent` | 481 |
| `unbound/state/controls.hpp` | `//unbound/state:controls` | 284 |
| `src/unbound/sync/serialization.hpp` | `//src/unbound/sync:serialization` | 109 |
| `src/unbound/input/keymap.hpp` | `//src/unbound/input:keymap` | 48 |

The two `state` headers are what most of the tree includes. This plan is the step that edits them, additive and API-stable (two defaulted members), so the feature plans after it do not. Size: 6 changed files (`controls.hpp`, `agent.hpp`, `serialization.hpp`, `serialization.cpp`, `keymap.hpp`, `keymap.cpp`) plus tests, 3 modules, about 25 coder turns.

## Acceptance criteria

- `PlayerControls::melee_held` and `AgentMelee::deployed` exist, default `false`, with the Doxygen above.
- A `WorldState` whose agents have `deployed` true and false in any mix survives `serializeWorldState` -> `deserializeWorldState` unchanged. A `PlayerInputState` and a `std::vector<PlayerControls>` with `melee_held` true or false survive their codecs unchanged.
- `k_snapshot_format_version` is one above its value before this plan.
- `KeyMapper::map` returns `controls.melee_held == true` on every frame `k_melee_attack` is down and `false` otherwise. `intents.melee_pressed` behaves exactly as before.
- No file outside `state`, `sync` and `input` (and their tests) changes. No sim code reads either field (`grep -rn "melee_held\|\.deployed" src/unbound/physics` is empty).
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- Snapshot codec (`serializeWorldState`/`deserializeWorldState`): classes: no agents; one agent with `deployed` true; several agents with mixed values. Assert field equality after the round trip. A buffer whose version byte is not `k_snapshot_format_version` is rejected (already covered: compare against the constant, never a literal).
- Input codecs (`serializePlayerInput`/`deserializePlayerInput`, `serializeWorldInput`/`deserializeWorldInput`, `serializePlayerControls`/`deserializePlayerControls`): `melee_held` true and false, together with `fire_held` in all four combinations (the two booleans are independent and adjacent on the wire).
- `KeyMapper::map`: a sequence of frames with `k_melee_attack` up, down, down, up: `melee_held` = false, true, true, false; `melee_pressed` = false, true, false, false. `k_fire` held alone leaves `melee_held` false; `k_melee_attack` held alone leaves `fire_held` false.
- Smoke: a `KeyMapper` frame with `k_melee_attack` down -> its `PlayerInputState` through `serializePlayerInput`/`deserializePlayerInput` keeps `melee_held`; a `WorldState` built with `rules::makeSpawnState` (or the existing serialization fixture) with `deployed = true` set on one agent round-trips.
- Do not test: the numeric version value, byte offsets or encoded sizes, any sim behaviour.

## Playtest steps

None: nothing a player can see changes. A join between two builds of this commit still works (covered by `net_session_test`).

## Sequencing

1. `controls.hpp` and `agent.hpp` fields with Doxygen. Builds alone (defaulted members).
2. Codec in `serialization.cpp`, version bump in `serialization.hpp`. Builds and the existing round-trip tests pass.
3. Keymap line and doc.

Runs before `PLAN-speed-lance-2-row.md` (both bump the same constant; run them in sequence, not in parallel). Disjoint from `PLAN-speed-lance-3-rules.md`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
