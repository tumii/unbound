# PLAN-map-callouts: named map areas for location callouts

Status: ready
Pair: low
Backlog source: docs/backlog/spotting-and-roles.md ("Where: NW, N, NE, W, Center, E, SW, S, E (written out) -> for now we only have 9 quadrants on each map, but it should be extendable to maps defining regions (west aqueduct, north hill, ...) in a follow up => we should already just add this to the map and default it to the nine regions (if no region is specified)")
Concept sources: none directly (the backlog draft is the source); guidance/unbound - gametypes.csv row "routes" (sight-blocking map design that spotting serves).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Series: plan 1 of the spotting-and-roles series. The others: PLAN-player-role-type, PLAN-role-pick-server, PLAN-role-pick-funnel, PLAN-role-scoreboard, PLAN-spot-callout-chat (reads `calloutAt` from this plan), PLAN-role-scoring. This plan has no dependency on the others and can run in parallel with PLAN-player-role-type and PLAN-role-pick-server (disjoint files).

## Goal

The spot chat line ("Spotted low Heavy On Flag North") has to say where an enemy is. This plan gives every map a place-name lookup: a map may author named areas (`callouts`) in its manifest; where it authors none, a point takes the name of its compass ninth of the play area ("North West" ... "South East"). Only the lookup and the map format change here; no map authors callouts yet.

## Scope

- In: `MapCallout` data (name + plan-view polygon) on `GameMap`; `.fpsmap` save/load; manifest key `callouts` (parse, bake validation, orientation transform, serialize, export); the lookup `calloutAt` with the nine default cells; the README manifest line.
- Out: authoring callouts on any shipped map; a callout editor in `maps/tools/editor` (it already keeps unknown top-level keys verbatim: `maps/tools/editor/model.js:395,431,532`, so authored `callouts` survive an editor save); drawing callouts anywhere (minimap, spawn screen); vertical (z-span) callouts; the spot chat itself (PLAN-spot-callout-chat).

## Current state

