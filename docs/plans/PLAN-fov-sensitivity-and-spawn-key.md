# PLAN-fov-sensitivity-and-spawn-key: mouse look scales with the FOV; the SPAWN NOW key goes

Status: ready
High pair: no
Backlog source: the developer's request of 2026-10-01 in the planning conversation: "fov-based mouse sensitivity scaling (enableable, enabled by default)"; "remove "spawn now" key, it is any key in the mean time".
Concept sources: none changed.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

- Zooming in (hold-zoom, step keys, the first-person wheel) makes the mouse turn the view proportionally slower, so the crosshair travels over the same part of the screen per hand movement at any FOV. Tribes-style long-range discing and mortar lobs need precise aim when zoomed. On by default, off by one input setting.
- `bind_spawn_now` is removed: since the 2026-09-30 playtest fixups any key releases a held re-spawn, so the binding only confuses (the button still reads "[Return]", ISSUES "Playtest 2026-09-30").

## Scope

- In:
  - `app/mouse_sensitivity.hpp` `fovSensitivityScale`; config `mouse_fov_scaling` (input domain, default on); the three mouse-look sites in `app/main.cpp` (play mouselook, F5 fly, spectator camera) multiply by it.
  - `bind_spawn_now` removed from `GameConfig`, the descriptor table, `configs/default.input.cfg`, `KillCamBindings`, `main.cpp`; the spawn button's key hint from a pure helper.
- Out:
  - No "zoom sensitivity ratio" knob beyond on/off.
  - No change to the 2D view (it has no mouse look).
  - No change to what releases a held body except that the spawn-now binding is gone. On the spawn screen, Enter keeps releasing it, as it does today with the default binding.

## Current state

- `src/unbound/app/mouse_sensitivity.hpp`: `mouseRadiansPerPixel(dpi, cm_per_360)`.
- `src/unbound/app/main.cpp`:
  - mouselook l. ~3094;
  - fly camera l. ~3121;
  - spectator camera l. ~4078;
  - all three use `mouseRadiansPerPixel(config.mouse_dpi, config.mouse_cm_per_360)`;
  - the FOV target `fov_target_deg` comes from `render::applyFovCommands` at l. ~3183, **after** the mouselook block; `fov_range` = `normalizeFovRange(config.fov_min_deg, config.fov_deg, config.fov_max_deg)`;
  - the renderer glides to the target over `fov_transition_ms`.
- `src/unbound/render/fov.hpp`: horizontal degrees throughout; `FovRange::rest_deg`.
- `src/unbound/config/game_config.hpp` l. ~251: `mouse_dpi`, `mouse_cm_per_360` (input domain); `bind_spawn_now{"Return", ""}` l. ~418; descriptor `bind_spawn_now` in `game_config_fields.cpp`.
- `src/unbound/app/killcam.hpp`:
  - `KillCamBindings::spawn_now`;
  - `classifyKillCamInput` rule "a key down in `spawn_now` -> k_spawn_now when `spawn_ready`; otherwise k_skip_and_release when `body_held`, else k_ignore";
  - `requestsSpawnRelease` "(a key in `spawn_now` is always true when not a repeat)";
  - `spawnButtonText`.
- `main.cpp` l. ~2410-2425: outside a kill-cam with a held body, a `spawn_now_keys` press releases when ready and is swallowed otherwise (so Enter never re-confirms the remembered spawn under a held body); latched in play.
- `main.cpp` l. ~4595: the button's key hint `"[" + config.bind_spawn_now.primary + "]"`.
- `main.cpp` l. ~2894: the spawn screen's own hard-wired Enter (`SDL_SCANCODE_RETURN`, no Alt) confirms the remembered spawn.
- `app/key_picker.hpp` `keyPickerExtras` doc lists `bind_spawn_now` among the keys the walkthrough skips; `key_picker_test.cc` l. ~119 names it.
- Tests naming it: `config/game_config_test.cc` `BindSpawnNowParsesAndRoundTrips`; `app/killcam_test.cc` (several); `app/killcam_smoke_test.cc`.
- KEYS.md l. 59 documents the key (orchestrator-owned).

## Design

### FOV sensitivity

