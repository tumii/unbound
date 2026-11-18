# PLAN-local-lights-key: graphics setting `local_lights` and the frame-time measurement

Status: ready
Pair: low
Backlog source: none (developer request in the planning session; piece VF-32 of docs/plans/PLAN-RUNWAY-visual-fidelity.md)
Concept sources: none (graphics setting; no guidance row)
Requires: `PLAN-local-lights-world` merged (`FrameScene::local_lights`, `UNBOUND_TEST_LIGHTS`).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The player sets how many local lights the 3D view draws per frame, from 0 (off) to 128, in the normal graphics settings, and the change applies at once.
With it the developer measures what 16, 32, 64 and 128 lights cost on the integrated GPU and fixes the default from the result (bound: 0.5 ms added frame time at 1920x1080).

## Scope

- In:
  - Graphics config key `local_lights`, integer 0 to 128, default 32, shown without the "advanced options" tick, applied live.
  - The value reaches `FrameScene::local_lights` every frame.
  - The first-start detail level `low` sets it to 0; `medium` and `high` set the default.
  - The measurement as a playtest step.
- Out (non-goals and follow-ups):
  - A scene viewer flag `--local-lights N` (`tools/scene_viewer/scene_script.hpp/.cpp`, `scene_viewer.cpp`, its BUILD and one line in `scripts/dependency_rules.txt`, after the `--glow-percent` precedent): follow-up, written only if pictures at another limit than the default are needed. It would make this plan span five modules.
  - Changing the default after the measurement: the developer's word, then a four-literal change (see "Derived data").
  - `configs/tumi.*.cfg`: the developer's own files; a missing key reads as the default.
  - Any change in `render`.

## Current state

Read at `c0b00d9`. `glow_percent` is the precedent at every site; this plan adds one line beside each of its lines, except the advanced list.

- `src/unbound/config/game_config.hpp`: `int glow_percent = 100;` with its comment, in `GameConfig`.
- `src/unbound/config/game_config_fields.cpp`: descriptor `{"glow_percent", ConfigSection::k_graphics, IntField{&GameConfig::glow_percent, 0, 200}}`; `k_advanced_keys` (54 entries, `glow_percent` among them) marks the fields both editors hide behind "advanced options"; `game_config_fields.hpp` repeats that list in `FieldDescriptor::advanced`'s comment.
- `configs/default.graphics.cfg`: `glow_percent = 100`.
- `src/unbound/app/config_menu.cpp` `fieldAppliesLive`: the graphics case lists the live keys by name; `config_menu.hpp` repeats the list in the function's `\detail`. An `IntField` draws as `ImGui::DragInt` with `ImGuiSliderFlags_AlwaysClamp` (`drawIntField`): drag, or click to type a value; this is the "slider/field" the developer asked for, no widget work is needed.
- `src/unbound/shell/frame_assembly.hpp`: `SceneOverlays::glow_percent` (default 0); in `frame_assembly.cpp` `assembleFrame` sets `overlays.glow_percent = config.glow_percent` and `buildAssembledScene` sets `scene.glow_percent = overlays.glow_percent`.
- `src/unbound/serve/first_start.cpp` `applyDisplaySetup`: `k_low` sets `glow_percent` 0, `k_medium` and `k_high` set `GameConfig{}.glow_percent`; `first_start.hpp` documents the three levels.
- The browser config UI and the config files are generated from the descriptor table; no site of their own.
- After `PLAN-local-lights-world`: `FrameScene::local_lights` (default 32, clamped to [0, 128] by the renderer, 0 draws none) and `render::k_local_lights_default`, `render::k_max_local_lights` in `render/local_light.hpp`; `UNBOUND_TEST_LIGHTS=N` adds a grid of N test lights around the player.

## Design

No sim, wire, map-format or render change. No new dependency edge: `config` stays free of `render`, so the bounds and the default are literals in `config` as `glow_percent`'s are.

Edits, in file order:

- `config/game_config.hpp`, after `glow_percent`:

```cpp
    // The most local lights (explosions, rounds and thruster flames lighting terrain and
    // structures) the 3D view draws per frame, 0 to 128; graphics section; applies live.
    // Out-of-range or non-integer values keep the default and warn. 0 is fully off: terrain and
    // structures draw exactly as they do without local lights.
    int local_lights = 32;
```