- `src/unbound/world/map_data.hpp:91` `struct GameMap`: layers, structures, regions, spawn zones, zones, objectives, `signs` (`map_sign.hpp`, a data header in the `:map_data` target's `hdrs`), `terrain_paints` (`terrain_paint.hpp`, its own header-only target `:terrain_paint`).
- `src/unbound/world/map_data.cpp:349-385` `saveMap` writes signs, then terrain paints, then the skybox; `loadMap` reads them in the same order (`:666` signs, `:703` paints). The format is unversioned (`map_data.cpp:94`, GUIDELINES "On-disk formats are unversioned in dev"): no version word, no back-compat reader.
- `src/unbound/world/map_compile_lib.hpp`: `ManifestSpec` (`:158` `signs`, `:159` `terrain_paints`), `parseManifest` (the `terrain_paints` parse at `map_compile_lib.cpp:575` `parseTerrainPaint` is the pattern: exact key set, `points_mm` as `[x, y]` pairs, failures `manifest.terrain_paints[<i>]: <reason>`), `bakeMap` (copies signs/paints onto the map, validated before `transformMapOrientation`), `transformMapOrientation` (`map_compile_lib.hpp:388`: paints' vertices move like points, order kept), `serializeManifest` (`:758`), `exportMap` (`:788`).
- `src/unbound/world/play_bounds.hpp`: `PlayBoundsMm`, `boundsAabb` (`:76`: a circle's enclosing rectangle), `effectivePlayBounds(map)` (`map_data.hpp:144`: `play_bounds` or the map extent).
- Orientation: world +y is north and +x east; every overview draws north-up (`overview/overview.hpp:91`, `render/minimap_layout.hpp:90`). The README's orientation rule bakes team 1 south and team 2 north (`maps/tools/README.md:38`).
- Maps are baked by genrules running `//src/unbound/world:map_compile` (`maps/BUILD.bazel:17`); `maps/*.fpsmap` copies are gitignored (`.gitignore:102`) and a stale copy fails to load (ISSUE 26-09-06-00, not touched here).

## Design

Module: `world` only (plus `maps/tools/README.md`). No new package edge.

- New header-only target `//src/unbound/world:map_callout` (`map_callout.hpp`, no deps): the data. `:map_data` gains it as a dep; `map_data.hpp` includes it.
- `GameMap::callouts` (after `terrain_paints`): `std::vector<MapCallout>`, manifest order. Render and sim never read it.
- File format: after the terrain paints, before the skybox: `u32` callout count; per callout `u32` name byte count, the name bytes, `u32` vertex count, per vertex `x_mm`, `y_mm` (`double` each, `writeRaw`). `loadMap` throws `std::runtime_error` ("LoadMap: bad callout in <path>") when a name count exceeds `k_max_callout_name_bytes` or a vertex count exceeds `k_max_callout_vertices`, so a garbage count never allocates.
- Manifest: optional top-level `"callouts"`: `[{"name": "West Aqueduct", "points_mm": [[x, y], ...]}, ...]`. Never mirror-expanded (a name cannot be mirrored), no extent check (an area may reach past the map, like a paint), moved by `flip_x`/`rotate_quarter_turns` like paint vertices.
- New target `//src/unbound/world:callout_area` (`callout_area.hpp`/`.cpp`, deps `:map_data`, `:map_callout`): the lookup. `world -> world` only.

Numbers (engineering choices, stated here, live in `map_callout.hpp`):
- `k_max_callout_name_bytes = 32`: the longest spot line is "Spotted " (8) + "ludicrously fast " (17) + "very low " (9) + "Medium " (7) + "On Flag " (8) + name (32) = 81 bytes, under `k_max_chat_text_bytes` 128 (`world/chat.hpp`).
- `k_min_callout_vertices = 3` (a polygon), `k_max_callout_vertices = 64` (a hand-authored area; also the load guard).

### Public API sketch

```cpp
// src/unbound/world/map_callout.hpp  (target :map_callout, header-only, no deps)

/// \brief One outline vertex of a callout area: world plan view, millimetres.
struct CalloutVertex {
    double x_mm = 0.0;
    double y_mm = 0.0;
    friend bool operator==(CalloutVertex const&, CalloutVertex const&) = default;
};

/// \brief A named plan-view area a map authors for location callouts (e.g. "West Aqueduct").
/// \detail `outline` is a closed polygon (the last vertex joins the first), inside by the
///   even-odd rule; plan view only (no z). A baked map's callouts satisfy: `name` is 1 to
///   k_max_callout_name_bytes bytes of printable ASCII (0x20..0x7E), names are distinct, and
///   `outline` holds k_min_callout_vertices to k_max_callout_vertices vertices (bakeMap rejects
///   anything else). Never read by the sim or render. Equality compares every field.
struct MapCallout {
    std::string name;
    std::vector<CalloutVertex> outline;
    friend bool operator==(MapCallout const&, MapCallout const&) = default;
};

inline constexpr std::size_t k_max_callout_name_bytes = 32;
inline constexpr std::size_t k_min_callout_vertices = 3;
inline constexpr std::size_t k_max_callout_vertices = 64;
```

```cpp
// src/unbound/world/map_data.hpp, in GameMap after terrain_paints
    // Named callout areas in manifest order (world/map_callout.hpp); empty = the nine default
    // compass cells (world/callout_area.hpp). Never read by the sim or render.
    std::vector<MapCallout> callouts;
```

`saveMap`'s Doxygen gains: "so does every MapCallout field (callouts follow the terrain paints)". `loadMap`'s gains: "Throws when a callout's name count exceeds k_max_callout_name_bytes or its vertex count exceeds k_max_callout_vertices."

`map_compile_lib.hpp` Doxygen additions (each sits beside the existing `signs`/`terrain_paints` sentence of the same function):
- `ManifestSpec`: `std::vector<MapCallout> callouts;  // "callouts": manifest order, never mirror-expanded`.
- `parseManifest`: "An optional top-level "callouts" array (else `manifest.callouts must be an array`) fills `spec.callouts` in order. Each entry is an object with exactly the keys "name" (a string) and "points_mm" (`[x, y]` pairs) and no others. Failures, `manifest.callouts[<i>]: <reason>`: "expected an object", "unknown field \"<key>\"", "name must be a string"; a missing key fails as requireMember does; `manifest.callouts[<i>].points_mm: expected [x, y] pairs` for a non-array or an entry not a two-element array, `... expected a number` for a non-numeric coordinate. Name and vertex-count rules are bakeMap's."
- `bakeMap`: "`map.callouts = spec.callouts` (never mirror-expanded, no extent check), each validated in map order before transformMapOrientation, failing `manifest.callouts[<i>]: <reason>` with the first that applies: "name is empty"; "name holds a character outside printable ASCII"; "name is longer than 32 bytes"; "needs at least 3 points"; "has more than 64 points"; "duplicate name \"<name>\"" (byte-equal to an earlier entry's name). The numbers are spelled from the constants."
- `transformMapOrientation`: "callouts (vertices like points, order kept)".
- `serializeManifest`: "A non-empty `spec.callouts` writes `"callouts"`: per callout `"name"` and `"points_mm"`, so `parseManifest(serializeManifest(spec))` keeps them equal."
- `exportMap`: "Callouts export 1:1 in map order (serializeManifest's rule); re-baking the export gives back equal callouts."

```cpp
// src/unbound/world/callout_area.hpp  (target :callout_area)

/// \brief The nine default callout names by cell index (row * 3 + column; row 0 is the southern
///   third, the lowest y; column 0 the western third, the lowest x): "South West", "South",
///   "South East", "West", "Center", "East", "North West", "North", "North East".
inline constexpr std::array<std::string_view, 9> k_default_callout_names{
    "South West", "South", "South East", "West", "Center", "East",
    "North West", "North", "North East"};

/// \brief The default cell index (row * 3 + column) of the plan point (x_mm, y_mm) over `bounds`.
/// \detail The cells cut boundsAabb(bounds) into equal thirds per axis. With w = max_x - min_x:
///   column 0 when x_mm < min_x + w / 3, column 1 when x_mm < min_x + 2 * w / 3, else column 2;
///   the row is the same rule on y with h = max_y - min_y (row 0 south). A point on a cut belongs
///   to the higher column or row. A point outside the box falls in the nearest edge cell (x below
///   min_x is column 0, x at or beyond max_x column 2). An axis of zero extent gives column 1
///   (or row 1) for every point. Pure.
[[nodiscard]] std::size_t defaultCalloutCell(PlayBoundsMm const& bounds, double x_mm,
                                             double y_mm);

/// \brief Whether the plan point (x_mm, y_mm) lies inside `callout.outline` by the even-odd rule.
/// \detail An outline of fewer than k_min_callout_vertices vertices contains nothing. A point
///   exactly on an edge or a vertex may go either way. Pure.
[[nodiscard]] bool calloutContains(MapCallout const& callout, double x_mm, double y_mm);

/// \brief The callout name of the plan point (x_mm, y_mm) on `map`.
/// \detail The name of the first callout in `map.callouts` (map order) that contains the point
///   (calloutContains); when none does, and always on a map without callouts,
///   k_default_callout_names[defaultCalloutCell(effectivePlayBounds(map), x_mm, y_mm)]. Plan view:
///   no height is read. The view points into `map.callouts` or the static table and stays valid
///   while `map` lives unchanged. Pure.
[[nodiscard]] std::string_view calloutAt(GameMap const& map, double x_mm, double y_mm);
```

### Blast radius

- `//src/unbound/world:map_data` (`map_data.hpp`): 653 dependents (`bazel query 'rdeps(//..., //src/unbound/world:map_data)' | wc -l`). Touched in step 1 only, by one appended field and one include; no signature changes.
- `//src/unbound/world:map_compile_lib`: 147 dependents (the bake tools and every baked map genrule).
- `:map_callout`, `:callout_area`: new, 0 dependents.
- Size: 8 files (2 new headers, 1 new `.cpp`, `map_data.hpp/.cpp`, `map_compile_lib.hpp/.cpp`, `BUILD.bazel`) plus `maps/tools/README.md`; one module; about 40 coder turns.

### Derived data

- Every baked `.fpsmap` changes layout: Bazel rebakes them all; a developer's local `maps/*.fpsmap` copies must be re-copied (`bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`), else `loadMap` fails on them (ISSUE 26-09-06-00, unchanged).
- Snapshot version, kernel hash, replays: none (the map file is not on the wire and not in the sim's serialized state).
- No authored manifest changes; shipped maps get the default nine.

## Acceptance criteria

1. `GameMap` has `std::vector<MapCallout> callouts`; `MapCallout`/`CalloutVertex` and the three constants live in `src/unbound/world/map_callout.hpp`, target `//src/unbound/world:map_callout` with no deps.
2. A `GameMap` with callouts round-trips through `saveMap`/`loadMap` equal (`map_data_test` style).
3. `parseManifest` fills `spec.callouts` from a `"callouts"` array and fails with each listed message; `bakeMap` copies them and fails with each listed message, the first that applies.
4. `transformMapOrientation` moves callout vertices like points, order kept, for `flip_x` and each quarter turn.
5. `parseManifest(serializeManifest(spec)).callouts == spec.callouts`; `exportMap` then a re-bake gives equal callouts.
6. `calloutAt`, `defaultCalloutCell`, `calloutContains` behave per their Doxygen for rectangle and circle play bounds and with and without authored callouts.
7. `maps/tools/README.md` has a `callouts` bullet beside `terrain_paints` stating: name rules (1..32 printable ASCII bytes, distinct), at least 3 and at most 64 `points_mm`, even-odd inside, first listed wins where areas overlap, never mirror-expanded, moved by `flip_x`/`rotate_quarter_turns`, and that a point in no area takes its compass ninth of the play bounds ("North West" ... "Center" ... "South East").
8. `bazel build //...` and `tools/run_tests.sh` pass; every shipped map still bakes.

## Test contract

- `defaultCalloutCell` (rectangle bounds, e.g. x and y in [-1500, 1500] mm, cuts at -500 and 500):
  - each of the nine cells from a point well inside it; the index order matches `k_default_callout_names` (south-west 0, north-east 8).
  - cut boundaries one unit either side: x = -501 -> column 0, x = -500 -> column 1, x = 499 -> column 1, x = 500 -> column 2; the same on y for rows.
  - outside the box: x below min_x -> column 0, x above max_x -> column 2; same for y.
  - zero-width axis (min_x == max_x): column 1 for any x.
  - circle bounds: the cells cut its enclosing square (`boundsAabb`), e.g. centre (1000, 0) radius 1500 cuts x at 500 and 1500.
- `calloutContains`: a convex outline (inside / outside points), a concave outline (a point in the notch is outside), a self-overlapping outline (even-odd: a doubly covered point is outside), an outline of 2 vertices contains nothing. Do not test points exactly on an edge.
- `calloutAt`: a map without callouts returns the default name for each cell; a map with one callout returns its name inside it and the default name outside it; two overlapping callouts return the earlier one in the overlap; returned names compare equal to the authored strings.
- `parseManifest` / `bakeMap`: each listed failure message once (unknown key, non-string name, bad pair, empty name, non-printable byte, 33-byte name, 2 points, 65 points, duplicate name); a valid entry with exactly 32 bytes, 3 points and 64 points passes.
- Orientation: a callout under `flip_x` and under each `rotate_quarter_turns` has its vertices moved like `rotatePointQuarterTurns`/the flip moves a point.
- `saveMap`/`loadMap` and `serializeManifest`/`exportMap` round trips as in the criteria.
- Smoke: bake a manifest with one authored callout through `bakeMap`, save, load, and ask `calloutAt` for a point inside it (its name) and a point in the far north-east corner outside it ("North East").
- Do not test: the constants' values beyond the boundary cases above, the exact byte layout of the file.

## Playtest steps

None: nothing is drawn or said yet. PLAN-spot-callout-chat's playtest step checks the names in play.

## Sequencing

1. `map_callout.hpp` + its BUILD target; `:map_data` dep; `GameMap::callouts`; `saveMap`/`loadMap` and their Doxygen. Builds alone (rebuilds the 653 dependents once).
2. `map_compile_lib.hpp/.cpp`: `ManifestSpec::callouts`, parse, bake validation, transform, serialize, export, Doxygen; `maps/tools/README.md`. Builds on step 1.
3. `callout_area.hpp/.cpp` + BUILD target `:callout_area`. Builds on step 1; independent of step 2.

Runs in parallel with PLAN-player-role-type and PLAN-role-pick-server (no shared files).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none (thirds of a box, a polygon test).
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (nothing in the sim changes).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
