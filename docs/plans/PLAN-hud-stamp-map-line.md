# PLAN-hud-stamp-map-line: build stamp on three lines, map name uncut

Status: ready
Pair: low (seven files, no sim, wire or threading change; every decision and string below)
Backlog source: docs/backlog/map-fixes-continued.md (first bullet). Part 1 of the map-fixes-continued series; the others are PLAN-mapfixes-dc-pagodas, PLAN-mapfixes-arx-5 (base and plaza), PLAN-mapfixes-arx-6 (aqueduct), and a terrain-hole plan after its probe.
Concept sources: none (developer HUD)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Draft, verbatim: "first small adaptation: the map string in the hud shall not be pruned to 8 letters. it shall go to the second line. the bonus string comes to a third. if any line is still too long, the overlap with the eventlog is accepted (will be minimal anyway)."

## Goal

The HUD build stamp names the map in full, so a screenshot says which map it shows (today `rock_garden` reads "rock_den" and `dangerous_crossing_t1` "dange_t1"). Commit and platform stay on line 1, map and mode move to line 2, and the build note ("the bonus string") to line 3.

## Scope

- In:
  - `buildStampLine` keeps only `<commit>_<os>`.
  - A new `buildStampMapLine` gives `<stem>_<mode>` with the stem never cut.
  - `HudState` gets a third stamp field. `drawBuildStamp` draws three fixed line slots.
  - Both callers (client `main.cpp`, `scene_viewer.cpp`) fill all three.
  - Closes ISSUE 26-11-24-24.
- Out:
  - No change to the stamp's origin, font size, pitch or outline (`render/build_stamp_layout.hpp` constants).
  - No clipping or wrapping: a line that runs into the event log is accepted (draft).
  - No change to the build note's source (`buildNote`) or to `make_build_stamp.py`.

## Current state

- `src/unbound/app/build_stamp_text.hpp` `buildStampLine(commit, os, map_name, mode_name)` returns `<commit>_<os> <stem>_<mode>`.
  - Stem rule: after the last `/` or `\`, `.ubdmap` removed, one leading `ubdev_` else `ubd_` removed.
  - A stem over 8 bytes becomes its first 5 bytes plus its last 3 (`k_stem_head`, `k_stem_tail`).
  - Target `//src/unbound/app:build_stamp_text`, header only; test `build_stamp_text_test.cc`.
- `src/unbound/render/view_state.hpp` `HudState::build_stamp` (line 1) and `build_note` (line 2), both `std::string`, in `//src/unbound/render:api`.
- `src/unbound/render/hud.cpp` `drawBuildStamp` (about line 2604) draws `build_stamp` at `buildStampOrigin(...)` and `build_note` `k_build_stamp_line_pitch_px` (12) below it, each only when non-empty, with `addTextWithOutline` at `k_build_stamp_font_px` (10). `hud.hpp` `drawHudLayout`'s Doxygen (lines 173–179) describes the same two lines.
- Callers:
  - `src/unbound/app/main.cpp` about line 1911 (`buildStampLine(buildCommit(), buildOsTag(), current_map_name, mode or "")`, then `build_note = buildNote()`);
  - `tools/scene_viewer/scene_viewer.cpp` about line 919 (the same with `script.map_name` and `script.match_mode`).
- `src/unbound/render/build_stamp_layout.hpp` carries `/// \todo ISSUE 26-11-24-24 the stamp shortens rock_garden to "rock_den", which reads as another map`; the issue file is `docs/issues/low-26-11-24-24-*.md` (done when every map's short name is recognisable).
- `docs/status/presentation.md` line 21 and PLAYTEST P-HUD-52 and P-MAP-105 describe today's two-line format (orchestrator's files).

## Design

- Modules: `app` (text), `render` (state field, draw), `tools/scene_viewer` (caller). No new dependency edge.
- Line 1: `buildStampLine(commit, os)` = `commit + "_" + os`.
- Line 2: `buildStampMapLine(map_name, mode_name)`:
  - the stem as today (separators, extension, one prefix) but never cut;
  - then the non-empty ones of stem and mode joined by `_`;
  - empty when both are empty.
- Line 3: the build note, unchanged.
- `HudState` fields, in line order:
  - `build_stamp` (line 1);
  - new `build_map` (line 2);
  - `build_note` (line 3).
