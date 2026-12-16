# PLAN-fov-range-order: min <= default <= max always holds in the editors, and cm/360 says where it holds

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-12-16.md ("fov scaling: the promise is broken, the cm on 360 seem to scale with the default fov => that is partly correct, since in that fov, with fov-scaling enabled, you 360 depends on the fov, but it seemed bugged. double check the math. Also make sure the gui does not let you set the min/max/default values in an invalid manner (default > max etc.). Is there a way to have a slider with 3 bars? Else a good error message would already help a lot")
Concept sources: none (input settings).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The FOV trio cannot be put out of order from the in-game menu, a hand-saved file in the browser page gets a clear warning, and the settings text says exactly where cm/360 holds. The math itself is correct (measured below), so no turn-rate code changes.

## Scope

- In: a pure "push neighbours" rule applied when the in-game menu edits `fov_min_deg`, `fov_deg` or `fov_max_deg` (decided with the developer instead of a 3-handle slider); a save warning from the browser config page when the three are out of order; the help text of cm/360 in the browser page and the `mouse_cm_per_360` comment.
- Out: a custom 3-handle widget; any change to `mouseRadiansPerPixel`, `fovSensitivityScale` or `normalizeFovRange`; the first-person wheel stepping the FOV (a behaviour, kept).

## Current state

- Probe `probes/funnel-camera-fov-1/` (BASE `e553d1e7d`; sanity: 22 cm at 800 dpi = 6929.13 counts per turn through `mouseRadiansPerPixel`) measured the turn per mouse count through `stepShell` against the cm/360 formula: 1.00000 at rest 90 in first and third person, after a `fov_deg` change to 100 and to 70, with `fov_min_deg` 80 above the rest 70, after a wheel step back, and with scaling off; a first-person wheel step in (85 deg) gives 0.91633 = tan(42.5)/tan(45). So cm/360 holds exactly at the rest FOV (`fov_deg`) whatever its value, as `GameConfig::mouse_fov_scaling`'s comment promises. The first-person mouse wheel steps the FOV by `fov_step_deg` (`shell/controls.cpp`), which changes the turn rate until stepped back: the likeliest source of "it seemed bugged".
- `render/fov.hpp` `normalizeFovRange`: lo = min of the three, hi = max of the three, rest = `fov_deg`; so an out-of-order trio is never invalid at run time, but e.g. min 100, rest 90, max 110 makes the hold-zoom-in do nothing (lo = rest = 90).
- Editors: the in-game menu (`app/config_menu.cpp` `drawFieldRow` -> `drawIntField`, a `DragInt` clamped to the descriptor range 10..170) edits each key alone. The browser page (`serve/config_page/config_page.html`) posts a whole domain file; `serve/config_server.cpp` POST `/configs/<domain>/<name>` parses it with `parseGameConfigDomain` and answers `saved <path>` plus one line per warning, which the page shows in its status line. The pattern for a cross-field warning exists: `flagHoldScoreWarning` (`config/game_config.hpp`).
- Help text: `config_page.html` input page: "Lower cm/360 = more sensitive." `GameConfig::mouse_cm_per_360` comment: "the centimetres of physical movement for a 360 deg turn".

## Design

Modules: `//src/unbound/config` (new header-only leaf `:fov_order`, one comment in `game_config.hpp`), `//src/unbound/app:config_menu`, `//src/unbound/serve` (`config_server.cpp`, `config_page.html`). `config_menu` and `serve` gain a dep on `//src/unbound/config:fov_order` (same direction as their existing `//src/unbound/config` deps).

