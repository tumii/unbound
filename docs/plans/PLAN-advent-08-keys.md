# PLAN-advent-08-keys: the weapons HUD's arm-row key cap lights while the arm key is pressed

Status: ready
Pair: low
Backlog source: docs/backlog/advent-learning-arm-slot.md ("keys visible on screen, if we can draw a frame around the key for getting user attention"); runway `docs/plans/PLAN-RUNWAY-advent-learn.md`, piece L-08-keys
Concept sources: `guidance/unbound - gunplay.csv` row "the arm slot": "your armor is equipped with a multi-function arm, usually used to toss grenades"; `guidance/unbound - hud.csv` has no row on key caps (presentation only)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The `weapons` HUD element draws a key cap beside every row. The arm row's cap shows the throw key (F by default), but it never lights, so video 08 cannot show the viewer when the arm key goes down. After this plan the arm row's cap lights while the arm key is pressed, in play, in the scene viewer and in a replay capture of a scripted scene. The developer chose this over a new cap in the `keymap` element, which would only duplicate the F cap.

## Scope

- In:
  - `HudKeyLevels` gains `arm`.
  - Live play sets it from the throw key or the arm-slot select key.
  - Scripted input and replays set it from `throw_held`, or from a `select_slot` naming the arm slot.
  - The `weapons` element's arm-row cap draws lit while it is set, on both arm-row draw paths.