- Drawing: line k (1, 2, 3) has its top-left at `buildStampOrigin(...) + (0, (k - 1) * k_build_stamp_line_pitch_px)` and is drawn only when non-empty. The slots are fixed: an empty line 2 leaves its slot blank, so the note never jumps when a map loads. Nothing when all three are empty.
- Width (engineering check, not a contract): the longest shipped stem plus mode, `dangerous_crossing_ta_slice_wars`, is 32 characters at 10 px. It starts right of the score panel and may reach the event log at 1280x720, which the draft accepts.
- Delete `k_stem_head`/`k_stem_tail` and the cut. Remove the ISSUE 26-11-24-24 `\todo` from `build_stamp_layout.hpp` and delete the issue file.

### Public API sketch

`src/unbound/app/build_stamp_text.hpp`:

```cpp
/// \brief The HUD stamp's first line, `<commit>_<os>`.
/// \detail `commit + "_" + os`, both copied unchanged (empty ones included: ("", "") -> "_").
///   Examples: ("4e086536", "lnx") -> "4e086536_lnx"; ("unknown", "win") -> "unknown_win". Pure.
[[nodiscard]] inline std::string buildStampLine(std::string_view commit, std::string_view os);

/// \brief The HUD stamp's second line, `<stem>_<mode>`: the map's full stem and the mode.
/// \detail `stem` is `map_name` after its last '/' or '\\' (all of it without one), with a
///   trailing ".ubdmap" removed, then a leading "ubdev_" removed, else a leading "ubd_" removed
///   (only one prefix, only at the start). The stem is never shortened, whatever its length. The
///   result is the non-empty ones of `stem` and `mode_name` joined by "_" ("" when both are
///   empty); `mode_name` is copied unchanged. Examples: ("maps/raindance_t2.ubdmap", "ctf") ->
///   "raindance_t2_ctf"; ("maps\\ubd_drop.ubdmap", "") -> "drop"; ("maps/ubdev_rock_garden.ubdmap",
///   "roam") -> "rock_garden_roam"; ("maps/dangerous_crossing_t1.ubdmap", "duel") ->
///   "dangerous_crossing_t1_duel"; ("maps/ubd_.ubdmap", "") -> ""; ("", "tdm") -> "tdm";
///   ("a.ubdmapx", "") -> "a.ubdmapx". Pure.
[[nodiscard]] inline std::string buildStampMapLine(std::string_view map_name,
                                                   std::string_view mode_name);
```

`src/unbound/render/view_state.hpp`, `HudState`:

```cpp
/// \brief The build stamp's first line (app/build_stamp_text.hpp's buildStampLine), drawn by
///   drawHudLayout right of the score panel; "" draws no first line.
std::string build_stamp;
/// \brief The build stamp's second line, map and mode (app/build_stamp_text.hpp's
///   buildStampMapLine), one line pitch below the first; "" leaves the slot blank.
std::string build_map;
/// \brief The build stamp's third line, the build note (app/build_stamp.hpp's buildNote), two
///   line pitches below the first; "" draws no third line.
std::string build_note;
```

`src/unbound/render/hud.hpp`, `drawHudLayout` Doxygen, the build-stamp sentence becomes:

```cpp
///   Last of all, whatever the layout and with no gate: `hud_state.build_stamp`,
///   `hud_state.build_map` and `hud_state.build_note`, each only when non-empty, line k (1, 2, 3)
///   with its top-left at `render::buildStampOrigin(hud_state.layout, viewport_w, viewport_h)`
///   moved down by (k - 1) * `render::k_build_stamp_line_pitch_px` (fixed slots: an empty line
///   leaves its slot blank), at `render::k_build_stamp_font_px`, opaque white with a 1 px opaque
///   black outline (the text at all eight 1 px neighbour offsets), on top of every other HUD mark.
```

### Blast radius

- `src/unbound/render/view_state.hpp` (`//src/unbound/render:api`): 206 reverse dependencies. One added field and its comment, in a step of its own (step 1); nothing else touches the header.
- `src/unbound/app/build_stamp_text.hpp` (`//src/unbound/app:build_stamp_text`): 10.
- `src/unbound/render/hud.hpp` (`//src/unbound/render:hud`): 17. Doxygen only.
- `src/unbound/render/build_stamp_layout.hpp` (`//src/unbound/render:build_stamp_layout`): 19. One comment line removed.
- Files: 7 edited (`view_state.hpp`, `build_stamp_text.hpp`, `hud.hpp`, `hud.cpp`, `main.cpp`, `scene_viewer.cpp`, `build_stamp_layout.hpp`) and the issue file deleted, across 2 modules plus the tool. The tester owns `build_stamp_text_test.cc`. About 25 coder turns.

