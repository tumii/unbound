# PLAN-hud-build-stamp: build hash, OS, map, mode and a build note on the HUD

Status: ready
Pair: normal
Backlog source: none (developer request in the planning session, 2026-11-24, quoted under Goal)
Concept sources: none (no guidance row covers build identification; no deviation or under-playtest file touches the HUD stamp)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The developer's request: "add the following information to the hud: hash of the build, os (win,lnx), map (mode), one string set at compile time, e.g.: "Playtest YYYY-MM-DD". These shall be added directly at the top of the screen, right of the score panel as "<first 8 of hash>_<os> <first 8 of map name>_<mode>" in the first line and "<extra string>" directly in the line below; in small font, white with black outline (i.e., always readable). The default string is empty, but we will add one for special occasions (e.g., playtest builds)."

Every screenshot and clip from a playtest then names the exact commit, platform, map and mode it came from, so a bug report never has to ask "which build?".

## Scope

- In:
  - The commit's first 8 hex digits, compiled into the client through Bazel workspace status (Linux and Windows).
  - A build note string set at build time with `--//src/unbound/app:build_note="..."`, default empty.
  - Two HUD text lines, drawn in every frame `drawHudLayout` runs (player and spectator layout, all screens), right of the first enabled `score` element, on top of every HUD element. They are not part of the layout data.
  - The client (`//src/unbound/app:main`) and `tools/scene_viewer` fill the lines. Plus a canned scene script for screenshots.
- Out (non-goals and follow-ups):
  - Room for the stamp in the HUD fit (`fitHudLines`) or a moved event log. Decided by the developer: at 1280x720 the stamp overlaps the left end of long event-log lines and draws on top of them.
  - A HUD element type or config key to move or hide the stamp.
  - Forwarding the note through `tools/package-linux.sh` / `tools/windows/build.ps1` (a follow-up if wanted; today put the flag on the bazel command line or in `.bazelrc.local`).
  - A dirty-tree marker, the dedicated server, the window title, the menus, the `vXYZ` release stamp (GUIDELINES "Conventions": that pipeline is out of scope).

## Current state

- No build stamping exists: no `--workspace_status_command` in `.bazelrc`, and no `stamp` attribute or `info_file` use in any BUILD/.bzl (grep on `.bazelrc`, `*.bzl`, `BUILD.bazel`). Bazel is 9.3.0 (`.bazelversion`). `bazel_skylib` is already a dependency, and `string_flag` is used in `src/unbound/render/BUILD.bazel` (`:backend`). `py_binary` comes from `@rules_python//python:defs.bzl` (see `src/unbound/serve/BUILD.bazel`).
- `.bazelrc` has `common --enable_platform_specific_config` and per-OS `build:linux` / `build:windows` blocks. Windows builds through `tools/windows/build.ps1`, which requires `git` on PATH.
- HUD drawing: `src/unbound/render/hud.cpp`, `drawHudLayout` (end of the file) = `drawHudLayoutElements`, then `drawDeathPrompt`, then `drawFollowAnnouncement`. Everything goes into ImGui's background draw list, so ImGui windows cover it. Both backends call `drawHudLayout(hud_for_layout, palette, m_ui.width, m_ui.height)` without a gate (`renderer3d_impl.cpp` ~l.736, `renderer2d_impl.cpp` ~l.236). Text helpers in `hud.cpp`'s anonymous namespace: `calcTextSizeAt`, `addTextAt`, and `addTextWithHalo` (two diagonal 1 px offsets, not a full outline).
- The UI font is ImGui's scalable default at 13 logical px (`render/imgui_ui_scale.hpp` `installUiFont`). The smallest named HUD size is `k_hud_row_value_font_px = 10` (`render/hud_row_geometry.hpp`).
- `HudState` is in `src/unbound/render/view_state.hpp` (`//src/unbound/render:api`). `shell/hud_state.hpp` `buildHudState` fills it. `main.cpp` (~l.1893) and `tools/scene_viewer/scene_viewer.cpp` (~l.913) then set `hud_state.main_profile` by hand after the call. The stamp fields follow that pattern, so `shell` stays untouched.
- Placement source: `render/hud_layout.hpp` `resolveHudRect(e, w, h, 0, 0)`. `followAnnouncementCentreY` already uses "the first enabled `k_score` element" the same way. Shipped player layout (`configs/default.hud.cfg`): `score` is `anchor=top offset=0,8 size=440,56`, and `eventlog` is `anchor=top-right offset=-8,8 size=396,208`. Spectator: `score` is `anchor=top offset=0,12 size=520,40`, and `eventlog` is at `offset=-12,60`.
- UI viewport (`render/ui_scale.hpp`): 1280x720 → logical 1280x720 (scale 1); 1920x1080 → scale 1.25, logical 1536x864.
- Map and mode in `main.cpp`: `current_map_name` (e.g. `maps/drop.fpsmap`, `mapPathForStem(...)` for a replay) and `view->match.mode` with `view->match.mode_announced`. `modeName` is in `unbound/game/game_mode.hpp`: roam, duel, shootout, ffa, tdm, ctf, control, roughball, slice_wars. Scene viewer: `script.map_name` (empty = the built-in stage), `script.match` (`--match`), `script.match_mode`.
- Dependency rules: `scripts/dependency_rules.txt` lists `render` at target granularity (e.g. `render:minimap_layout -> render:hud_layout`). `app -> *` and `tools/scene_viewer -> app` are already allowed.
- No issue file covers this (`ls docs/issues | grep -i -e stamp -e build`: none).

