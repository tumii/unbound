# PLAN-map-flag-modes: maps declare their flag modes (one flag, two flags)

Status: ready
Pair: normal
Backlog source: developer request in the planning session (no backlog file), part b: "add to the map metadata the list of supported modes (1 flag, 2 flag) (all classic/classic_postfix maps have 2 flag (i.e., ctf), skatepark also has two, the rest of the originals (drop, rabbit_hole, tutorial) have one, cave has none". Developer decisions in the session: the bake validates the list against the flag stands; so the tutorial (team-1 and team-2 stands) declares two_flag, not one; `ubd_slice_valley` declares two_flag.
Concept sources: none.
Owner of the plan: planner + developer.

## Goal

A map states which flag layouts it offers: one shared team-0 flag (rabbit, ftdm) or a flag per team (ctf).
`PLAN-flag-mode-gate` reads this to refuse a mode the map cannot host and to spawn the right flags.
This plan only adds the data and its checks, so the shared map header change is contained here.

## Scope

- In:
  - A new leaf header `src/unbound/world/map_flag_modes.hpp` (`MapFlagModes`).
  - `GameMap::flag_modes`.
  - The `.ubdmap` layout gains one byte.
  - Manifest key `"modes"`: `parseManifest`, `serializeManifest` and `exportMap` handle it, and `bakeMap` copies and validates it.
  - The key is authored in every map that offers a mode (table below).
  - The five generators and the three classic converters emit it.
- Out:
  - Any behaviour change: mode gating and flag seeding (`PLAN-flag-mode-gate`).
  - Showing modes in `/list maps`, the host tab or the map editor UI. The editor already round-trips unknown top-level keys through `model.extra` (`maps/tools/editor/model.js:30` of the serializer), so `"modes"` survives an editor save without changes.

### Data (stems after `PLAN-map-rename-ubd`)

| maps | `"modes"` |
|---|---|
| the 15 ports `t1_dangerous_crossing`, `t1_raindance`, `t1_rollercoaster`, `t1_scarabrae`, `t1_stonehenge`, `t2_dangerous_crossing`, `t2_katabatic`, `t2_raindance`, `t2_riverdance`, `t2_scarabrae`, `ta_arx_novena`, `ta_dangerous_crossing`, `ta_drydock`, `ta_katabatic`, `ta_raindance` | `["two_flag"]` |
| the 8 own default sources `arx_novena_ta`, `dangerous_crossing_t1`, `dangerous_crossing_t2`, `dangerous_crossing_ta`, `katabatic_ta`, `raindance_t1`, `raindance_t2`, `raindance_ta` (`katabatic_t2` inherits from `t2_katabatic`) | `["two_flag"]` |
| `ubd_skatepark`, `ubd_slice_valley`, `ubd_tutorial` | `["two_flag"]` |
| `ubd_drop`, `ubd_rabbit_hole` | `["one_flag"]` |
| `ubd_cave`, every `ubdev_` map | key absent (no flag modes) |

Every row matches the stands the maps already carry: the ports and own sources each have one team-1 and one team-2 stand (probe spawn-widen-1, `generated/probe/spawn-widen-1/`, BASE 9fd3a5f, lists every such map). skatepark, slice_valley and tutorial have team 1 and 2 stands, and drop and rabbit_hole one team-0 stand each (`grep '"team"'` after `"flag_stand"` in each manifest). So no map changes its stands.

## Current state

- `GameMap` (`src/unbound/world/map_data.hpp:107`) holds `objectives` (`MapObjective{kind, team_id, x/y/z_mm}`, `world/spawn_zone.hpp:135`); a flag stand is `ObjectiveKind::k_flag_stand`.
- File layout comment and `saveMap`/`loadMap` are in `src/unbound/world/map_data.cpp:20` and `:155`: `char[8] magic "UNBNDMAP"`, then `double width_m`, and so on. The format is unversioned (GUIDELINES "On-disk formats are unversioned in dev").
- `ManifestSpec` (`src/unbound/world/map_compile_lib.hpp:166`); `parseManifest` reads top-level keys one by one (objectives at `map_compile_lib.cpp:2974`) and ignores unknown keys; `serializeManifest` writes the spec back (objectives at `:3905`); `exportMap(GameMap, out_dir, name)` (`map_compile_lib.hpp:950`) writes a source from a baked map. `bakeMap` validates objectives against the play bounds ("bake: objective N stands outside the play bounds").
- Generators write manifests as dicts: `maps/<dir>_source/gen_*.py` for drop, rabbit_hole, skatepark, slice_valley, tutorial. rabbit_hole and tutorial have byte-for-byte `--check` py_tests in `maps/BUILD.bazel`. Converters `maps/tools/t1_to_source.py` (manifest dict around `:458`), `t2_to_source.py` (`:412`), `ta_to_source.py` (`:1180`).

## Design