### Derived data

None: no map, snapshot, wire or kernel change. Docs that quote the old format (`docs/status/presentation.md`, P-HUD-52, P-MAP-105) belong to the orchestrator on landing.

## Acceptance criteria

- `build_stamp_text.hpp` declares `buildStampLine(commit, os)` and `buildStampMapLine(map_name, mode_name)` with the Doxygen above; `k_stem_head`, `k_stem_tail` and the 4-argument `buildStampLine` are gone.
- `HudState` has `build_stamp`, `build_map`, `build_note` in that order with the comments above.
- `drawBuildStamp` draws the three fields in fixed slots 0, 1 and 2 pitches below `buildStampOrigin`, each only when non-empty, and returns early only when all three are empty.
- `main.cpp` and `scene_viewer.cpp` set `build_stamp = buildStampLine(buildCommit(), buildOsTag())`, `build_map = buildStampMapLine(<map name>, <mode or "">)` (the same map and mode arguments as today) and `build_note` as today.
- `grep -rn "26-11-24-24" src docs` finds nothing, and the issue file is deleted.
- `bazel build //...` and `tools/run_tests.sh` pass.

## Test contract

`buildStampLine(commit, os)`:
- Classes: both non-empty; either or both empty (`("", "")` -> `"_"`); long commit passed through uncut (`"0123456789abcdef"`).

`buildStampMapLine(map_name, mode_name)`:
- Stem extraction: after the last `/`, after the last `\`, mixed separators, no separator, extension present or absent, `.ubdmap` alone (empty stem), an extension that is not trailing (`a.ubdmapx` kept whole).
- Prefix: `ubd_` stripped, `ubdev_` stripped, only one stripped (`ubdev_ubd_a` -> `ubd_a`), a prefix not at the start kept (`xubd_a`), `ubdev` without underscore kept, a stem that is only a prefix becomes empty.
- No cut: stems of 8, 9 and 21+ bytes come back whole (`abcdefghi` -> `abcdefghi`; `rock_garden` and `dangerous_crossing_ta` whole). This is the behaviour the plan changes; the old 5+3 expectations in `build_stamp_text_test.cc` are replaced.
- Join: stem and mode non-empty -> `stem_mode`; stem only; mode only; both empty -> `""`. Mode copied unchanged (`slice_wars`).
- Not to test: the draw position or pixels (ImGui, no GPU seam), the font or pitch constants.

Smoke: the scene viewer's existing HUD shots carry the stamp; no new automated smoke. The playtest step below covers the drawn result.

## Playtest steps

- P-HUD-55 Three-line stamp (Linux, 1280x720 window, then 1920x1080 fullscreen):
  - Build: `bazel build //src/unbound/app:main '--//src/unbound/app:build_note=Playtest note'`, then `./play`.
  - Host a local `ctf` game on `dangerous_crossing_t1`.
  - Correct: right of the score panel, small white outlined text on three lines. Line 1 `<8 hex>_lnx`, line 2 `dangerous_crossing_t1_ctf` (whole), line 3 `Playtest note`. Each line is readable over sky and terrain.
  - `/dev_test_map rock_garden`: line 2 reads `rock_garden_<mode>`.
  - Rebuild without the note flag: lines 1 and 2 only.
  - Wrong: a shortened stem (`dange_t1`), the map still on line 1, the note on line 2, or lines overlapping each other.
  - Accepted: line 2 touching the event log's first entry at 1280x720.

## Sequencing

1. `view_state.hpp`: add `build_map` and reword the three comments as above. Builds alone (nothing reads the field yet).
2. `build_stamp_text.hpp`: the two functions; remove the cut constants. Update `main.cpp` and `scene_viewer.cpp` to the new calls in the same commit, so the tree builds.
3. `hud.cpp` `drawBuildStamp` and the `hud.hpp` Doxygen: three fixed slots.
4. Remove the `\todo ISSUE 26-11-24-24` line from `build_stamp_layout.hpp` and delete the issue file.

Steps 2–4 touch no map files, so this plan runs in parallel with the map plans of the series.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