- `config/game_config_fields.cpp`, after the `glow_percent` descriptor: `{"local_lights", ConfigSection::k_graphics, IntField{&GameConfig::local_lights, 0, 128}},`. Not added to `k_advanced_keys`; `game_config_fields.hpp` is not touched.
- `configs/default.graphics.cfg`: `local_lights = 32` after `glow_percent = 100`.
- `app/config_menu.cpp` `fieldAppliesLive`: `field.key == "local_lights"` joins the graphics case; `config_menu.hpp`: `local_lights` after `glow_percent` in the `\detail` list.
- `shell/frame_assembly.hpp`: `int local_lights = 0;` after `SceneOverlays::glow_percent`; `frame_assembly.cpp`: `overlays.local_lights = config.local_lights;` and `scene.local_lights = overlays.local_lights;` beside the two `glow_percent` lines.
- `serve/first_start.cpp` `applyDisplaySetup`: `k_low` `config.local_lights = 0;`, `k_medium` and `k_high` `config.local_lights = schema.local_lights;`; `first_start.hpp`: the three level lines name it (`k_low: glow_percent 0, local_lights 0, ...`; the others `local_lights = GameConfig{}.local_lights`).

### Public API sketch

No new function. Changed contracts:

```cpp
// GameConfig (config/game_config.hpp): the member and comment above.

/// fieldAppliesLive (app/config_menu.hpp), \detail: "... in graphics for window_mode, suit_model,
///   body_motion, death_debris, glow_percent, local_lights, self_view, vsync, max_render_fps and
///   screenshot_dir; ..."

/// SceneOverlays (shell/frame_assembly.hpp):
    int local_lights = 0;   // assembleFrame sets it to the config's `local_lights`;
                            // buildAssembledScene copies it into FrameScene::local_lights

/// applyDisplaySetup (serve/first_start.hpp), \detail, per level:
///   - k_low: glow_percent 0, local_lights 0, suit_model "capsule", death_debris false;
///   - k_medium: glow_percent = GameConfig{}.glow_percent, local_lights =
///     GameConfig{}.local_lights, suit_model "body", death_debris true;
///   - k_high: glow_percent = GameConfig{}.glow_percent, local_lights =
///     GameConfig{}.local_lights, suit_model "mesh", death_debris true.
```

The descriptor's contract, for the tester: key `local_lights`, section graphics, an integer field with minimum 0 and maximum 128, `advanced` false, `hidden` false; parsing follows every `IntField` (a value outside the range or not an integer keeps the default and adds a warning).

### Blast radius

| Target | Dependents | Change |
|---|---|---|
| `//src/unbound/config:config` | 96 | one `GameConfig` member, one descriptor; step 1, alone |
| `//src/unbound/serve:first_start` | 13 | three lines and the doc |
| `//src/unbound/app:config_menu` | 12 | one condition and the doc |
| `//src/unbound/shell:frame_assembly` | 11 | one member, two lines |

Size: 8 source files and one cfg; about 25 coder turns.
Modules: config, app, shell, serve. That is over the three-module limit; it is kept as one plan because every edit is one line beside its `glow_percent` twin and a key that exists in `config` but reaches no frame would be a dead setting. The viewer flag is cut to stay at four.

### Derived data

- The default 32 now stands in four places: `render::k_local_lights_default`, `FrameScene::local_lights`'s initialiser, `GameConfig::local_lights`'s initialiser, `configs/default.graphics.cfg`. A change of the default after the measurement edits all four.
- The config schema JSON and written config files gain the key (generated from the descriptors).
- STATUS.md's config section: the orchestrator adds the key. KEYS.md: none (not a binding).
- No hold table, layout, baked map, kernel hash, snapshot version or replay format is touched.

## Acceptance criteria

- `GameConfig{}.local_lights == 32`, and `render::k_local_lights_default` is 32.
- The descriptor table holds `local_lights` in the graphics section as an `IntField` with bounds 0 and 128, directly after `glow_percent`; `k_advanced_keys` still has 54 entries and no `local_lights`.
- `fieldAppliesLive` is true for `local_lights`; its `\detail` names the key.
- `frame_assembly.cpp` copies `config.local_lights` into `SceneOverlays::local_lights` and that into `FrameScene::local_lights`, beside the `glow_percent` copies.
- `applyDisplaySetup` gives `local_lights` 0 for `k_low` and `GameConfig{}.local_lights` for `k_medium` and `k_high`, at every width, height, window mode and UI scale its precondition allows; its `\detail` says so.
- `configs/default.graphics.cfg` holds `local_lights = 32`.
- No file under `src/unbound/render`, `tools` or `scripts` changes.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

From the public headers of `config`, `app/config_menu.hpp`, `shell/frame_assembly.hpp`, `serve/first_start.hpp` and `render/renderer_api.hpp`, following the existing `glow_percent` cases in each test file.