- New leaf `//src/unbound/world:map_flag_modes` (`map_flag_modes.hpp`, header-only, no deps). `:map_data` depends on it; `:map_compile_lib` gets it transitively but names it directly too (`unused_deps` rules: name what you include).
- `GameMap` gains `MapFlagModes flag_modes;` after `objectives`, with the comment "The flag layouts this map offers to modes (world/map_flag_modes.hpp); default none."
- `.ubdmap` layout: one `uint8 flag_modes` byte directly after the magic, holding `flagModesByte(map.flag_modes)`. `loadMap` throws `std::runtime_error` containing "unknown flag modes" when `flagModesFromByte` gives nullopt. The layout comment gains the line. Every baked map rebakes, so no reader for the old layout is kept.
- Manifest: optional top-level `"modes"`, an array of distinct strings, each `"one_flag"` or `"two_flag"`. Absent or `[]` gives no modes. `parseManifest` errors (std::runtime_error, through its existing `fail`):
  - not an array: `manifest.modes must be an array`;
  - an element that is not one of the two strings: `manifest.modes: unknown mode "<text>"` (a non-string element prints as its JSON dump);
  - a repeat: `manifest.modes: duplicate "<text>"`.
- `ManifestSpec` gains `MapFlagModes flag_modes;`. `serializeManifest` writes `"modes"` only when at least one is set, in the order one_flag, two_flag. `exportMap` carries `map.flag_modes` into the spec it serializes.
- `bakeMap` copies `spec.flag_modes` to the map and validates against the baked objectives (after any mirror expansion, same place as the existing objective checks). Errors:
  - one_flag set and no flag stand with team 0: `bake: modes one_flag needs a team-0 flag stand`;
  - two_flag set and either no team-1 or no team-2 flag stand: `bake: modes two_flag needs a team-1 and a team-2 flag stand`.
  - Stands without a declared mode are allowed (cave's none, an `ubdev_` map with stands).
- Generators: set `manifest["modes"] = [...]` as the last key before writing (drop, rabbit_hole: `["one_flag"]`; skatepark, slice_valley, tutorial: `["two_flag"]`), then regenerate. The committed JSON gains the key as its last top-level entry and nothing else changes; the `--check` tests prove this for rabbit_hole and tutorial.
- Converters: append `"modes": ["two_flag"]` as the last key of the manifest dict they build.
- Hand-edited and converted manifests (the 23 classic rows): append the key as the last top-level entry. Use a one-off `json.load`, add the key, then `json.dump(indent=2)` + `"\n"`; this is the format `--rezone` and `widen_spawn_zones.py` write, so only one line pair changes.

### Public API sketch

```cpp
// src/unbound/world/map_flag_modes.hpp
#pragma once
#include <cstdint>
#include <optional>

namespace unbound {

/// \brief The flag layouts a map offers to modes: `one_flag`, a single team-0 (MERC) flag
///   (the rabbit and ftdm presets); `two_flag`, one flag per team 1 and 2 (ctf). Both false: no
///   flag mode. Authored as the manifest's "modes" list ("one_flag", "two_flag").
/// \detail The bake guarantees that a set `one_flag` comes with a team-0 flag stand and a set
///   `two_flag` with a team-1 and a team-2 flag stand; a stand alone does not set a mode.
struct MapFlagModes {
    bool one_flag = false;
    bool two_flag = false;
    [[nodiscard]] bool operator==(MapFlagModes const&) const = default;
};

/// \brief The file byte of `modes`: bit 0 one_flag, bit 1 two_flag, other bits 0. Pure.
[[nodiscard]] constexpr std::uint8_t flagModesByte(MapFlagModes modes);

/// \brief The modes `byte` encodes, or nullopt when any bit above bit 1 is set. Pure.
/// \detail flagModesFromByte(flagModesByte(m)) == m for all four values of m.
[[nodiscard]] constexpr std::optional<MapFlagModes> flagModesFromByte(std::uint8_t byte);

}  // namespace unbound
```

Doxygen additions on existing functions (the tester pins these):
- `loadMap`: "Throws when the flag-modes byte has a bit above bit 1 set: message contains "unknown flag modes"." `saveMap`/`loadMap` round-trip `flag_modes`.
- `parseManifest`: the `"modes"` grammar and the three error messages above, verbatim.
- `serializeManifest`: "Writes "modes" only when a mode is set, one_flag before two_flag; `parseManifest(serializeManifest(spec)).flag_modes == spec.flag_modes`."
- `bakeMap`: the copy and the two validation messages above, verbatim, checked after the objective play-bounds check.
- `exportMap`: "The written manifest's "modes" equals `map.flag_modes`."

### Blast radius

- `//src/unbound/world:map_data`: 794 reverse dependencies (`bazel query 'rdeps(//..., //src/unbound/world:map_data)' | wc -l`). Adding the field and the include is step 1, alone, with no other edit. Its only content change is one member with a default, so it is API-stable.
- `//src/unbound/world:map_compile_lib`: 232.
- New `:map_flag_modes`: 0 before this plan.
- Code files: `map_flag_modes.hpp` (new), `world/BUILD.bazel`, `map_data.hpp`, `map_data.cpp`, `map_compile_lib.hpp`, `map_compile_lib.cpp`; Python: 5 generators, 3 converters; data: 28 manifests. One C++ module (`world`) plus `maps`. About 70 coder turns.

### Derived data

- Every baked map: rebuilt (layout change). Developer copies in `maps/` are stale until `cp -f bazel-bin/maps/*.ubdmap maps/`; a stale copy fails to load (ISSUE 26-09-06-00 describes how that failure looks).
- Snapshot, wire, kernel: unchanged (`flag_modes` never enters `WorldState`).
- `ClassicPairTest` (`world/classic_maps_test.cc`): a default and its classic both declare `["two_flag"]`.

## Acceptance criteria

- Step 1's commit changes only `map_flag_modes.hpp`, `world/BUILD.bazel` and `map_data.hpp`.
- `loadMap` of each baked map gives `flag_modes` per the data table: `{false, true}` for every two_flag row (including `katabatic_t2`), `{true, false}` for `ubd_drop` and `ubd_rabbit_hole`, and `{false, false}` for `ubd_cave` and every `ubdev_` map.
- The rabbit_hole and tutorial `--check` py_tests pass; for drop, skatepark and slice_valley, the commit message states that rerunning the generator reproduced the committed files.
- A manifest with `"modes": ["two_flag"]` and only a team-0 stand fails the bake with `bake: modes two_flag needs a team-1 and a team-2 flag stand`.
- Each converter's manifest dict ends with `"modes": ["two_flag"]`, and the converter tests stay green.
- The merge gate scripts are green.

## Test contract

- `flagModesByte` / `flagModesFromByte`: all four values round-trip; bytes 4, 8 and 255 give nullopt; byte 3 gives both set.
- `parseManifest` `"modes"`:
  - absent → none;
  - `[]` → none;
  - `["one_flag"]`, `["two_flag"]`, `["two_flag","one_flag"]` → the flags;
  - `"one_flag"` (not an array) → the array error;
  - `["three_flag"]` and `[1]` → the unknown error;
  - `["one_flag","one_flag"]` → the duplicate error.
- `serializeManifest`: none writes no `"modes"` key; both writes `["one_flag","two_flag"]`; the round trip is equal for all four values.
- `bakeMap`:
  - one_flag with a team-0 stand bakes;
  - one_flag with only team-1/2 stands fails with the one_flag message;
  - two_flag with team 1 and 2 bakes;
  - two_flag with only a team-1 stand fails;
  - a stand with no modes bakes with none.
- `saveMap`/`loadMap` round trip for each value. A file whose flag-modes byte is patched to 0x04 throws, containing "unknown flag modes"; build it by saving, then flipping byte 8 in a temp copy.
- `exportMap`: modes survive export → parse.
- Smoke: load the baked `ubd_drop`, `raindance_ta`, `katabatic_t2`, `ubd_tutorial` and `ubd_cave` from runfiles and assert their `flag_modes` per the table.
- Do not test: the byte offset beyond "the byte after the magic" (that is internal; the patched-file test uses offset 8 because the header documents it), or JSON whitespace.

## Playtest steps

None: no visible change.

## Sequencing

1. `map_flag_modes.hpp` + `:map_flag_modes` target; `GameMap::flag_modes` + include + dep. Build `//...`.
2. `map_data.cpp` layout byte (save + load + comment). Build, then run `bazel test //src/unbound/world/...`.
3. `map_compile_lib`: spec field, parse, serialize, bake copy + validation, exportMap. Build.
4. Data: generators (rerun), converters, 23 classic manifests. `bazel test //...` and `//:smoke`.

Runs after `PLAN-map-rename-ubd` (it uses the new stems) and after `PLAN-spawn-zone-widen` (same manifests). `PLAN-flag-mode-gate` follows.

## Out of scope / follow-ups

- List each map's modes in `/list maps` and the host tab's map dropdown.
- A mode picker in the map editor.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\detail` where needed; the Doxygen additions to existing functions are given verbatim.
- [x] Every number has a source (the data table from the developer and the existing stands; rdeps counts).
- [x] Current-state claims cited from `map_data.hpp/.cpp`, `map_compile_lib.hpp/.cpp`, the generators, the converters, `model.js`.
- [x] No geometry premise; the stand inventory comes from probe spawn-widen-1 plus grep.
- [x] No playtest; no issue IDs other than 26-09-06-00, which exists.
- [x] New edge `:map_data -> :map_flag_modes` (inside `world`, a leaf with no deps).
- [x] Shared-header edit is step 1 on its own.
- [x] No simulation change.
- [x] Criteria and test contract cover every "In" line.
- [x] Open questions empty.