- `fovSensitivityScale(current_deg, rest_deg) = tan(current/2) / tan(rest/2)` (horizontal degrees).
- This is the "zoom ratio" rule: at any FOV, a hand movement moves the view by the same fraction of the screen width it does at the rest FOV. 1 at the rest FOV, below 1 zoomed in, above 1 zoomed out.
- Engineering choice: it matches what the FOV keys do to the picture; a linear degree ratio would feel too fast when zoomed in.
- `current_deg` is the **FOV target of the previous frame** (a `double look_fov_deg` in `main.cpp`, seeded with `config.fov_deg`, updated right after `applyFovCommands`). One frame of lag at render rate is imperceptible, and it avoids reordering the input block. It is the target, not the glided value: the sensitivity steps at the key press while the picture glides over `fov_transition_ms` (100 ms default). Accepted.
- `rest_deg` = `fov_range.rest_deg` of the same frame (`normalizeFovRange(...)`).
- `GameConfig::mouse_fov_scaling` (bool, default `true`), `BoolField` in `ConfigSection::k_input` right after `mouse_cm_per_360`; `configs/default.input.cfg` gains `mouse_fov_scaling = true` after the `mouse_cm_per_360` line (the file is pinned complete by `default_config_files_test`). It applies live (input domain).
- All three look sites use `mouseRadiansPerPixel(...) * (config.mouse_fov_scaling ? fovSensitivityScale(look_fov_deg, rest) : 1.0)`. The spectator and fly cameras render with the same FOV target, so they scale the same way.

### Spawn-now key removal

- Remove `GameConfig::bind_spawn_now`, its descriptor, its line in `configs/default.input.cfg`, `spawn_now_keys` and its resolve in `main.cpp`, and `KillCamBindings::spawn_now`.
- A personal `.input.cfg` that still has the line gets the ordinary unknown-key warning (no back-compat reader, GUIDELINES).
- `classifyKillCamInput`: the `spawn_now` key rule goes. A key down that is not in `playback`, `camera`, `screens`, `window_mode`(+alt) or `screenshot` gives `k_skip_and_release` when `body_held` (released at once when ready, as today), else `k_skip`.
- `k_spawn_now` stays for the left click on the ready button.
- `requestsSpawnRelease`: drop the `spawn_now` clause; every other rule unchanged. The Return key in play is "any other key" (it was the spawn key, so its behaviour in play does not change).
- `main.cpp` outside a kill-cam with a held body:
  - on the spawn screen (`!in_play`), Return without Alt releases when ready and is swallowed otherwise. This is today's default-binding behaviour, now hard-wired like the spawn screen's own Enter at l. ~2894.
  - In play, `requestsSpawnRelease` covers every key as today.
- Key hint: new pure `spawnButtonKeyHint(bool on_spawn_screen)`: `"[Enter]"` on the spawn screen, `"[any key]"` otherwise; `main.cpp` passes `app_mode == k_birds_eye_select_spawn`.
- `key_picker.hpp` doc: drop `bind_spawn_now` from the skipped list (the key no longer exists).

### Public API sketch

```cpp
// app/mouse_sensitivity.hpp
/// \brief The factor a mouse-look turn is scaled by when the view shows `current_deg` of
///   horizontal FOV instead of the rest FOV `rest_deg`: tan(current_deg / 2) / tan(rest_deg / 2).
/// \pre 0 < current_deg < 180 and 0 < rest_deg < 180 (callers pass config-bounded FOVs in
///   [20, 120]); violated -> asserted in debug builds, meaningless value in release.
/// \detail 1 when the two are equal; below 1 for a narrower (zoomed-in) current FOV, above 1 for
///   a wider one; strictly increasing in current_deg and strictly decreasing in rest_deg. So a
///   hand movement moves the view across the same fraction of the screen at every FOV. Pure.
[[nodiscard]] double fovSensitivityScale(double current_deg, double rest_deg);

// config/game_config.hpp, input domain
// Scale mouse look by fovSensitivityScale(current FOV, fov_deg) (app/mouse_sensitivity.hpp):
// zoomed in turns slower, zoomed out faster. Applies live.
bool mouse_fov_scaling = true;

// app/killcam.hpp
/// KillCamBindings: `spawn_now` removed.
/// classifyKillCamInput \detail: the bullet "a key down in `spawn_now` -> ..." is removed; the
///   rest unchanged (so with a held body any key but the kill-cam's own controls, the screen keys,
///   window-mode keys and screenshot gives k_skip_and_release; a left press on the ready button
///   still gives k_spawn_now).
/// requestsSpawnRelease \detail: "(a key in `spawn_now` is always true when not a repeat)" removed.

/// \brief The key hint beside the SPAWN NOW button: "[Enter]" on the spawn screen (its own
///   confirm key releases a held body there), "[any key]" everywhere else. Pure.
[[nodiscard]] std::string_view spawnButtonKeyHint(bool on_spawn_screen);
```