- Config parse (`parseGameConfig`, graphics domain): `local_lights = 0`, `= 128`, one value between (taken); `= -1`, `= 129`, `= 1.5`, `= abc`, empty (default kept, a warning added); serialise and parse round trip keeps a non-default value; the key is accepted in the graphics domain file.
- Descriptor: present, section graphics, not advanced, not hidden; the schema JSON object for the key carries no `"advanced"` entry and carries the minimum and maximum; the set of advanced keys is unchanged.
- `fieldAppliesLive`: true for the `local_lights` descriptor.
- Frame assembly: `assembleFrame` with a config whose `local_lights` is not the default yields that value in `FrameAssembly::overlays.local_lights`; `buildAssembledScene` carries an overlay value (0, one between, 128) unchanged into `FrameScene::local_lights`.
- `applyDisplaySetup`: for each detail level, starting from a config whose `local_lights` is neither 0 nor the default: `k_low` gives 0, `k_medium` and `k_high` give `GameConfig{}.local_lights`; no other field's documented outcome changes.
- Default relation, in a test target that already depends on both `config` and `render:api`: `GameConfig{}.local_lights == FrameScene{}.local_lights`.
- Smoke: a graphics config text with `local_lights = 7`, parsed, taken through `assembleFrame` and `buildAssembledScene`, yields a `FrameScene` with `local_lights == 7`.
- Not to test: the literal 32 outside the default relation, the menu's widget drawing, the order of keys in a written file beyond what existing tests already pin.

## Playtest steps

**P-CFG-43 Local lights setting.**
`./play`, Esc, graphics settings without "advanced options": `local_lights` is listed after the detail keys, drags from 0 to 128 and takes a typed value. Fire a mortar at the ground: with 32 the ground lights, with 0 it does not, changed without leaving the match. Wrong: the key only shows with "advanced options"; the change needs a restart.

**P-PERF-13 Local lights, measured.**
The iGPU machine, then the target machine. `vsync` off, `max_render_fps` 360, `suit_model = mesh`, no bots. Start with `UNBOUND_TEST_LIGHTS=128 ./play`, local play on `rolling_hills`, first person, standing on open ground, looking about 30 degrees down so the ground fills most of the screen. F3 Profile window.
- For `local_lights` 0, 16, 32, 64 and 128 (set in the menu, live), at 1920x1080 and at 1280x720: note the `main` frame time, `render.passes` and `render.local_lights`, each after the figure has settled for a few seconds.
- The added frame time of a count is its `main` frame time minus that of 0 at the same size.
- Rule: the default becomes the largest of the five counts whose added frame time at 1920x1080 on the iGPU machine is under 0.5 ms. If even 16 is over, report it: the default goes to 0 on that class of machine and the per-fragment loop needs a cheaper form (a follow-up plan) before entities are lit.
- Correct: the cost grows about linearly with the count and `render.local_lights` stays far below 0.1 ms at every count. Wrong: the frame time does not move at all between 0 and 128 while the coloured pools are visible (the run is capped or CPU-bound: check `vsync` and the cap), or `render.local_lights` itself is a visible share.
- Report the table of both machines and both sizes.

## Sequencing

Starts after `PLAN-local-lights-world` is merged. Each step builds on its own and leaves `tools/run_tests.sh` green. No file is shared with `PLAN-local-lights-thrusters`; the two can run in parallel.

1. `config/game_config.hpp` and `config/game_config_fields.cpp`: the member and the descriptor; `configs/default.graphics.cfg`. One commit (96 dependents rebuild once).
2. `shell/frame_assembly.hpp/.cpp`: the overlay member and the two copies.
3. `app/config_menu.cpp/.hpp`: live.
4. `serve/first_start.cpp/.hpp`: the detail levels.

## Open questions

None.

## Ready checklist (planner)

- [x] Every changed contract is in the API sketch; no new function.
- [x] Every number has a source (0 to 128 and 32: developer; 128 is the world plan's block size).
- [x] Every "Current state" claim is cited from code read for this plan; the DragInt behaviour from `app/config_menu.cpp` `drawIntField`.
- [x] No geometric, manoeuvre or search premise; no probe.
- [x] Playtest IDs P-CFG-43 and P-PERF-13 are free. No scene script. No "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; the `config` header edit is a step of its own; four modules, stated and argued.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established by the planner: whether an existing test pins the full key list or the text of `default.graphics.cfg` in a way the new key breaks (the tester adapts it); the order the menu shows graphics keys in (assumed descriptor order); every number of P-PERF-13 (it is the measurement).