## Design

### Stamping (app module, new files)

- `tools/workspace_status.sh` (executable) prints one line, `STABLE_GIT_COMMIT <full hash>`, or `STABLE_GIT_COMMIT unknown` without git. It always exits 0, because a failing status command fails every build:
  ```sh
  #!/usr/bin/env bash
  # Bazel workspace status: the commit the build is made from.
  commit="$(git rev-parse HEAD 2>/dev/null)" || commit=""
  echo "STABLE_GIT_COMMIT ${commit:-unknown}"
  ```
- `tools/workspace_status.bat`, the Windows twin, also always exits 0:
  ```bat
  @echo off
  rem Bazel workspace status: the commit the build is made from.
  for /f "delims=" %%c in ('git rev-parse HEAD 2^>nul') do (
    echo STABLE_GIT_COMMIT %%c
    exit /b 0
  )
  echo STABLE_GIT_COMMIT unknown
  exit /b 0
  ```
- `.bazelrc`: after `build:linux --disk_cache=...` add `build:linux --workspace_status_command=tools/workspace_status.sh`. After `build:windows --features=static_link_msvcrt` add `build:windows --workspace_status_command=tools/workspace_status.bat`. Give each a one-line comment saying it feeds `//src/unbound/app:build_stamp`.
- `src/unbound/app/build_stamp.bzl`, `src/unbound/app/make_build_stamp.py`, and the `string_flag` / `py_binary` / `build_stamp_cc` / `cc_library` blocks are exactly the code of probe `hud-build-stamp-1` (`generated/probe/hud-build-stamp-1/probe.patch`, BASE `4e086536`), minus its `build_stamp_probe_test`. Each function gets a docstring and each target a one-line BUILD comment. The rule passes `ctx.info_file` (stable status) and the flag's `BuildSettingInfo.value` to the generator. The generator writes `build_stamp.cpp` and escapes the note as a C++ literal: `\` and `"` backslash-escaped, bytes outside 0x20..0x7E as 3-digit octal.
- `src/unbound/app/build_stamp.hpp` (`:build_stamp`): `buildCommit`, `buildNote` (defined in the generated `.cpp`), and `buildOsTag` (inline, preprocessor).
- `src/unbound/app/build_stamp_text.hpp` (`:build_stamp_text`, header-only, std only, no stamping): `buildStampLine`, the pure formatter. It is separate from the generated library, so its tests never depend on the status file.
- Dependents: only `//src/unbound/app:main` and `//tools/scene_viewer:scene_viewer` (plus the tester's test) link `:build_stamp`. A HEAD change re-runs only the `BuildStamp` action and relinks those binaries. Bazel feeds `info_file` only to actions that declare it.

### Drawing (render module)

- `HudState` (view_state.hpp) gets two `std::string` fields, `build_stamp` (line 1) and `build_note` (line 2), both default empty. This is the only shared-header edit and it goes in step 1.
- New leaf `src/unbound/render/build_stamp_layout.hpp` (`:build_stamp_layout`, header-only, deps `:hud_layout`) holds the constants and `buildStampOrigin`.
- `hud.cpp`: a new anonymous-namespace helper `addTextWithOutline(draw_list, pos, color, text, font_px)` draws `text` in opaque black at the eight 1 px offsets (±1 / 0 in x and y, except 0,0), then in `color` at `pos`. A new `drawBuildStamp(hud_state, viewport_w, viewport_h)` draws line 1 at `buildStampOrigin(...)` and line 2 at `origin.y + k_build_stamp_line_pitch_px`, each only when non-empty, white `IM_COL32(255,255,255,255)`, `k_build_stamp_font_px`. `drawHudLayout` calls it last, after `drawFollowAnnouncement`, so it is on top of every HUD mark.
- Numbers (engineering choices, in `build_stamp_layout.hpp`): `k_build_stamp_font_px = 10` (= `k_hud_row_value_font_px`, the smallest HUD text), `k_build_stamp_line_pitch_px = 12` (font + 2 px, so the two outlines don't merge), `k_build_stamp_gap_px = 8` (the shipped HUD's edge margin), `k_build_stamp_top_px = 8` (the shipped score's top offset).
- Resulting origins (from the shipped layouts and the viewport rule above): player at 1280x720, score 420..860 → origin (868, 8); player at 1920x1080 (logical 1536), score 548..988 → (996, 8); spectator at 1280x720, score 380..900 → (908, 12). At 1280x720 the player event log spans x 876..1272, so a long event-log line passes under the stamp. That overlap is accepted (Scope Out).

### Wiring

- `main.cpp`, right after `hud_state.main_profile = ...`: `hud_state.build_stamp = app::buildStampLine(app::buildCommit(), app::buildOsTag(), current_map_name, view->match.mode_announced ? modeName(view->match.mode) : std::string_view{});` and `hud_state.build_note = std::string(app::buildNote());`.
- `scene_viewer.cpp`, right after `hud_state.main_profile = scene_profile;`: the same, with `script.map_name` and `script.match ? modeName(script.match_mode) : std::string_view{}`.
- New `tools/scene_viewer/scenes/hud_build_stamp.sh`, in the form of `hud_b_layout.sh`: `--map tutorial --hud configs/default.hud.cfg --match --camera first --at 100`, at `--size 1280x720` and `1920x1080`. Then the same two sizes with `--spectator-hud`. Four PNGs in all. The header comment repeats P-HUD-52's correct/wrong.

### Public API sketch

```cpp
// src/unbound/app/build_stamp.hpp
namespace unbound::app {

/// \brief The first 8 characters of the commit the binary was built from, lowercase hex, or
///   "unknown" when the build had no git commit.
/// \detail Read at build time from Bazel's stable status key `STABLE_GIT_COMMIT`
///   (tools/workspace_status.sh / .bat, `--workspace_status_command`). A value shorter than 8
///   characters or with a non-hex character among its first 8 gives "unknown". Constant for the
///   life of the process.
[[nodiscard]] std::string_view buildCommit();

/// \brief The build note: the value of `--//src/unbound/app:build_note` at build time, byte for
///   byte (quotes, backslashes and UTF-8 included); "" when the flag is not given.
[[nodiscard]] std::string_view buildNote();

/// \brief The platform tag of the build: "win" when compiled for Windows (`_WIN32`), else "lnx".
[[nodiscard]] constexpr std::string_view buildOsTag();

}  // namespace unbound::app

// src/unbound/app/build_stamp_text.hpp
namespace unbound::app {

/// \brief The HUD stamp's first line, `<commit>_<os> <map>_<mode>`.
/// \detail `stem` is `map_name` after its last '/' or '\\' (all of it without one), with a
///   trailing ".fpsmap" removed, cut to its first 8 bytes. The result is `commit + "_" + os`,
///   then, when `stem` or `mode_name` is non-empty, a space and the non-empty ones of `stem` and
///   `mode_name` joined by "_". Examples: ("4e086536", "lnx", "maps/raindance.fpsmap", "ctf") ->
///   "4e086536_lnx raindanc_ctf"; ("4e086536", "win", "maps\\drop.fpsmap", "") -> "4e086536_win
///   drop"; ("4e086536", "lnx", "", "tdm") -> "4e086536_lnx tdm"; ("4e086536", "lnx", "", "") ->
///   "4e086536_lnx". `commit`, `os` and `mode_name` are copied unchanged (not cut). Pure.
[[nodiscard]] std::string buildStampLine(std::string_view commit, std::string_view os,
                                         std::string_view map_name, std::string_view mode_name);

}  // namespace unbound::app

// src/unbound/render/view_state.hpp, struct HudState
/// \brief The build stamp's first line (app/build_stamp_text.hpp's buildStampLine), drawn by
///   drawHudLayout right of the score panel; "" draws no first line.
std::string build_stamp;
/// \brief The build stamp's second line, the build note (app/build_stamp.hpp's buildNote);
///   "" draws no second line.
std::string build_note;

// src/unbound/render/build_stamp_layout.hpp
namespace unbound::render {

/// \brief Font size of both build-stamp lines, logical px.
inline constexpr float k_build_stamp_font_px = 10.0f;
/// \brief Distance from the first line's top to the second line's top, logical px.
inline constexpr float k_build_stamp_line_pitch_px = 12.0f;
/// \brief Horizontal gap between the score element's right edge and the stamp, logical px.
inline constexpr float k_build_stamp_gap_px = 8.0f;
/// \brief The stamp's top without a score element, logical px from the viewport top.
inline constexpr float k_build_stamp_top_px = 8.0f;

/// \brief Top-left of the build stamp's first line in a `viewport_w` x `viewport_h` logical
///   viewport.
/// \detail With S = resolveHudRect(e, viewport_w, viewport_h, 0, 0) of the first ENABLED
///   `k_score` element of `*layout` (line order; disabled ones are skipped, and the score's scene
///   gate is ignored, so the stamp never jumps when the score hides): `{S.x + S.w +
///   k_build_stamp_gap_px, S.y}`. With a null `layout` or no enabled score element:
///   `{viewport_w / 2, k_build_stamp_top_px}`. Never clamped to the viewport. Pure.
/// \pre viewport_w > 0 && viewport_h > 0.
[[nodiscard]] HudPoint buildStampOrigin(HudLayout const* layout, float viewport_w,
                                        float viewport_h);

}  // namespace unbound::render
```

The `drawHudLayout` Doxygen in `hud.hpp` gets one more sentence after the follow-announcement paragraph: "Last of all, whatever the layout and with no gate: `hud_state.build_stamp` and then `hud_state.build_note`, each only when non-empty, the first with its top-left at `render::buildStampOrigin(hud_state.layout, viewport_w, viewport_h)` and the second `render::k_build_stamp_line_pitch_px` below it, at `render::k_build_stamp_font_px`, opaque white with a 1 px opaque black outline (the text at all eight 1 px neighbour offsets), on top of every other HUD mark."

### Blast radius

| Header / target | rdeps (`bazel query 'rdeps(//..., T)' \| wc -l`) | Change |
|---|---|---|
| `render/view_state.hpp` (`//src/unbound/render:api`) | 204 | two defaulted fields, step 1 alone |
| `render/hud.hpp` (`//src/unbound/render:hud`) | 17 | Doxygen sentence only |
| `render/build_stamp_layout.hpp` (new) | 0 → hud, its test | new leaf |
| `app/build_stamp*.hpp` (new) | 0 → main, scene_viewer, tests | new leaf |
| `//src/unbound/app:main` | 6 | one include, two assignments |

Size: about 18 files, but 11 of them are new and under ~40 lines each (2 status scripts, .bzl, .py, 3 headers, scene script), and 4 are one-line BUILD/rules edits. Modules: render, app, tools/scene_viewer. Estimated 40–60 coder turns. That is over the ~12-file guideline by count only. The work stays one plan because the expensive part (step 1's recompile of 204 targets) happens once, and every other step touches leaves.

### Derived data

- `configs/default.hud.cfg`, `defaultHudLines()`, the fit guarantee: untouched (the stamp is not a layout element).
- Snapshot/wire version, kernel hash, maps, hold tables: none.
- New derived artifact: `bazel-bin/src/unbound/app/build_stamp.cpp`, regenerated when HEAD or the note changes.
- STATUS "Build & run" and `docs/status/presentation.md`: the orchestrator records the flag, the status command and the stamp when the plan lands.

## Acceptance criteria

1. `bazel build //...` and `tools/run_tests.sh` pass on Linux. `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.
2. `scripts/dependency_rules.txt` gains exactly `render:hud -> render:build_stamp_layout` and `render:build_stamp_layout -> render:hud_layout`, and no other line.
3. `.bazelrc` has the `build:linux` and `build:windows` `--workspace_status_command` lines. `tools/workspace_status.sh` is executable and both scripts exit 0 with and without git.
4. With no flag, `bazel-bin/src/unbound/app/build_stamp.cpp` returns `git rev-parse --short=8 HEAD` from `buildCommit` and `""` from `buildNote`. With `--//src/unbound/app:build_note="Playtest 2026-11-28"` it returns that string from `buildNote`.
5. `drawHudLayout` draws the stamp after `drawFollowAnnouncement`, and with no gate (`hud.cpp` diff).
6. The scene script `hud_build_stamp.sh` runs. At both sizes and both layouts, its PNG shows line 1 with the current commit, `lnx`, `tutorial_tdm`, starting 8 px right of the score panel at the panel's top edge.
7. Only `//src/unbound/app:main`, `//tools/scene_viewer:scene_viewer` and test targets depend on `//src/unbound/app:build_stamp` (`bazel query 'rdeps(//..., //src/unbound/app:build_stamp)'`).

## Test contract

- `buildStampLine` (pure, `:build_stamp_text`):
  - Map name classes: a path with '/' (stem after the last '/'), a path with '\\', a bare stem, with and without ".fpsmap", ".fpsmap" alone (empty stem), "".
  - Stem length boundaries: 7, 8 and 9 bytes (cut to 8 only above 8).
  - Mode: non-empty and empty, each combined with an empty and a non-empty stem. All four join cases come from the `\detail` examples.
  - `commit` and `os` pass through unchanged, including "unknown".
- `buildStampOrigin` (pure, `:build_stamp_layout`):
  - The origin is the score rect's right edge + gap at its top, for: the shipped player lines (`defaultHudLines()` parsed) at 1280x720 and at 1536x864; the shipped spectator layout; a score with a non-default anchor or pivot (it follows `resolveHudRect`).
  - A disabled first score with an enabled second: the second is used.
  - Null layout, and a layout without a score: `{w/2, k_build_stamp_top_px}`.
  - Assert relations to `resolveHudRect` and the named constants, not the literal coordinates.
- `buildCommit` / `buildNote` / `buildOsTag` (`:build_stamp`, one test target):
  - `buildCommit()` is "unknown" or 8 characters of `[0-9a-f]`.
  - `buildNote()` is "" in the default test configuration.
  - `buildOsTag()` is "lnx" on the Linux build.
  - Do not compare against the live git hash (it is the status file's job and would tie the test to the checkout).
- Smoke: `tools/scene_viewer/scenes/hud_build_stamp.sh` (criterion 6).
- Must not be tested: the four constants' values, pixel output of `drawBuildStamp`, the outline offsets, the generator's escaping by literal, the event-log overlap.

## Playtest steps

- P-HUD-52 Stamp in game (Linux, 1280x720 window, then 1920x1080 fullscreen): `bazel build //src/unbound/app:main '--//src/unbound/app:build_note=Playtest 2026-11-28'`, `./play`, host a local `ctf` game on `raindance`. Correct: top of screen, right of the score panel, small white text with a black outline, `<8 hex>_lnx raindanc_ctf`, with `Playtest 2026-11-28` directly below. Both lines are readable over bright sky and dark terrain. Open the map/spawn screen and spectate: the stamp stays, right of the spectator score bar. Rebuild without the flag: only line 1 shows. Wrong: missing or wrong hash (compare `git rev-parse --short=8 HEAD`), `unknown`, no outline, or text under the score panel. Over-corrected: large or bold text that competes with the score.
- P-WIN-15 Stamp on Windows (Windows build PC): `.\build.ps1`, then start the game and host `drop` `tdm`. Correct: `<8 hex>_win drop_tdm`, the hash matching `git rev-parse --short=8 HEAD`. Wrong: the build fails at "workspace status", or the line shows `unknown` or `lnx`.

## Sequencing

1. `render/view_state.hpp`: add `HudState::build_stamp` and `build_note` (Doxygen as sketched). Builds alone. Recompiles the 204 `:api` dependents once, so commit it on its own.
2. `render/build_stamp_layout.hpp` with the constants and an inline `buildStampOrigin`. Add a `:build_stamp_layout` cc_library to `src/unbound/render/BUILD.bazel` (deps `:hud_layout`) and the line `render:build_stamp_layout -> render:hud_layout` to `scripts/dependency_rules.txt`.
3. `render/hud.cpp`: `addTextWithOutline`, `drawBuildStamp`, and the call at the end of `drawHudLayout`. Add `:build_stamp_layout` to `:hud`'s deps, `render:hud -> render:build_stamp_layout` to the rules, and the `hud.hpp` Doxygen sentence. Nothing fills the fields yet, so nothing draws.
4. `tools/workspace_status.sh` (chmod +x), `tools/workspace_status.bat`, the two `.bazelrc` lines; `src/unbound/app/build_stamp.bzl`, `make_build_stamp.py`, `build_stamp.hpp`, `build_stamp_text.hpp` (inline `buildStampLine`). In `src/unbound/app/BUILD.bazel`: the skylib/rules_python/.bzl loads, `string_flag(name = "build_note", build_setting_default = "")`, `py_binary(:make_build_stamp)`, `build_stamp_cc(:build_stamp_src)`, `cc_library(:build_stamp)` and `cc_library(:build_stamp_text)`, both `visibility = ["//visibility:public"]`.
5. Wire `main.cpp` and `tools/scene_viewer/scene_viewer.cpp` as in Design. Add `//src/unbound/app:build_stamp` and `:build_stamp_text` to `:main`'s deps and to `//tools/scene_viewer:scene_viewer`'s deps.
6. `tools/scene_viewer/scenes/hud_build_stamp.sh` (executable).

Steps 1–3 and step 4 touch disjoint files and may be done in either order. Every step builds on its own. Conflicts with other plans are possible only on `render/BUILD.bazel`, `app/BUILD.bazel`, `hud.cpp` and `.bazelrc`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan. The Windows `.bat` status command is not established; P-WIN-15 covers it.
- [x] The stamping premise carries probe `hud-build-stamp-1` (`generated/probe/hud-build-stamp-1/`, BASE `4e086536`). Sanity: short hash `4e086536` = `git rev-parse --short=8 HEAD`. Note `Playtest 2026-11-28 "q" \ ä` round-tripped byte for byte. After `checkout HEAD~1` the rule re-ran without `--stamp` (`2868accc`). Derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan exceeds the file guideline by count only (see Blast radius).
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
