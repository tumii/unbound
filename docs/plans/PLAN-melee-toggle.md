# PLAN-melee-toggle: a toggle option for the hold-to-deploy melee weapons

Status: ready
Pair: low
Backlog source: docs/backlog/hold-buckler-balance.md ("Input feature: Toggle behavior for "hold" melee (input option)")
Concept sources: none. An input preference with no CSV row. The neighbouring options it copies are `attach_mode` and `trajectory_preview_toggle` (`src/unbound/config/game_config.hpp`).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The speed lance and the buckler stay out only while the melee key is held. Holding a key for seconds while aiming, firing and jetting is tiring and fights other bindings. A new input setting `melee_deploy_toggle` lets one press raise the weapon and the next press lower it. The latch lets go by itself whenever the sim drops the weapon (empty pool, a shot under the buckler, a reload, a lance hit). That way the next press always means "raise". The sim does not change: it still sees a press edge to deploy and a held level to keep the weapon out.

## Scope

- In: `KeymapSettings::melee_deploy_toggle` (default false) and `EgoContext::melee_deployed`. In `KeyMapper::map`, `k_melee_attack` toggles the held level for a hold-to-deploy melee weapon (`holdsToDeploy`: speed lance, buckler).
- In: the input config field `melee_deploy_toggle` (bool, input domain, default false), in the shipped `configs/default.input.cfg`. The app copies it into the key mapper's settings.
- Out: fire with the melee slot drawn stays hold in both modes. Decided with the developer: only the melee key toggles.
- Out: swung melee weapons (sword, shock baton) behave as today whatever the setting.
- Out: any sim, wire or snapshot change.
- Out: the first-start wizard (it leaves the setting at its default).
- Out: KEYS.md (the orchestrator owns it; text under "Design").

## Current state