- Out:
  - lighting the slot rows or the melee row from their keys (follow-up);
  - a new cap in the `keymap` element (developer: no);
  - holding `select_slot` or `throw_held` over the replay edge window. The scene scripts hold the key for as long as it should show; see "Design";
  - deriving the throw level from authored action lists (a client's own recording). These carry no `throw_held`, so the cap stays unlit in their replays;
  - the attention frame around the cap (`lesson.py`, `PLAN-advent-08-compose.md`).

## Current state

- `src/unbound/render/hud.cpp` `drawWeaponKeyCap` (about line 756):
  - draws one row's cap as a rounded rectangle, fill `IM_COL32(40, 40, 40, 200)`, border `IM_COL32(200, 200, 200, 255)`, label at 12 px in the caller's `text_color`;
  - it has no lit state.
- `drawWeaponsElement` draws the arm row in `draw_arm_row` along two paths:
  - an arm `k_weapon` whose weapon is not the railgun goes through the shared `draw_row` lambda, with `hud_state.weapon_keys.arm` as its `key_label` (about line 970);
  - every other arm item (grenade, protector, marker, grapple, railgun, flag) calls `drawWeaponKeyCap` directly with `IM_COL32(165, 165, 165, 255)` and `hud_state.weapon_keys.arm` (about line 978).
- `src/unbound/render/view_state.hpp` `HudKeyLevels`: twelve bools, one per `keymap` cap (up, jump, down, ski, jet, move_*, fire, reload, mark). `HudState::keys` holds this frame's levels. `HudWeaponKeyLabels::arm` is the arm row's label: `bind_throw`, falling back to `bind_weapon_slot_arm` (`app::hudWeaponKeyLabels`).
- `src/unbound/shell/hud_state.hpp`:
  - `hudKeyLevelsFromActionLevels` ignores `k_throw` and `k_weapon_slot_arm`;
  - `hudKeyLevelsFromInput` ignores the throw and switch intents;
  - `followedReplayKeys` returns `hudKeyLevelsFromInput(entry.input)` (plus `fire_pressed`) for the followed agent.
- `src/unbound/input/keymap.hpp` (about line 198): with a weapon arm, the throw key does not set `throw_held` (`throw_held = levels[k_throw] && !arm_is_weapon`). Its rising edge selects the arm slot (`select_slot`) instead.
- Replays: a scripted agent's input is a deciding entry (`GameServer::setInput`: `AgentInput{controls, intents}`). `putIntents` (`src/unbound/sync/serialization.cpp`) writes `throw_held` and `select_slot`. `ReplayReader::inputsAt` copies a deciding entry's intents whole; it holds only jump, dash, fire and reload over `edge_hold` (`src/unbound/replay/reader.cpp`). So a scripted `throw_hold` is in the replay as a level, and a `switch:5` lasts one tick.
- The scene grammar (`tools/scene_viewer/scene_script.cpp`):
  - `throw_hold:<ms>@<ms>` sets `intents.throw_held` over the interval;
  - `throw@<ms>` sets it for one tick;
  - `switch:5@<ms>` sets `select_slot = 5` (`InventorySlot::k_arm`, `unbound/game/loadout.hpp`) for one tick.
  - The scene viewer lights its HUD through `hudKeyLevelsFromInput` (`tools/scene_viewer/scene_viewer.cpp` about line 894).
- `render/keycaps.hpp` `k_keycap_glow_fill` (0.92, 0.92, 0.92, 1) is documented as "the opaque near-white a lit key cap fills with where a caller wants the shared glow look". The lit label colour in `keycaps.cpp` is `IM_COL32(10, 10, 10, 255)` (`k_lit_text`).

## Design

- `HudKeyLevels::arm`: one new bool, last in the struct. No `keymap` cap reads it: `keymapCaps` lights caps by name and has no arm cap.
- Sources:
  - live: `arm = levels[k_throw] || levels[k_weapon_slot_arm]`. The key that the row's label names lights it whatever the arm holds; with a weapon arm the throw key is a select key and still lights;
  - input (scene viewer, replay): `arm = intents.throw_held || intents.select_slot == k_arm`.
- **Scene rule for video 08** (for the scene plans, not code): the replay holds neither `throw_held` nor `select_slot`.
  - A grenade tap is scripted as `throw_hold:150`, not `throw`. A real tap lasts about that long, and the launch still waits for spin-up (`physics/arm_step.hpp`).
  - A weapon-arm select is scripted as `switch:5@T` plus `throw_hold:150@T`. With a weapon arm the sim ignores `throw_held` (`armUsesThrowKey` false), so the extra hold only lights the cap.
- Drawing: `drawWeaponKeyCap` gains `bool lit`. Lit: fill `render::k_keycap_glow_fill` and the label in `IM_COL32(10, 10, 10, 255)`; the border is unchanged. Unlit draws exactly as today.
  - `draw_row` gains a `key_lit` argument, passed to `drawWeaponKeyCap`. The arm row passes `hud_state.keys.arm` on both paths; every other row passes `false`.
- Modules: `render` (view_state.hpp, hud.hpp doc, hud.cpp) and `shell` (hud_state.hpp/.cpp). No new dependency edge; no sim, wire or replay change.

### Public API sketch

```cpp
// src/unbound/render/view_state.hpp, struct HudKeyLevels, after `mark`:
    /// The arm key: the throw key, or the key that selects the arm slot. No `keymap` cap reads it;
    /// the `weapons` element lights its arm row's key cap from it (render/hud.hpp).
    bool arm = false;

// src/unbound/shell/hud_state.hpp
/// \brief This frame's `HudKeyLevels` off the sampled `ActionLevels` ...
/// \detail Lit by effect: (existing list unchanged) ...; `arm` = `k_throw || k_weapon_slot_arm`.
///   Every other action (`k_attach`, melee, the numbered weapon slots, view, FOV and trajectory
///   keys) is ignored. Pure.
[[nodiscard]] HudKeyLevels hudKeyLevelsFromActionLevels(ActionLevels const& levels);

/// \brief `HudKeyLevels` off a `PlayerInputState` ...
/// \detail By effect, as far as the input shows it: (existing list unchanged) ...; `arm =
///   intents.throw_held || intents.select_slot == InventorySlot::k_arm`. `attach_held`,
///   `dash_pressed`, a `select_slot` naming any other slot and the view angles are ignored. A
///   default-constructed input yields all-false levels. Pure.
[[nodiscard]] HudKeyLevels hudKeyLevelsFromInput(PlayerInputState const& input);

/// followedReplayKeys: contract text unchanged; it carries `arm` through hudKeyLevelsFromInput.
```

`src/unbound/render/hud.hpp` `drawHudLayout` doc gets this sentence after "`weapons` reads `hud_state.weapon_keys` for each row's `keys=1` key label": "and draws the arm row's key cap lit (fill `k_keycap_glow_fill`, label near-black) while `hud_state.keys.arm`; every other row's cap is drawn unlit".

### Blast radius

| header | target | rdeps |
|---|---|---|
| `src/unbound/render/view_state.hpp` | `//src/unbound/render:api` | 278 |
| `src/unbound/render/hud.hpp` (doc only) | `//src/unbound/render:hud` | 19 |
| `src/unbound/shell/hud_state.hpp` | `//src/unbound/shell:hud_state` | 28 |

`view_state.hpp` is included by most of the tree. Its edit is one additive field and is step 1 on its own. Expected size: 5 files, 2 modules, about 30 coder turns.

### Derived data

None: no sim, wire, snapshot, kernel, map or layout change. HUD config files are unchanged; the `weapons` element already draws its caps with `keys` on by default (`HudElement::keys = true`, `render/hud_layout.hpp`).

## Acceptance criteria

- `HudKeyLevels` has `bool arm = false` documented as above, and no `keymapCaps` cell reads it (the `keymapCaps` doc is unchanged).
- `hudKeyLevelsFromActionLevels` sets `arm` exactly when `k_throw` or `k_weapon_slot_arm` is held, and its doc says so.
- `hudKeyLevelsFromInput` sets `arm` exactly when `throw_held` is true or `select_slot` names `InventorySlot::k_arm`.
- In `hud.cpp`, both arm-row paths pass `hud_state.keys.arm` as the cap's lit state; no other row passes anything but `false`.
- Art batch (scene viewer, below):
  - at 1280x720 and 1920x1080, for a light, a medium and a heavy, and for a grenade arm and a non-railgun weapon arm, the arm row's cap is near-white with a dark "F" at 300 ms, and dark grey with a light "F" at 1500 ms;
  - no other row's cap changes between the two shots.
- `tools/run_tests.sh` passes.

## Test contract

- `hudKeyLevelsFromActionLevels`:
  - `k_throw` alone gives `arm` true and every other field false;
  - `k_weapon_slot_arm` alone gives `arm` true;
  - all actions held except `k_throw` and `k_weapon_slot_arm` give `arm` false;
  - the default levels give all fields false.
- `hudKeyLevelsFromInput`:
  - `throw_held` alone gives `arm` true and every other field false;
  - `select_slot` = `k_arm` alone gives `arm` true;
  - `select_slot` naming each other slot (`k_melee`, `k_weapon_1` … `k_weapon_4`) gives `arm` false;
  - an empty `select_slot` with `throw_held` false gives `arm` false;
  - `throw_held` together with `fire_held` gives both `arm` and `fire`.
- `followedReplayKeys` (smoke, through `scene_replay` and `ReplayReader` as the app reads a replay): a replay of `scene_replay --mode roam --viewer 0 --do throw_hold:600@200`, ego medium, default loadout (grenade arm). For the ego, `arm` is true at 500 ms and false at 1000 ms. A run without `--do` gives `arm` false at 500 ms.
- Not tested: the cap's colours and geometry (art batch), and other rows' caps.

Art batch (the art critic judges it after the reviewer), for each `S` in light, medium and heavy and each size in `1280x720` and `1920x1080`:
- `bazel run //tools/scene_viewer -- --out $TMPDIR/armkey-S-grenade --suit S --camera first --hud default --size SIZE --do throw_hold:1000@0 --at 300,1500`;
- `bazel run //tools/scene_viewer -- --out $TMPDIR/armkey-S-weapon --suit S --arm-item weapon --weapons sword,pistol,none,none,none,grenade_launcher_s --camera first --hud default --size SIZE --do throw_hold:1000@0 --at 300,1500`.

## Playtest steps

None. The test contract covers the levels, and the art batch shows the drawn caps. Nothing supersedes an existing step.

## Sequencing

1. `view_state.hpp`: add `HudKeyLevels::arm` (the whole tree rebuilds; nothing reads it yet). Builds alone.
2. `hud_state.hpp`/`.cpp`: set `arm` in `hudKeyLevelsFromActionLevels` and `hudKeyLevelsFromInput`, with the doc text above.
3. `hud.cpp`/`hud.hpp`: `drawWeaponKeyCap(..., bool lit)`, `draw_row`'s `key_lit`, the arm row passing `hud_state.keys.arm` on both paths, and the doc sentence.

Disjoint from `PLAN-advent-08-compose.md` (Python only); the two can run in parallel.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here (no geometry); derived data listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
