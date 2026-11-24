# PLAN-unstructured-data: capsule primitive, unstructured surface and map features (data, file, world geometry)

Status: ready
Pair: normal
Backlog source: none (the developer's draft, given in the planning session, quoted below)
Concept sources: none. No `guidance/` row covers natural terrain; no deviation or under-playtest file touches structures.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Draft (verbatim):

> add new type of map entities (next to terrain and structures): unstructured terrain.
> this encompasses rocks, cliffs, trees etc.
> they shall be able to be composed from blocks like structured terrain but usually get a mesh to make them visually more pleasing. Also, you cannot attach to them.
> We start with rocks, that default to capsule shapes, but may be tilted in a direction. next are cliffs, basically unstructured walls that are modelled as walls (with round corners) from a collision perspective, but are not skiable, though you may stand and ski on unstructured terrain, if it is horizontal and large enough.
> add a small dev test map with some rocks, tilted and not and a mini stonehenge and a cliff and a glowing crystal, tilted on the side on the cliff as mvp.

Decisions taken with the developer for the whole series:
- An unstructured piece is built from structure primitives tagged `StructureSurface::k_unstructured`, grouped into a `MapFeature` (a run of `GameMap::structures`) that render draws as one procedural mesh.
- Rocks and crystals are a new primitive `StructureKind::k_capsule` (centre, radius, half length, yaw, pitch).
- A cliff is a plan-view stadium polyline (points, half width, bottom and top z), baked into yawed boxes plus vertical round caps (frusta with equal radii). It needs no new collision kind.
- Bodies stand and ski on unstructured surfaces as on any structure. The only sim rule is that a lock (attach) never opens on an unstructured face.
- Meshes are procedural (collision shape plus seeded noise, bounded to a few cm). There is no asset pipeline.
- The crystal juts from the cliff side, tilted. It glows (emissive plus bloom) and casts a static local light in its colour.

This plan is part 1 of that series (see "Out of scope / follow-ups"). It holds every edit to the two headers half the tree includes (`structure_primitive.hpp`, `map_data.hpp`), so the later parts work inside module leaves.

## Goal

The map data can hold unstructured terrain. It gets a capsule primitive, a per-primitive surface tag and a list of features that group primitives for drawing. All of it round-trips through `.fpsmap`, and the world package's closed-form geometry (axes, bounding sphere, footprint, bounds, containment, mirroring) knows the capsule exactly. This is the base the collision, drawing, authoring and mesh plans build on (TARGET.md roadmap item 5, "primitive structures beyond the heightmap").

## Scope

- In:
  - `StructureKind::k_capsule = 6` and its field contract.
  - `enum class StructureSurface { k_structured = 0, k_unstructured = 1 }` and `StructurePrimitive::surface` (default `k_structured`).
  - New leaf `src/unbound/world/map_feature.hpp` (`FeatureLook`, `MapFeature`), `GameMap::features`, and `mapFeaturesError`.
  - `.fpsmap` layout: a surface byte per structure and a feature block, with validation in `loadMap`.
  - Capsule cases in `structureAxes`, `boundingSphere`, `structureFootprint`, `structureBounds`, `structureContainsPoint` and `flipLocalY`/`reflectStructureX`/`reflectStructureY`.
- Out (later plans of the series; the coder must not touch these):
  - Body, round, grapple and rope contact with capsules: `physics/collision.cpp`, `physics/grapple_step.cpp`, `kinematics/rope.cpp`.
  - The no-lock rule on unstructured faces.
  - Spawn heights, column span and 2D slice (`world/spawn_surface.cpp`, `world/structure_section.cpp`, `render/renderer.cpp`).
  - The 3D structure mesh (`render/structure_mesh.cpp`).
  - Manifest keys, bake and export (`world/map_compile_lib.cpp`), the dev map, the editor.
  - Procedural meshes, glow and light.

  The build warns `enumeration value 'k_capsule' not handled in switch` at those sites (no `-Werror` in `.bazelrc`). The warnings are expected and stay until their plan lands. Do not add placeholder cases.

## Current state

- `unbound/structure/structure_primitive.hpp` (`//unbound/structure:structure_primitive`, 799 of 1600 targets depend on it):
  - `StructureKind` holds `k_box = 0` … `k_bend = 5` (comment: "A closed set …, Serialized as the record's leading tag byte").
  - `pitch_rad`/`roll_rad` are "Box and wedge only (every other kind ignores both)".
  - `radius_mm` and `half_z_mm` are shared fields documented per kind. `style` is the last field.
  - Struct initialisers in the tree use designated initialisers (`StructurePrimitive{.kind = …}`), so a new member does not break them.
- `src/unbound/world/structure_frame.cpp`:
  - `takesTilt` (box or wedge) gates both `pitch` and `roll` in `structureAxes`.
  - `structureTilted` is `takesTilt && (pitch != 0 || roll != 0)`.
  - `structureCorners` returns no corners for other kinds.
- `src/unbound/world/map_data.hpp` (`:map_data`, 769 dependents): `GameMap` holds `structures`, …, `callouts`, `structure_grid`. Leaf data headers such as `map_callout.hpp` are their own targets (`:map_callout`, no deps) that `map_data.hpp` includes.
- `src/unbound/world/map_data.cpp`:
  - The layout comment (lines 20–80) is stale for structures: it lists "10x double center_x/y/z, yaw, half_x/y/z, radius, sweep, length", but `saveMap` writes pitch and roll after yaw (lines 224–268).
  - `loadMap` casts the kind byte without a check (line 527).
  - Callouts are the last record list (lines 397–410 write, 761–783 read), followed by the skybox.
  - `loadMap` ends with `map.structure_grid = buildStructureGrid(map.structures)` (line 808), whose boxes come from `boundingSphere` (`world/structure_sphere.cpp`).
  - No other code reads or writes `.fpsmap` bytes (`grep UNBNDMAP` finds only `map_data.cpp`).
- Per-kind switches in `world`, all handled here:
  - `structure_sphere.cpp:11`
  - `structure_bounds.cpp:19` (`halfHeightMm`; x and y come from `structureFootprint`)
  - `structure_footprint.cpp:128` (tilted box or wedge via `tiltedFootprint`, else a switch over `rotatedRect`, whose corner order is (max x, max y), (min x, max y), (min x, min y), (max x, min y) in the yaw frame)
  - `structure_contains.cpp:160`
  - `structure_reflect.cpp:9` (`flipLocalY`; wedge, frustum and sphere only negate `grid_offset_y_mm`)
- Consumers that become capsule-correct through this plan with no edit:
  - The structure grid (`buildStructureGrid` over `boundingSphere`).
  - `world/jet_clearance.cpp` (`structureContainsPoint`, and through it vision rays).
  - Overview footprints (`structureFootprint`).
- Kernel identity scenarios build their maps in C++ (`physics/kernel_identity_test.cc` `makeScenarioMap`, `makeSkiLockMap`) and contain no capsule. The hashes do not move.
- Issues: `low-26-07-20-01-structure-primitive-extensions.md` (b) asks for prefabs. Features are not prefabs, so it stays open, untouched. `low-26-09-06-00-stale-fpsmap-load-failure.md` stays open; the new count guard does not close it.

## Design

Modules: `//unbound/structure` (one header) and `src/unbound/world` (one new leaf, `map_data`, six geometry pairs). There are no new package edges: `world -> structure` exists, and `:map_feature` has no deps.

### Capsule geometry (the one definition every later plan uses)

With `cy, sy = cos, sin(yaw_rad)` and `cp, sp = cos, sin(pitch_rad)`:
- Axis `a = structureAxes(s).z = (cy·sp, sy·sp, cp)`. `roll_rad` is never read.
- End centres are `P± = centre ± half_z_mm · a`. The solid is every point within `radius_mm` of the segment `[P−, P+]`.
- A positive pitch leans the upper end toward the yaw direction. `pitch = 0` is upright, `±pi/2` is lying.
- `half_z_mm = 0` is the sphere of `radius_mm`.
- A baked capsule has `radius_mm > 0` and `half_z_mm >= 0`. The authoring plan's bake enforces it; the functions here take any finite values.
- Derived extents (used below): plan reach along the yaw direction `ex = half_z·|sp| + radius`, across `ey = radius`; vertical half extent `ez = half_z·|cp| + radius`.

### Files

1. `unbound/structure/structure_primitive.hpp`:
   - Add `k_capsule = 6` to `StructureKind`, extend the closed-set sentence ("…, pipe corners/bowls and capsules (rocks, crystals)").
   - Add `StructureSurface` above `StructurePrimitive`.
   - Add the `surface` member directly after `kind`.
   - Extend the field comments: `pitch_rad` read by box, wedge and capsule, `roll_rad` by box and wedge only; `radius_mm` (capsule radius); `half_z_mm` (capsule half axis length).
2. `src/unbound/world/map_feature.hpp` (new, target `:map_feature`, `hdrs` only, no deps, `visibility = ["//visibility:public"]`, BUILD comment "Unstructured terrain features: the look and the run of structures each one draws as.").
3. `src/unbound/world/BUILD.bazel`: the new target, and `":map_feature"` in `:map_data`'s deps.
4. `src/unbound/world/map_data.hpp`:
   - Include `map_feature.hpp`.
   - Add `std::vector<MapFeature> features;` after `callouts`, with its comment.
   - Declare `mapFeaturesError`, include `<optional>` and `<string>` (both already included).
   - Extend the `saveMap`/`loadMap` Doxygen.
5. `src/unbound/world/map_data.cpp`:
   - Layout comment: per structure `uint8 kind`, `uint8 surface`, "12x double center_x/y/z, yaw, pitch, roll, half_x/y/z, radius, sweep, length", …; after the callouts `uint32 feature_count`, per feature `uint8 look, uint32 first_structure, uint32 structure_count, uint32 seed`; then the skybox.
   - `saveMap` writes the surface byte right after the kind byte and the feature block right after the callouts.
   - `loadMap` reads them in the same places and throws as documented (checks at read time; `mapFeaturesError` after the feature block). The `feature_count > structure_count` guard runs before any resize.
   - Define `mapFeaturesError`.
6. `src/unbound/world/structure_frame.hpp/.cpp`:
   - `structureAxes` reads `pitch_rad` for box, wedge and capsule, `roll_rad` for box and wedge (a second predicate beside `takesTilt`).
   - `structureTilted` and `structureCorners` are unchanged. Their docs name the capsule among the kinds that are never tilted and have no corners.
7. `src/unbound/world/structure_sphere.hpp/.cpp`: capsule `reach = half_z_mm + radius_mm`.
8. `src/unbound/world/structure_footprint.hpp/.cpp`: capsule `rotatedRect(center_x, center_y, ex, ey, yaw_rad)`, `top_z_mm = center_z_mm + ez`.
9. `src/unbound/world/structure_bounds.hpp/.cpp`: capsule `halfHeightMm = ez`. x and y follow from the footprint as for every kind.
10. `src/unbound/world/structure_contains.hpp/.cpp`: capsule case. The distance from the point to `[P−, P+]` is `<= radius_mm`. Clamp the projection parameter to `[−half_z, +half_z]`. Do not use the yaw-only `toLocal`.
11. `src/unbound/world/structure_reflect.hpp/.cpp`: `k_capsule` joins the wedge/frustum/sphere group (negates `grid_offset_y_mm` only). `reflectStructureX`/`Y` need no change. With `yaw -> pi - yaw` and pitch kept, the axis `(cy·sp, sy·sp, cp)` becomes `(−cy·sp, sy·sp, cp)`, its mirror in x. Likewise for y.

Format: `.fpsmap` stays unversioned (GUIDELINES "On-disk formats are unversioned in dev"). Every map is a build product and rebakes; there are no back-compat readers. There are no wire, snapshot, replay, config or key changes.

### Public API sketch

```cpp
// unbound/structure/structure_primitive.hpp
enum class StructureKind : std::uint8_t {
    // k_box … k_bend unchanged
    k_capsule = 6,  ///< Capsule: every point within radius_mm of the segment from
                    ///< centre - half_z_mm * a to centre + half_z_mm * a, where
                    ///< a = (cos(yaw_rad) sin(pitch_rad), sin(yaw_rad) sin(pitch_rad), cos(pitch_rad))
                    ///< is structureAxes(s).z (world/structure_frame.hpp): pitch_rad 0 stands it
                    ///< upright, a positive pitch_rad leans its upper end toward the yaw direction.
                    ///< Ignores roll_rad. half_z_mm 0 is the sphere of radius_mm. A baked capsule
                    ///< has radius_mm > 0 and half_z_mm >= 0.
};

/// \brief Whether a structure is built (a structure) or natural terrain (unstructured: rocks,
///   cliffs, crystals).
/// \detail Serialized as one byte after the kind. Every kind takes either value; deployable solids
///   are k_structured. In a loaded map the unstructured structures are exactly the runs
///   GameMap::features names (mapFeaturesError, world/map_data.hpp).
enum class StructureSurface : std::uint8_t {
    k_structured = 0,    ///< A built structure.
    k_unstructured = 1,  ///< Natural terrain, part of one MapFeature.
};

struct StructurePrimitive {
    StructureKind kind = StructureKind::k_box;
    // Built structure or natural terrain; read the same way for every kind.
    StructureSurface surface = StructureSurface::k_structured;
    // … every other member unchanged in order and default
};
```

```cpp
// src/unbound/world/map_feature.hpp
/// \brief The surface family a renderer draws an unstructured feature as.
/// \detail Serialized as one byte in the feature record.
enum class FeatureLook : std::uint8_t {
    k_rock = 0,     ///< Rocks and standing stones.
    k_cliff = 1,    ///< Cliffs.
    k_crystal = 2,  ///< Crystals.
};

/// \brief One piece of unstructured terrain (a rock, a cliff, a standing stone, a crystal): a run
///   of GameMap::structures drawn as one shape.
/// \detail The run is structures [first_structure, first_structure + structure_count). Its
///   primitives are the piece's solid and the shape its drawn surface follows; `seed` varies that
///   surface between pieces. `look` and `seed` are render data. A loaded map's features satisfy
///   mapFeaturesError (world/map_data.hpp). Equality compares every field.
struct MapFeature {
    FeatureLook look = FeatureLook::k_rock;
    std::uint32_t first_structure = 0;
    std::uint32_t structure_count = 0;
    std::uint32_t seed = 0;

    /// \brief Field-wise equality.
    friend bool operator==(MapFeature const&, MapFeature const&) = default;
};
```

```cpp
// src/unbound/world/map_data.hpp, in GameMap after `callouts`:
    // Unstructured terrain pieces in bake order (world/map_feature.hpp), each a run of
    // `structures`; the structures inside the runs, and only those, have surface k_unstructured
    // (mapFeaturesError). Empty when the map has none.
    std::vector<MapFeature> features;

/// \brief Why `map.features` and the structures' surfaces disagree; std::nullopt when they agree.
/// \detail With n = map.structures.size(), they agree when all four rules hold:
///   1. every feature has structure_count >= 1 and first_structure + structure_count <= n (the sum
///      taken in 64 bits, so first_structure = UINT32_MAX with structure_count 2 breaks it);
///   2. every feature after the first has first_structure >= the previous feature's
///      first_structure + structure_count: runs ascend and do not overlap (touching runs agree);
///   3. every structure inside a run has surface k_unstructured;
///   4. every structure with surface k_unstructured lies inside a run.
///   Rules 1 and 2 are checked feature by feature in index order, then rules 3 and 4 structure by
///   structure in index order. The first break gives a non-empty message naming the feature or
///   structure index. A map with no features and no unstructured structure agrees. Pure.
[[nodiscard]] std::optional<std::string> mapFeaturesError(GameMap const& map);

/// saveMap \detail additions: every StructurePrimitive field round-trips, `surface` included;
///   every MapFeature field round-trips (the features follow the callouts). Enum fields (kind,
///   surface, look) are written as their byte values and features as they are, so a map with an
///   out-of-range enum value or with features that break mapFeaturesError is written unchecked;
///   loadMap rejects such a file.
/// loadMap \throws additions (std::runtime_error):
///   - a structure kind byte that is no StructureKind: message contains "unknown structure kind";
///   - a structure surface byte that is no StructureSurface: "unknown structure surface";
///   - a feature count greater than the structure count (checked before reading the features):
///     "bad feature";
///   - a feature look byte that is no FeatureLook: "unknown feature look";
///   - mapFeaturesError(map) set once the features are read: "bad feature", followed by that
///     message.
```

```cpp
// src/unbound/world/structure_frame.hpp
/// \brief Whether `s` takes the tilted path: `s.kind` is k_box or k_wedge and `pitch_rad != 0` or
///   `roll_rad != 0`.
/// \detail An arc, bend, frustum, sphere or capsule is never tilted, whatever its pitch_rad and
///   roll_rad hold (a capsule's pitch is read by structureAxes and its own rules, not by the box
///   and wedge path). -0.0 counts as 0. Pure.
[[nodiscard]] bool structureTilted(StructurePrimitive const& s);

/// \brief The local axes of `s` in world coordinates.
/// \detail Box and wedge: R = Rz(yaw_rad) * Ry(pitch_rad) * Rx(roll_rad), the formulas as today.
///   Capsule: the same with roll = 0 whatever roll_rad holds:
///   x = (cy*cp, sy*cp, -sp), y = (-sy, cy, 0), z = (cy*sp, sy*sp, cp); z is the capsule's axis.
///   Every other kind: pitch = roll = 0 as today. Orthonormal and right-handed for any finite
///   angles. Pure.
[[nodiscard]] StructureAxes structureAxes(StructurePrimitive const& s);
// structureCorners: doc adds the capsule to the kinds that return count 0.
```

```cpp
// src/unbound/world/structure_sphere.hpp, boundingSphere \detail adds:
///   capsule: half_z + radius.

// src/unbound/world/structure_footprint.hpp, structureFootprint \detail adds:
///   Capsule: in the yaw frame (rotated by yaw_rad about the centre) the rectangle local x in
///   +-(half_z_mm * |sin(pitch_rad)| + radius_mm), local y in +-radius_mm, corners in the same
///   order as the other kinds; top_z_mm = center_z_mm + half_z_mm * |cos(pitch_rad)| + radius_mm.
///   The quad contains the plan projection of every point of the capsule, every side touches it,
///   and no point of it lies above top_z_mm, which its highest point reaches.

// src/unbound/world/structure_bounds.hpp, structureBounds \detail z list adds:
///   capsule center_z_mm +- (half_z_mm * |cos(pitch_rad)| + radius_mm).

// src/unbound/world/structure_contains.hpp, structureContainsPoint \detail adds:
///   Capsule (k_capsule): the distance from the point to the segment from centre - half_z_mm * a
///   to centre + half_z_mm * a (a = structureAxes(structure).z) is at most radius_mm, surface
///   inclusive; so a capsule with half_z_mm 0 contains exactly what the k_sphere of the same centre
///   and radius contains, and a pitched capsule is the upright one rigidly turned about its centre.

// src/unbound/world/structure_reflect.hpp, flipLocalY \detail: "Wedge, frustum, sphere and
//   capsule are symmetric across their local x-z plane in shape."; reflectStructureX/Y unchanged
//   (their containment relation now covers the capsule).
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `unbound/structure/structure_primitive.hpp` | `//unbound/structure:structure_primitive` | 799 |
| `src/unbound/world/map_data.hpp` | `//src/unbound/world:map_data` | 769 |
| `src/unbound/world/structure_sphere.hpp` | `:structure_sphere` | 772 |
| `src/unbound/world/structure_frame.hpp` | `:structure_frame` | 485 |
| `src/unbound/world/structure_footprint.hpp` | `:structure_footprint` | 453 |
| `src/unbound/world/structure_contains.hpp` | `:structure_contains` | 358 |
| `src/unbound/world/structure_bounds.hpp` | `:structure_bounds` | 334 |
| `src/unbound/world/structure_reflect.hpp` | `:structure_reflect` | 223 |
| `src/unbound/world/map_feature.hpp` (new) | `:map_feature` | as `:map_data` |

(1600 targets in `//...`.) Every dependent set is a subset of `structure_primitive`'s 799, because all of these targets depend on it. So the plan costs one rebuild of half the tree, and only if step 1 carries every header edit. Steps 2–4 change `.cpp` files only (recompile one object, relink and rerun dependents).

Size: 17 files, which is over the dozen. That is deliberate. Seven `.hpp`/`.cpp` pairs each take a doc sentence and a case of at most about 15 lines. Moving the six geometry pairs to a plan of their own would pay a second ~800-target rebuild for no reduction in risk. Two modules (`structure`, `world`), about 70 coder turns.

### Derived data

- Baked maps: the `.fpsmap` layout changes, so every map rebakes (`bazel build //...` does it).
  - `./play`'s loose copies need `cp -f bazel-bin/maps/*.fpsmap maps/`.
  - Classic pack zips (`//dist:classic_<g>_zip`) built before this change no longer load. They are rebuilt by the packaging run; nothing to do in this plan.
- Kernel hash and ski-lock hash: unchanged (C++-built scenario maps, no capsule, `surface` default). `kernel_identity_test` must pass unedited.
- Snapshot version, replay version: unchanged (map data is not in snapshots or replays).
- STATUS version block: unchanged.
- Hold tables, layouts, relation tests: none touched.

## Acceptance criteria

1. `structure_primitive.hpp` declares `StructureKind::k_capsule = 6`, `StructureSurface {k_structured = 0, k_unstructured = 1}`, and `StructurePrimitive::surface` defaulting to `k_structured`, directly after `kind`. No other member changes order or default.
2. `src/unbound/world/map_feature.hpp` declares `FeatureLook {k_rock = 0, k_cliff = 1, k_crystal = 2}` and `MapFeature` with defaulted `operator==`. Its target `:map_feature` has no deps, and `:map_data` depends on it.
3. `GameMap::features` exists. `saveMap`→`loadMap` returns every capsule field the capsule reads, `surface` (both values), and every `MapFeature` field (all three looks, seed `0` and `UINT32_MAX`) unchanged (`map_data_test`).
4. `loadMap` throws with the documented substring for each of the five rejection classes (`map_data_test`).
5. `mapFeaturesError` returns `std::nullopt` exactly for maps meeting rules 1–4, and a non-empty message for each broken rule (`map_data_test` or a new `map_features_test`).
6. `structureAxes` returns the documented capsule axes, independent of `roll_rad`. `structureTilted` is false for every capsule.
7. `boundingSphere`, `structureFootprint`, `structureBounds` and `structureContainsPoint` follow the capsule rules above. Their relation tests (every contained point inside the sphere, footprint and bounds) hold for upright, pitched (both signs), lying and `half_z_mm = 0` capsules at several yaws.
8. `reflectStructureX`/`reflectStructureY` keep the documented containment relation for pitched capsules. `flipLocalY` changes only `grid_offset_y_mm` of a capsule.
9. No pre-existing test expectation is edited. `kernel_identity_test` passes unchanged.
10. No file listed under "Out" is changed. `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`mapFeaturesError` (pure, `map_data.hpp`):
- Agree:
  - no features and no unstructured structure;
  - one feature covering every structure;
  - two touching runs (`first_structure` of the second = end of the first);
  - runs with structured structures before, between and after them.
- Break, one map per rule:
  - `structure_count = 0`;
  - run end `= n + 1` (one past);
  - `first_structure = UINT32_MAX, structure_count = 2` (overflow);
  - overlapping runs (second starts one inside the first);
  - descending runs (second before the first);
  - a structured structure inside a run;
  - an unstructured structure outside every run.
- Boundary: a run ending exactly at `n` agrees.
- Assert only `has_value()` and a non-empty message, not its wording.

`saveMap`/`loadMap` (`map_data.hpp`), through `TEST_TMPDIR` files as `map_data_test` does today:
- Round trip:
  - a capsule with distinct non-default centre, `radius_mm`, `half_z_mm`, `yaw_rad`, `pitch_rad`, and a non-zero `roll_rad` (kept as written even though the capsule ignores it);
  - `surface` both values;
  - features with all three looks and seeds 0 and `UINT32_MAX`;
  - a map with no features (loads empty).
- Loaded `structure_grid` covers the loaded structures (`structureGridCovers`).
- Rejections, each file written by `saveMap` from an in-memory map:
  - kind `static_cast<StructureKind>(7)` gives "unknown structure kind";
  - surface `static_cast<StructureSurface>(2)` gives "unknown structure surface";
  - look `static_cast<FeatureLook>(3)` gives "unknown feature look";
  - more features than structures gives "bad feature";
  - each `mapFeaturesError` break class gives "bad feature".
- Do not pin byte offsets or the file size.

`structureAxes` (capsule):
- `z == (cy·sp, sy·sp, cp)` to 1e-12 at several yaws and pitches in [−pi/2, pi/2].
- Two capsules differing only in `roll_rad` give identical axes.
- Orthonormal, `cross(x, y) == z`.
- `structureTilted` false for a pitched capsule. `structureCorners(capsule).count == 0`.

`boundingSphere`, `structureFootprint`, `structureBounds` (capsule):
- Relation tests: sample points on the capsule surface (directions around both end centres and along the side). Every sample lies within the sphere, inside the footprint quad, at or below `top_z_mm`, and inside the bounds (tolerance 1e-6 mm).
- `top_z_mm` equals the highest sample's z where the sampling includes `P_top + radius·(0,0,1)`.
- Each footprint side is met by some sample within 1e-3 mm (tight, not merely conservative).
- Variants: pitch 0, ±0.4, ±pi/2; yaw 0, 1.0, −2.5; `half_z_mm` 0 and > 0.
- Do not test the exact corner coordinates beyond these relations and the documented order.

`structureContainsPoint` (capsule):
- Inside: the centre, both end centres.
- Side surface: a point at distance `radius − 1e-3` mm from the segment interior is inside; `radius + 1e-3` is outside.
- Beyond either end cap along the axis: `half_z + radius − 1e-3` from the centre is inside; `+ 1e-3` is outside.
- `half_z_mm = 0` matches a `k_sphere` of the same centre and radius on a point grid.
- A pitched capsule at `structureWorldPoint(s, l)` matches the upright one (same centre, yaw, pitch 0) at `structureWorldPoint(upright, l)` for sampled local `l`.

`reflectStructureX/Y`, `flipLocalY` (capsule):
- `structureContainsPoint(reflectStructureX(s), (−p.x, p.y, p.z)) == structureContainsPoint(s, p)` over a point grid around a pitched, yawed capsule; the same for Y.
- `flipLocalY` changes no field but `grid_offset_y_mm` (negated).

Smoke (the load path the app uses):
1. Build a map in C++ (the `flatFloor` fixture) with a structured box and two features. The first is `k_rock`, one capsule pitched 0.6 rad at yaw 1.0. The second is `k_crystal`, one capsule pitched 1.2 rad.
2. `saveMap`, then `loadMap`.
3. Assert:
   - features and surfaces are unchanged and `mapFeaturesError` is `nullopt`;
   - `structureGridCandidates` for a 10 mm box around the rock's point `P+ + 0.5·radius·a` lists the rock's index;
   - `structureContainsPoint` holds there.

Do not test tuning constants (there are none here), internal helpers, or message wording beyond the documented substrings.

## Playtest steps

None. Nothing in this plan is visible in game: no manifest can author a capsule or a feature until the authoring plan, and existing maps contain neither.

## Sequencing

1. **Shared headers, one step.**
   - Edits: `structure_primitive.hpp`; the new `map_feature.hpp` and its BUILD target; the `:map_data` dep; `map_data.hpp` (member, `mapFeaturesError` declaration, Doxygen); `mapFeaturesError`'s definition in `map_data.cpp`.
   - Also the Doxygen edits of `structure_frame.hpp`, `structure_sphere.hpp`, `structure_footprint.hpp`, `structure_bounds.hpp`, `structure_contains.hpp`, `structure_reflect.hpp`, so the half-tree rebuild happens once.
   - `bazel build //...`, `bazel test //src/unbound/world/... //unbound/...`.
2. **`.fpsmap` I/O.** In `map_data.cpp`: layout comment, surface byte, feature block, the five rejections. `bazel test //src/unbound/world/...`.
3. **Axes, sphere, footprint, bounds.** `structure_frame.cpp`, `structure_sphere.cpp`, `structure_footprint.cpp`, `structure_bounds.cpp`. `bazel test //src/unbound/world/...`.
4. **Containment and mirroring.** `structure_contains.cpp`, `structure_reflect.cpp`. Then `tools/run_tests.sh` and the three merge-gate scripts.

Each step builds and passes on its own. A tree stopped after step 1 has docs ahead of code but is green, because no map holds a capsule or a feature.

Parallel work:
- This plan conflicts with any plan that edits `structure_primitive.hpp`, `map_data.hpp/.cpp` or the six world geometry files.
- The `PLAN-structure-tilt-*` follow-ups touch `map_compile_lib.cpp`, not these files.

## Out of scope / follow-ups

The series. Each part is its own plan, each leaves `main` green, and each is written after the previous one lands:

2. **PLAN-unstructured-collision** (physics, kinematics; after this plan):
   - Capsule cases in `physics/collision.cpp` `capsuleStructureOverlap` (bodies) and the round sweeps.
   - Capsule cases in `physics/grapple_step.cpp` (lines 258, 308, 403) and `kinematics/rope.cpp` (lines 77, 136).
   - The rule "a lock never opens on a face of a `k_unstructured` solid": one predicate in `physics/ski_field.hpp`, read where the lock opens.
   - Bodies keep standing and skiing on unstructured faces. Kernel hash check.
3. **PLAN-unstructured-draw** (world, render; may run beside part 2):
   - Capsule column span and slice points (`world/structure_section.cpp`).
   - Spawn heights (`world/spawn_surface.cpp:69`).
   - 2D slice (`render/renderer.cpp:960`).
   - Plain 3D capsule mesh in `render/structure_mesh.cpp:1042`, segment counts by `structureArcSegments`' rule.
4. **PLAN-unstructured-authoring** (world `map_compile_lib`, maps):
   - Manifest `features` list: rock = capsule (`tilt_deg` and `tilt_toward_deg` onto pitch and yaw); cliff = stadium polyline baked to yawed boxes plus vertical round caps; crystal = capsule; rock/cliff built from listed blocks for the stonehenge.
   - Bake order (feature runs appended contiguously), seeds, seam mirroring of features, `map_export` round trip, `maps/tools/README.md`.
   - The dev map `rock_garden`: upright and tilted rocks, a mini stonehenge, a cliff, a glowing crystal jutting tilted from the cliff side.
   - Playtest steps from `P-MAP-87`.
5. **PLAN-unstructured-meshes** (render, `Pair: art-ultra`):
   - Procedural meshes per feature: surface nets over the union of its primitives plus seeded noise bounded to a few cm of the collision surface.
   - Crystal faceted mesh, emissive bloom, and a static local light in its fill colour through `render/local_lights`.
   - The structure pass stops drawing feature primitives.
6. **Editor** (JS, after part 4): features in `./run_map_editor`.

Not in the series:
- Trees.
- Per-feature light settings in the map file. The light is derived from the look and the fill colour; the reason is to keep `MapFeature` stable.
- Prefabs (ISSUE 26-07-20-01 (b)).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (the capsule functions take any finite values; the bake guarantees radius > 0).
- [x] Every number has a source; `ex`, `ey`, `ez` and the reach were recomputed from the capsule definition (end centre ± radius, projected).
- [x] Current-state claims cited from the code read for this plan (line numbers as of `9f34a57`).
- [x] No geometric premise needs a probe: every formula is closed-form and pinned by the relation tests above. Derived data listed.
- [x] No playtest step. Issue IDs named exist (`26-07-20-01`, `26-09-06-00`). No "with tests" in coder steps.
- [x] No new package edge; `:map_feature` is a dependency-free leaf.
- [x] Blast radius filled in; the shared-header edits are step 1. The file count over a dozen is justified above.
- [x] Simulation invariants hold: no sim behaviour changes; kernel hash unchanged.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