- `src/unbound/input/keymap.hpp` / `.cpp`, `KeyMapper::map`:
  - `out.controls.melee_held = at(InputAction::k_melee_attack)` (the level);
  - `out.intents.melee_pressed = risingEdge(at(k_melee_attack), m_prev_melee)`;
  - `m_prev_melee` is stored at the end of `map`;
  - `reset()` sets `m_prev_melee = true`, so a key held across a reset fires no edge.
  - Attach already has a toggle (`AttachMode::k_toggle`, latch `m_attach_toggled`, cleared on the ego's lost lock: `!ego.attached && m_prev_attached`). That is the pattern to copy.
- `KeymapSettings` (same header) holds the player preferences. `EgoContext` holds the ego as of the last published view: `weapons`, `current_slot`, `attached`, ...
- `src/unbound/shell/ego_context.cpp` `egoContextFrom` fills `EgoContext` from `view.local.state` (a `PlayerState`) and leaves the defaults when `!view.local.has_body`.
- The sim (`src/unbound/physics/melee_step.hpp` `takeMelee`) deploys a hold-to-deploy weapon only on a press edge. It keeps it while `melee_held || (fire_held && current_slot == k_melee)`, and drops it when that level falls. A held level never re-deploys. `holdsToDeploy(w)` is in `unbound/game/speed_lance.hpp` (target `//unbound/game:speed_lance`).
- Config:
  - `src/unbound/config/game_config.hpp` has `bool trajectory_preview_toggle = false;` and `bool marker_laser_toggle = false;` in the input block;
  - `src/unbound/config/game_config_fields.cpp` registers them as `BoolField` under `ConfigSection::k_input`;
  - `configs/default.input.cfg` carries `marker_laser_toggle = false` followed by `jet_down_enabled = true`.
  - The in-game settings menu (`src/unbound/app/config_menu.cpp`) lists every field of a domain from `fieldDescriptors()`, so a new field shows there without menu code.
- `src/unbound/app/main.cpp` `apply_bindings` copies config into `keymap_settings` (`attach_mode`, `dash_while_carrying`, ...). It re-runs on every settings change.
- `src/unbound/shell/controls.cpp` resets the key mapper when `has_body` changes. The latch therefore never survives a death or a spawn.

## Design

- Modules:
  - `input` (`keymap.hpp`/`.cpp`, BUILD dep `//unbound/game:speed_lance`; `input -> game` is an existing edge, the target already depends on `//unbound/game:arm_item` and `:loadout`);
  - `shell` (`ego_context.hpp`/`.cpp`, a Doxygen line and one assignment);
  - `config` (one field);
  - `app` (one assignment in `main.cpp`);
  - `configs/default.input.cfg`.
- KeyMapper state: `bool m_melee_toggled = false;` and `bool m_prev_melee_deployed = false;`. `reset()` sets both false.
- Rule in `map`. Write `level = at(k_melee_attack)`, `rose = risingEdge(level, m_prev_melee)` (unchanged edge) and `toggles = settings.melee_deploy_toggle && holdsToDeploy(ego.weapons[InventorySlot::k_melee])`.
  - `!toggles`: `melee_held = level`, `melee_pressed = rose` (today's behaviour), `m_melee_toggled = false`.
  - `toggles`, in this order:
    1. If `m_prev_melee_deployed && !ego.melee_deployed` (the view shows the weapon dropped), set `m_melee_toggled = false`.
    2. If `rose && ego.melee_deployed`: a lowering press. `m_melee_toggled = false`, `melee_pressed = false`.
    3. Else if `rose`: a raising press. `m_melee_toggled = true`, `melee_pressed = true`.
    4. Else `melee_pressed = false`.
    5. `melee_held = m_melee_toggled`.
  - Every frame, at the end: `m_prev_melee_deployed = ego.melee_deployed`.
- Why the lowering press must not send an edge: the buckler's and the lance's cooldown (700 ms from the commit) is long over after a few seconds up. A lowering press with an edge would raise the weapon again on the same tick the level falls.
- Why the latch keys on the ego's state, not only its own flip: the sim drops the weapon on its own (empty pool, a shot under the buckler, a reload, a lance hit). A pure flip latch would then need two presses to raise it again.
- Accepted quirks, written into the Doxygen:
  - A raising press the sim refuses (cooldown, no energy, a reload) leaves the latch set while the ego stays down. The next press is again a raising press, since the ego is not deployed, so no extra press is ever needed. While that stale latch is set, a deploy made with fire on the drawn melee slot stays up after fire is released, until the next melee press.
  - A second press within the frames before the view shows the raise is another raising press.
- `EgoContext::melee_deployed` = `view.local.state.live.melee.deployed` (false without a body).
- Config: in `GameConfig`, after `marker_laser_toggle`, add `bool melee_deploy_toggle = false;` with the comment "Whether the melee key toggles the speed lance or the buckler (one press raises, the next lowers; the latch clears when the weapon drops) instead of holding it out while held." Register `{"melee_deploy_toggle", ConfigSection::k_input, BoolField{&GameConfig::melee_deploy_toggle}}` after `marker_laser_toggle`. Add `melee_deploy_toggle = false` after `marker_laser_toggle = false` in `configs/default.input.cfg`.
- App: `keymap_settings.melee_deploy_toggle = config.melee_deploy_toggle;` in `apply_bindings`, beside `dash_while_carrying`.
- KEYS.md (the orchestrator, at merge). Melee attack row becomes: "... holds the speed lance out or the buckler up while held; with input setting `melee_deploy_toggle = true` a press raises them and the next press lowers them".
- Threads: the shell's frame thread only (KeyMapper lives in `ControlsState`). No wire change: `melee_held` and `melee_pressed` already travel.

### Public API sketch

```cpp
// src/unbound/input/keymap.hpp

struct KeymapSettings {
    // ... existing fields ...
    /// Whether `k_melee_attack` toggles a hold-to-deploy melee weapon (`holdsToDeploy`: speed
    /// lance, buckler) instead of holding it out while held. See `KeyMapper` for the rule.
    bool melee_deploy_toggle = false;
};

struct EgoContext {
    // ... existing fields ...
    /// The ego's melee weapon is out (AgentLive::melee.deployed): a raised buckler or a held-out
    /// speed lance. False without a body.
    bool melee_deployed = false;
};
```

`KeyMapper`'s class Doxygen: replace the sentence on `controls.melee_held` with:

```text
`controls.melee_held` and `intents.melee_pressed`. While the toggle is inactive
(`!settings.melee_deploy_toggle`, or the ego's melee weapon `ego.weapons[k_melee]` is not
`holdsToDeploy`, game/speed_lance.hpp), `melee_held` is the level of `k_melee_attack` this frame
(true on every frame the key is down, the edge frame included) and `melee_pressed` its rising
edge; the toggle latch is cleared. While the toggle is active, in this order:
  (1) the latch clears on a frame where `ego.melee_deployed` is false after being true the
      previous frame (the weapon dropped, whoever dropped it);
  (2) a rising edge of `k_melee_attack` with `ego.melee_deployed` true clears the latch and sets
      no `melee_pressed` (a lowering press);
  (3) any other rising edge sets the latch and `melee_pressed` (a raising press);
  (4) `melee_held` is the latch, whatever the key's level.
So one press raises and the next press lowers. After the sim drops the weapon, the next press
raises again. A raising press the sim refuses leaves the latch set; the next press is again a
raising press. A press made before the view shows the raise is another raising press. Both
fields are independent of `fire_pressed`/`fire_held`: fire with the melee slot drawn is never
toggled. `reset()` clears the latch.
```

```cpp
// src/unbound/shell/ego_context.hpp, egoContextFrom's \detail: add `melee_deployed` to the
// fields that "come straight from `view.local.state`" (`live.melee.deployed`).
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/input/keymap.hpp` | `//src/unbound/input:keymap` | 49 |
| `src/unbound/shell/ego_context.hpp` (Doxygen) | `//src/unbound/shell:ego_context` | 14 |
| `src/unbound/config/game_config.hpp` | `//src/unbound/config:config` | 87 |

Of 1263 targets. Size: 9 files:
- `keymap.hpp`, `keymap.cpp`, `src/unbound/input/BUILD.bazel`;
- `ego_context.hpp`, `ego_context.cpp`;
- `game_config.hpp`, `game_config_fields.cpp`;
- `main.cpp`;
- `configs/default.input.cfg`.

Four modules, each a few lines. About 35 coder turns. No sim.

### Derived data

None. No snapshot, wire, kernel hash or map change. The setting's default (false) keeps every existing config's behaviour.

## Acceptance criteria

- `KeymapSettings::melee_deploy_toggle` and `EgoContext::melee_deployed` exist with the Doxygen above. `KeyMapper`'s Doxygen states the toggle rule (1)-(4).
- With `melee_deploy_toggle` false, `map`'s `melee_held`/`melee_pressed` equal today's for every input (existing `keymap_test` cases pass unchanged).
- With it true and a buckler or speed lance in `ego.weapons[k_melee]`:
  - a press with `ego.melee_deployed` false gives `melee_pressed` on that frame and `melee_held` true on every later frame with the key released, until a clearing event;
  - a press with `ego.melee_deployed` true gives `melee_pressed` false and `melee_held` false from that frame;
  - `ego.melee_deployed` going true to false clears `melee_held`;
  - `reset()` clears it.
- With it true and a sword or shock baton in the melee slot, `melee_held`/`melee_pressed` equal the hold behaviour.
- `egoContextFrom` sets `melee_deployed` from `view.local.state.live.melee.deployed`, and false without a body.
- `melee_deploy_toggle` parses from the input domain as a bool, defaults to false, and appears in `configs/default.input.cfg`. `apply_bindings` copies it into `keymap_settings`.

## Test contract

`KeyMapper::map` with `melee_deploy_toggle` (drive frames with a non-decreasing `now`; `EgoContext` with `has_body = true` and `weapons[k_melee]` set):
- Classes:
  - setting off × each melee weapon: hold behaviour (level and edge);
  - setting on × swung weapon (sword, shock baton): hold behaviour;
  - setting on × hold-to-deploy weapon (buckler, speed lance): the toggle.
- Toggle sequences (buckler and speed lance each):
  - raise and stay up: press (deployed false), release; the view then reports deployed true for some frames. `melee_held` stays true throughout, and `melee_pressed` only on the press frame.
  - lower: next press with deployed true gives no `melee_pressed`, and `melee_held` is false from that frame.
  - sim drop: deployed true then false (no key) clears `melee_held`. The next press is a raising press (`melee_pressed` true).
  - a refused raise: press with deployed false, the view never reports deployed. `melee_held` stays true. The next press is again a raising press.
  - drop and press on the same frame (previous frame deployed true, this frame false, rising edge): a raising press.
  - key held down across frames: one edge only (no repeated toggles).
  - `reset()` mid-latch: `melee_held` false, and a still-held key gives no edge until released and pressed again.
  - changing `ego.weapons[k_melee]` from buckler to sword while latched: hold behaviour from that frame, latch cleared. Back to buckler: `melee_held` false until a press.
- `fire_held`/`fire_pressed` are identical between toggle on and off for the same levels.

`egoContextFrom`: `melee_deployed` mirrors `live.melee.deployed` (both values); false with `has_body` false.

Config: `melee_deploy_toggle` round-trips through the input domain (true and false); missing means false.

Smoke: in `src/unbound/shell/controls_test.cc` style, through `updateControls` with `keymap_settings.melee_deploy_toggle = true`, a buckler loadout and a view whose `local.state.live.melee.deployed` the test sets per frame. Sequence:
1. Press and release melee: the output input's `controls.melee_held` stays true.
2. Set the view's deployed true for a frame, then press again: `melee_held` false.
3. Press again: true.
4. Set deployed true then false (a sim drop): `melee_held` false.

Do not test: frame counts of the stale-view window, KEYS.md text, the menu's drawing.

## Playtest steps

P-CFG-38 Melee toggle (`./play`, `testbed`, `bots 1`, tdm; Esc → settings → input: `melee_deploy_toggle` on; loadout melee Buckler, weapon 1 disc launcher; then melee Speed Lance; then Sword).
- Buckler: tap E. Correct: the buckler rises and stays up with E released. Tap E again: it lowers.
- Raise it and fire. If PLAN-buckler-shot-drop has landed, it drops on the shot; then tap E (after about a second): it rises with one tap.
- Raise it and jet until the energy is empty: it drops; one tap later (with energy back) raises it.
- Speed lance: tap E: held out; tap again: put away. A lance hit retracts it; the next tap raises it.
- Sword: each tap swings, as with the option off.
- Option off: E holds as before.
- Wrong: a tap that lowers then instantly raises again (a flicker); needing two taps after the sim dropped it; the sword stops swinging.
- Over-corrected: fire with the melee slot drawn (slot key, then click) starts toggling too.

## Sequencing

1. `keymap.hpp`/`.cpp` and `src/unbound/input/BUILD.bazel` (dep `//unbound/game:speed_lance`): the two fields, the latch, the rule, the Doxygen. Builds; nothing sets the fields yet, so behaviour is unchanged.
2. `ego_context.hpp`/`.cpp`: fill `melee_deployed`.
3. `game_config.hpp`, `game_config_fields.cpp`, `configs/default.input.cfg`, `main.cpp` `apply_bindings`: the setting end to end. `tools/run_tests.sh` and `python3 scripts/unused_deps.py --check` green.

Disjoint from PLAN-buckler-shot-drop and PLAN-buckler-block-event: can run in parallel with either.

## Out of scope / follow-ups

- If players want fire on the drawn melee slot to toggle as well, that is a new backlog item. It needs the latch to clear on a slot switch.
- `low-26-08-03-03-all-keys-configurable` and `low-26-09-02-05-keymap-untested-contracts` are untouched.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
