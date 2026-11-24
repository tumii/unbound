# PLAN-stamp-map-abbrev: build stamp abbreviates long map names to first 5 + last 3

Status: ready
Pair: low
Backlog source: none (developer's request in the planning session: "map name in hash hud overlay: use the first 5 and the last 3 letters for map names longer than 8 letters")
Concept sources: none (presentation-only debug text)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The build stamp (the small `<commit>_<os> <map>_<mode>` line at the top of the HUD) cuts the map stem to its first 8 bytes, so every map family collapses to the same prefix (`raindance_t1`, `raindance_t2`, `raindance_ta` all show `raindanc`) and a screenshot does not say which map it is. Keeping the first 5 and the last 3 bytes keeps the tier suffix (`raind_t1`, `raind_t2`, `raind_ta`).

## Scope

- In: `buildStampLine`'s stem rule: a stem of at most 8 bytes is kept whole; a longer stem becomes its first 5 bytes followed by its last 3 bytes (8 bytes total). Everything else in the line is unchanged.
- Out: the commit, OS tag, mode name and the note line; the stamp's position and font; any other place that shows a map name (score bar, server browser, menus).

## Current state

- `src/unbound/app/build_stamp_text.hpp` (target `//src/unbound/app:build_stamp_text`, header-only): `buildStampLine(commit, os, map_name, mode_name)` strips the path up to the last `/` or `\`, strips a trailing `.fpsmap`, then `stem = stem.substr(0, 8)`. Its Doxygen example `("4e086536", "lnx", "maps/raindance.fpsmap", "ctf") -> "4e086536_lnx raindanc_ctf"` documents the cut.
- Callers: `src/unbound/app/main.cpp:1899` (client, with `current_map_name`) and the scene viewer; both go through this one function, so no caller changes.
- Tests: `src/unbound/app/build_stamp_text_test.cc` pins the 8-byte cut; its cut-case expectations change with this plan.
- `docs/status/presentation.md` "Build stamp" says `<map stem cut to 8>`; `docs/PLAYTEST.md` P-HUD-52 expects `raindanc_ctf`. Both are orchestrator-owned and change on landing (see Derived data).

## Design

One change inside `buildStampLine`, after the path and extension strip:

```cpp
if (stem.size() > 8) stem_text = std::string(stem.substr(0, 5)) + std::string(stem.substr(stem.size() - 3));
```

(write it however reads best; the contract below is what counts). Bytes, not code points: shipped map names are ASCII; a non-ASCII name is cut bytewise like today. No new constant header: the 5 and 3 are the developer's rule, written as two named `constexpr` locals (`k_stem_head = 5`, `k_stem_tail = 3`) inside the function.

Examples on shipped maps (`ls maps`): `raindance_t2` -> `raind_t2`; `dangerous_crossing_ta` -> `dange_ta`; `cave_stress` -> `cave_ess`; `testbed` (7) -> `testbed`; `skatepark` (9) -> `skateark`. Known and accepted by the rule: the `_lofi` variants of a family share one abbreviation (`raindance_t1_lofi` and `raindance_t2_lofi` both give `raindofi`).

### Public API sketch

```cpp
/// \brief The HUD stamp's first line, `<commit>_<os> <map>_<mode>`.
/// \detail `stem` is `map_name` after its last '/' or '\\' (all of it without one), with a
///   trailing ".fpsmap" removed. A stem of at most 8 bytes is used whole; a longer one is
///   replaced by its first 5 bytes followed by its last 3 bytes (so it is always 8 bytes). The
///   result is `commit + "_" + os`, then, when `stem` or `mode_name` is non-empty, a space and the
///   non-empty ones of `stem` and `mode_name` joined by "_". Examples: ("4e086536", "lnx",
///   "maps/raindance_t2.fpsmap", "ctf") -> "4e086536_lnx raind_t2_ctf"; ("4e086536", "lnx",
///   "maps/raindance.fpsmap", "ctf") -> "4e086536_lnx raindnce_ctf"; ("4e086536", "win",
///   "maps\\drop.fpsmap", "") -> "4e086536_win drop"; ("4e086536", "lnx", "", "tdm") ->
///   "4e086536_lnx tdm"; ("4e086536", "lnx", "", "") -> "4e086536_lnx". `commit`, `os` and
///   `mode_name` are copied unchanged (not cut). Pure.
[[nodiscard]] inline std::string buildStampLine(std::string_view commit, std::string_view os,
                                                std::string_view map_name,
                                                std::string_view mode_name);
```

The signature is unchanged; only the `\detail` and the body change.

### Blast radius

- `src/unbound/app/build_stamp_text.hpp` (`//src/unbound/app:build_stamp_text`): 10 dependents (`bazel query 'rdeps(//..., //src/unbound/app:build_stamp_text)' | wc -l`). Not a shared header.
- Expected size: 1 source file plus the existing test file, 1 module, about 10 coder turns.

### Derived data

None in code. Docs the orchestrator updates on landing: `docs/status/presentation.md` "Build stamp" (`<map stem cut to 8>` becomes "map stem, first 5 + last 3 bytes when longer than 8") and P-HUD-52's expected text (`raindanc_ctf` becomes the new form for the map actually loaded, e.g. `raind_t2_ctf` on `raindance_t2`).

## Acceptance criteria

- `build_stamp_text.hpp`'s `buildStampLine` Doxygen states the 8-byte keep and the 5+3 rule and carries the `raind_t2` and `raindnce` examples above.
- For any stem of length 9 or more, the stem part of the line has length 8 and equals the stem's first 5 bytes followed by its last 3.
- A stem of 8 bytes or fewer appears unchanged.
- The commit, os and mode parts and the separators are unchanged from today for every input.
- `bazel test //src/unbound/app:build_stamp_text_test` passes.

## Test contract

`buildStampLine(commit, os, map_name, mode_name)`:
- Stem length classes (after path and `.fpsmap` strip): 0, 1..7, exactly 8 (kept whole), exactly 9 (first boundary of the rule: 5 + last 3, so byte 6 is dropped), long (e.g. 21, `dangerous_crossing_ta`).
- Path forms: `/`, `\`, none; with and without `.fpsmap`; an extension other than `.fpsmap` stays part of the stem and counts toward the length.
- The rule applies to the stem only: a long `mode_name` or `commit` is never cut.
- Mode empty / non-empty combined with stem empty / non-empty (the four join cases of the existing tests stay valid).
- No preconditions; every input is defined.
- Smoke: `("4e086536", "lnx", "maps/raindance_t2.fpsmap", "ctf")` gives `"4e086536_lnx raind_t2_ctf"`.
- Do not test: the main.cpp call site or the drawn pixels.

## Playtest steps

None of its own: P-HUD-52 (existing) covers the stamp; the orchestrator updates its expected text as in Derived data.

## Sequencing

1. `src/unbound/app/build_stamp_text.hpp`: the body and the `\detail` above; update the cut-case expectations in `src/unbound/app/build_stamp_text_test.cc` to follow the new rule (keep each test's intent) and list them in the report. One commit: `app: build stamp keeps the first 5 and last 3 bytes of a long map stem`.

Disjoint from PLAN-hud-minimap-keys-dictionary; can run in parallel with it.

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
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