- `config/fov_order.hpp`:
  - `enum class FovField : std::uint8_t { k_min, k_rest, k_max };`
  - `pushFovNeighbours(int* min, int* rest, int* max, FovField edited)`: the edited value stays; edited min: `rest = max(rest, min)`, then `max = max(max, rest)`; edited max: `rest = min(rest, max)`, then `min = min(min, rest)`; edited rest: `min = min(min, rest)`, `max = max(max, rest)`.
  - `fovOrderWarning(int min, int rest, int max) -> std::optional<std::string>`: nullopt when `min <= rest <= max`, else `"fov_min_deg <= fov_deg <= fov_max_deg does not hold (<min>, <rest>, <max>): zoom runs from <lo> to <hi>"` with lo = min of the three, hi = max of the three (normalizeFovRange's rule, restated; config may not include render).
- `config_menu.cpp` `drawFieldRow`: when `drawIntField` reports a change and `field.key` is one of the three, call `pushFovNeighbours(&config->fov_min_deg, &config->fov_deg, &config->fov_max_deg, <the edited one>)`.
- `config_server.cpp` POST of a `k_game` domain file: after the parse warnings, append `fovOrderWarning(result.config.fov_min_deg, result.config.fov_deg, result.config.fov_max_deg)` when set. The file is saved regardless (as for every warning).
- `config_page.html` input page sentence becomes: "Lower cm/360 = more sensitive. With mouse_fov_scaling on, cm/360 is exact at fov_deg: zoomed in (the zoom keys, or the mouse wheel in first person) turns slower, zoomed out faster."
- `game_config.hpp` `mouse_cm_per_360` comment gains: "With mouse_fov_scaling on this holds at the rest FOV fov_deg; a zoomed FOV scales it (see below)."

### Public API sketch

```cpp
// config/fov_order.hpp
/// \brief Which of the three FOV settings an editor changed.
enum class FovField : std::uint8_t { k_min, k_rest, k_max };

/// \brief Restores fov_min_deg <= fov_deg <= fov_max_deg after `edited` changed, by moving the
///   other two to it and never the edited one.
/// \detail Edited min: rest rises to min if below it, then max rises to rest if below it.
///   Edited max: rest falls to max if above it, then min falls to rest if above it. Edited rest:
///   min falls to rest if above it, max rises to rest if below it. A trio already in order is
///   unchanged; afterwards `*min <= *rest <= *max` always holds and the edited value is the one
///   passed in. Pure apart from the three outputs.
/// \pre min, rest, max non-null.
void pushFovNeighbours(int* min, int* rest, int* max, FovField edited);

/// \brief The warning a config earns when its FOV trio is out of order: nullopt when
///   min <= rest <= max; else "fov_min_deg <= fov_deg <= fov_max_deg does not hold (<min>,
///   <rest>, <max>): zoom runs from <lo> to <hi>", lo and hi the smallest and largest of the
///   three (how the game orders them at run time). Pure.
[[nodiscard]] std::optional<std::string> fovOrderWarning(int min, int rest, int max);
```

`config_server.hpp` route comment for POST `/configs/<domain>/<name>`: "... plus one line per parse warning (a game save also warns when the FOV trio is out of order, fovOrderWarning; a hud save ...)".

### Blast radius

- New `//src/unbound/config:fov_order`: 0 dependents before this plan.
- `//src/unbound/config:config` (`game_config.hpp`): 140; one comment, its own last step.
- `//src/unbound/app:config_menu`: 15. `serve` config server target: leaf of the app.
- Changed files: fov_order.hpp (new), config/BUILD.bazel, config_menu.cpp, app/BUILD.bazel, config_server.cpp, config_server.hpp (comment), serve/BUILD.bazel, config_page.html, game_config.hpp. Three modules, about 35 coder turns.

### Derived data

The embedded config page (`serve/config_page/embed_html.py` regenerates at build). No wire, kernel or map data.

## Acceptance criteria

- `pushFovNeighbours` keeps the order for every edited field and every start trio within 10..170, and never changes the edited value.
- In the in-game menu, dragging `fov_min_deg` above `fov_deg` drags `fov_deg` (and, past it, `fov_max_deg`) along; the saved file is in order.
- Saving a game file with min 100, rest 90, max 110 from the browser page answers "saved ..." plus the line `fov_min_deg <= fov_deg <= fov_max_deg does not hold (100, 90, 110): zoom runs from 90 to 110`.
- The input page's help sentence states that cm/360 is exact at fov_deg with scaling on.
- No code under `shell/` or `render/` changes.

## Test contract

- `pushFovNeighbours`: per edited field: in order (unchanged); crossing one neighbour; crossing both (min edited above max); equal values; the bounds 10 and 170.
- `fovOrderWarning`: in order (nullopt), equal values (nullopt), each of the three single inversions, fully reversed; the text format with lo/hi.
- `ConfigServer` POST (the existing HTTP test client): a game file out of order -> 200 with the warning line; in order -> no such line; a non-game domain never carries it.
- Do not test: ImGui widget behaviour.

## Playtest steps

- P-CFG-61 FOV trio in the menu (`./play`, Escape > game). Drag `fov_min_deg` up past `fov_deg`: `fov_deg` moves up with it and then `fov_max_deg`; drag `fov_max_deg` down below both: both move down with it. Correct: the three never show min > default or default > max. Wrong: a value jumps elsewhere than the dragged one's position, or the dragged value itself snaps back.

Supersedes: none.

## Sequencing

1. `config/fov_order.hpp` + BUILD target. Build `//src/unbound/config/...`.
2. `app/config_menu.cpp` + BUILD dep. Build `//src/unbound/app/...`.
3. `serve/config_server.{hpp,cpp}`, `config_page.html` + BUILD dep. Build `//src/unbound/serve/...`.
4. `config/game_config.hpp` comment. Build `//...`.

Not in parallel with `PLAN-frame-pacing-vsync` (both edit `config_menu.cpp` `drawFieldRow`).

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch Doxygen complete.
- [x] No new numbers.
- [x] Current state cited from code and probe `funnel-camera-fov-1` (BASE `e553d1e7d`, sanity held).
- [x] The "math holds" premise carries the probe result.
- [x] Playtest only the drag feel.
- [x] P-CFG-61 free.
- [x] No new edge outside existing directions.
- [x] Blast radius; the 140-dependent comment is the last step alone.
- [x] Simulation untouched.
- [x] Criteria cover the scope; open questions empty.