## Acceptance criteria

1. With `mouse_fov_scaling = true`, a given mouse delta turns the view by `mouseRadiansPerPixel(...) × tan(fov/2)/tan(fov_deg/2)` in first person, third person, the F5 fly camera and the spectator camera. With `false`, by `mouseRadiansPerPixel(...)` as today.
2. At the rest FOV the turn is identical to today whether the option is on or off.
3. The option is in the input domain, shown in the in-game settings and the browser's input tab, and applies without a restart.
4. No config field, descriptor, default file line, binding list or code path names `bind_spawn_now` or `spawn_now`.
5. In a kill-cam with a held body, and in play with a held body, any key that is not a camera/playback/screen/window/screenshot key releases the body (at once when ready, latched otherwise), Return included.
6. On the spawn screen with a held body, Enter releases when ready and does nothing before; it never re-confirms the remembered spawn under a held body.
7. The button reads `[Enter]` on the spawn screen and `[any key]` in play and in the kill-cam.

## Test contract

- `fovSensitivityScale`:
  - equal arguments give 1 (several values in [20, 120]);
  - monotonic in each argument;
  - the ratio relation for one pair (computed in the test with `std::tan`);
  - `(45, 90)` < 1 < `(110, 90)`.
  - Precondition violations are not tested (debug assert).
- Config: `mouse_fov_scaling` parses, round-trips, defaults to true and lives in the input domain. `bind_spawn_now = Return` in an input file produces an unknown-key warning. `default_config_files_test` passes with the updated default file.
- `classifyKillCamInput`: Return (formerly the spawn key) with `body_held` gives `k_skip_and_release`, and without `body_held` gives `k_skip`. The ready-button click still gives `k_spawn_now`. Replace every test that used `KillCamBindings::spawn_now`.
- `requestsSpawnRelease`: Return in play gives true; the excluded sets are unchanged.
- `spawnButtonKeyHint`: both values.
- `killcam_smoke_test`: the "SPAWN NOW releases the hold" case now releases through an ordinary key (for example `W`) and through the button click.
- Smoke for FOV: none beyond the unit tests; the shell wiring is a playtest step.
- Do not test: the exact tan values beyond the stated relation, FOV defaults.

## Playtest steps

1. First person, `fov_deg = 90`, `fov_min_deg = 45`, mouse_fov_scaling on. Put the crosshair on a distant object, hold the zoom key (Mouse Middle) and sweep the mouse the same hand distance as before.
   - Correct: the view turns about 40 % as far (tan 22.5° / tan 45°), so the object moves across the same share of the screen.
   - Wrong: the same angle as unzoomed.
   - Turn the option off in the settings: zoomed turning is as fast as unzoomed again.
2. Die against a bot (kill-cam on, `respawn_delay_s = 3`).
   - Press W during the kill-cam: it skips into play, and the body releases once ready.
   - On the spawn screen with a held body: the button reads `[Enter]`, and Enter releases once ready.
   - In play while held: the button reads `[any key]`.

## Sequencing

1. `fovSensitivityScale` plus tests.
2. `mouse_fov_scaling` field, descriptor, default file line, config tests.
3. `main.cpp`: `look_fov_deg`, the three look sites.
4. `spawnButtonKeyHint` plus tests; `killcam.hpp/.cpp` rule changes plus test updates.
5. Remove `bind_spawn_now` (config, default file, main.cpp, key_picker doc/test) and the smoke-test update, in one commit so the tree stays green.

Touches `config/game_config*.{hpp,cpp}`, `configs/default.input.cfg` and `app/main.cpp`. Run it **before** PLAN-config-default-guard and PLAN-advanced-options (same files), not in parallel with them. It can run in parallel with PLAN-config-panel-fixes, PLAN-marker-turret-fixes, PLAN-mortar-arming and PLAN-ski-dish-and-disc-glow.
Orchestrator: KEYS.md l. 59 loses the SPAWN NOW row, and the spawn screen's Enter row gains "also releases a held body once ready". Close ISSUES "Playtest 2026-09-30" "SPAWN NOW button still reads [Return]".

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (the tan rule is the stated engineering choice).
- [x] No new dependency edge (`main.cpp` already includes `render/fov.hpp` and `app/mouse_sensitivity.hpp`).
- [x] Simulation invariants hold (shell only).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
