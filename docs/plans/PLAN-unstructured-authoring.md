# PLAN-unstructured-authoring: rocks, cliffs and crystals in map manifests, and the rock_garden dev map

Status: ready
Pair: normal
Backlog source: none (the draft was given in the planning session; quoted below)
Concept sources: none (no `guidance/` CSV row covers map structures; checked `guidance/deviation-*.md` and `guidance/under-playtest-*.md`: none touch structures or map authoring)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

The draft, verbatim:

> add new type of map entities (next to terrain and structures): unstructured terrain.
> this encompasses rocks, cliffs, trees etc.
> they shall be able to be composed from blocks like structured terrain but usually get a mesh to make them visually more pleasing. Also, you cannot attach to them.
> We start with rocks, that default to capsule shapes, but may be tilted in a direction. next are cliffs, basically unstructured walls that are modelled as walls (with round corners) from a collision perspective, but are not skiable, though you may stand and ski on unstructured terrain, if it is horizontal and large enough.
> add a small dev test map with some rocks, tilted and not and a mini stonehenge and a cliff and a glowing crystal, tilted on the side on the cliff as mvp.

Decisions taken with the developer for the series:
- A cliff is a stadium polyline: a plan-view polyline, a half width and a bottom and top z. It bakes to yawed boxes along the segments and vertical round caps (frusta with equal radii) at the points.
- Rock collision is a capsule primitive.
- A crystal juts tilted from the cliff's side. It glows and lights its surroundings; both come in part 5.
- Unstructured surfaces carry and ski like any structure, but no wall lock opens on them.

This is part 4 of the unstructured-terrain series.
- Parts 1 and 2 are on `main`: the capsule kind, the surface tag, `GameMap::features`, the `.fpsmap` feature block, capsule collision and the no-lock rule.
- **This plan starts after part 3 (`PLAN-unstructured-draw`: capsule mesh, slice and spawn heights) is on `main`.** The dev map's spawn on a rock and every playtest step below need it.

## Goal

A map author writes rocks, cliffs and crystals in a manifest:
- a rock or crystal as one tilted capsule;
- a cliff as a polyline wall with round corners;
- any of them as a list of blocks (a trilithon).

The bake turns them into unstructured structures grouped in `GameMap::features`. The internal map `rock_garden` shows every case, so the collision, no-lock, drawing and spawn work of parts 1 to 3 can be playtested, and part 5's meshes have a test bed.

## Scope

- In:
  - Structure kind `"capsule"` in the manifest (`radius_mm`, `half_length_mm`, `tilt_deg`, `tilt_toward_deg`), in `parseStructure` and `structureToJson`. It is allowed in top-level `structures` (a structured capsule) and in feature blocks.
  - Top-level `"features"` array:
    - `parseManifest` reads it into `ManifestSpec::features` (a new `FeatureSource`);
    - `bakeMap` appends each feature's blocks as unstructured structures plus one `MapFeature` per run, mirror copies included;
    - `serializeManifest` writes it, and `exportMap` exports features as block lists.
  - Cliff polyline expansion into boxes and frusta, at parse time.
  - `maps/rock_garden_source/gen_rock_garden.py` and its generated `rock_garden.json` and `rock_garden_layer0.png`.
  - The `maps/BUILD.bazel` genrule, gen-check test, filegroup and `default_fpsmaps` entry; the `maps/internal_maps.txt` line.
  - `maps/tools/README.md` manifest key docs.
- Out (the coder must not touch these):
  - Procedural feature meshes, the crystal's glow and light, and the structure pass skipping feature primitives (part 5). After this plan, features draw as their plain primitives, each with its fill colour.
  - The browser editor (part 6). It already keeps unknown top-level manifest keys (`maps/tools/editor/model.js:400`, `extra`), so it carries `features` through a save unedited. It neither shows nor edits them.
  - Trees, prefabs (ISSUE 26-07-20-01 (b)), per-feature light keys.
  - A seam warning for features on a mirror seam (structures have one; features do not, see Design).
  - Any change to `world/map_data.*`, the `.fpsmap` layout, the sim, render or physics.

## Current state

- `src/unbound/world/map_compile_lib.hpp` (`//src/unbound/world:map_compile_lib`, 221 of 1605 targets depend on it; every map genrule runs its tool):
  - `ManifestSpec` (`:151`) holds `structures` with parallel `placements` (`StructurePlacement`: `ground_relative`, `mirror`, colour optionals, `cuts`, bowl and carve flags), …, `callouts`, and more.
  - `parseManifest`'s Doxygen (`:193`–`:366`) is the grammar.
  - `bakeMap` (`:470`), `serializeManifest` (`:781`) and `exportMap` (`:833`) carry the bake, round-trip and export rules.
  - It includes `map_data.hpp` (which includes `map_feature.hpp`); `:map_compile_lib`'s deps have `:map_data` but not `:map_feature`.
- `src/unbound/world/map_compile_lib.cpp`:
  - **`parseStructure` (`:804`):**
    - Reads `kind` and `center_mm`, `yaw_deg` for every kind, the common placement keys (`ground_relative`, `mirror`, carve keys, colours), then per kind.
    - Unknown kind: `structure.kind: unknown value "<v>" (expected box|wedge|arc|frustum|sphere|bend)`.
    - Then the tilt rule: `pitch_deg`/`roll_deg` on a kind other than box or wedge fails `structure.pitch_deg and structure.roll_deg apply only to a box or wedge`.
    - A carve on an arc or bend fails `structure.carve_terrain: not supported for an arc or bend`.
  - **`placeStructures` (`:1445`):**
    - Resolves style (map default overlaid by placement colours) and `ground_relative` z (`topSurfaceHeight` on the map with authored regions and no carves).
    - Expands cuts and bowls, then emits each piece followed by its mirror copies: `reflectStructureX`, `reflectStructureY`, then both, per active axis (`MirrorAxes`).
  - **`bakeMap` (`:3203`):** `map.structures = placeStructures(...)` (`:3367`), then `markJoinedPipeEnds`, then carve regions; later `transformMapOrientation`, which transforms structures in place without reordering (`:2987`; `rotateStructureOnce` turns the yaw by π/2, keeping pitch).
  - **`structureToJson` (`:2312`):** writes `yaw_deg` for every kind when non-zero, then switches on the kind; there is no capsule case.
  - **`serializeManifest` (`:3523`):** writes `structures`, `regions`, … `callouts`.
  - **`exportMap` (`:3639`):** copies `map.structures` 1:1 into `spec.structures` with colour placements, and copies callouts and the rest.
  - **Top-level keys:** `parseManifest` (`:2578`) does not reject unknown ones, so `"features"` is ignored today.
- `src/unbound/world/map_feature.hpp` (part 1): `FeatureLook { k_rock = 0, k_cliff = 1, k_crystal = 2 }` and `MapFeature { look, first_structure, structure_count, seed }`.
- `src/unbound/world/map_data.hpp:251` `mapFeaturesError` (part 1): runs have count ≥ 1 and lie in range, are ascending and non-overlapping, hold only unstructured structures, and every unstructured structure is in one run. `loadMap` rejects a map that breaks it.
- Part 1's world geometry handles capsules: `reflectStructureX`/`Y` (`world/structure_reflect.cpp`), containment, footprint, bounds and sphere.
- Part 2 makes capsules solid and refuses the wall lock on unstructured faces. Part 3 draws capsules and spawns on them.
- Dev map pattern: `maps/tilt_park_source/gen_tilt_park.py`.
  - Writes `tilt_park.json` and a flat 16-bit `tilt_park_layer0.png` deterministically; `--check` compares them with the files on disk.
  - In `maps/BUILD.bazel` (`:381`–`:399`, `:505`, `:699`): genrule `tilt_park_fpsmap_gen` through `//src/unbound/world:map_compile`, `py_test` `tilt_park_gen_check_test`, filegroup `tilt_park_fpsmap`, and an entry in `default_fpsmaps`.
  - Its stem is listed in `maps/internal_maps.txt`, so the map is reached with `/dev_test_map tilt_park`. The `.fpsmap` is a build output, not checked in.
- `maps/tools/README.md:36` documents structure keys, one bullet per top-level manifest key.
- Suit capsules (`unbound/common/suit/suits.hpp:35`–`:76`, `kinematics/suit.hpp` `suitCapsule`):
  - light: height 1800, radius 300;
  - medium: height 2000, radius 500;
  - heavy: height 2200, radius 700.
- Playtest IDs: the last `P-MAP` in `docs/PLAYTEST.md` is `P-MAP-86`.

## Design

Modules: `src/unbound/world` (`map_compile_lib` pair, `BUILD.bazel`) and `maps/` (generator, sources, BUILD, internal list, README).
- **BUILD:** one new dep, `:map_feature` on `:map_compile_lib` (an edge inside `world`).
- **Data change:** no `.fpsmap`, state, wire or kernel change.
- **Existing maps:** they bake to the same bytes; none has a capsule or a `features` key.

### Capsule in the manifest (`parseStructure`, `structureToJson`)

**Kind `"capsule"`** keys:
- `radius_mm`: required, > 0;
- `half_length_mm`: optional, default 0 (a sphere), ≥ 0, half the straight part, stored in `half_z_mm`;
- `tilt_deg`: optional, default 0, in [0, 90], into `pitch_rad`; 0 is upright, 90 lying;
- `tilt_toward_deg`: optional, default 0, any number, into `yaw_rad`; the plan direction the top end leans toward, counter-clockwise from +x.

This matches part 1's convention: a positive pitch leans the top toward the yaw direction. [0, 90] covers every capsule, since a capsule tilted t toward θ equals one tilted 180 − t toward θ + 180.

**Checks**, in this order after the existing common checks:
1. `yaw_deg` present on a capsule fails `structure.yaw_deg: a capsule takes tilt_toward_deg`.
2. `tilt_deg` or `tilt_toward_deg` on any other kind fails `structure.tilt_deg and structure.tilt_toward_deg apply only to a capsule`.
3. `structure.radius_mm must be > 0`.
4. `structure.half_length_mm must be >= 0`.
5. `structure.tilt_deg must be in [0, 90]`.
6. `"carve_terrain": true` on a capsule fails `structure.carve_terrain: not supported for a capsule`. This is a new message; the arc/bend message stays as it is.
7. `pitch_deg`/`roll_deg` on a capsule already fail by the existing tilt rule (`… apply only to a box or wedge`).

The unknown-kind message's list becomes `box|wedge|arc|frustum|sphere|bend|capsule`.

**`structureToJson`** writes for a capsule:
- `"kind": "capsule"`, `center_mm`, `radius_mm` and `half_length_mm` always;
- `tilt_deg` and `tilt_toward_deg` (pitch and yaw in degrees) each only when non-zero;
- never `yaw_deg`, so the generic `yaw_deg` line skips capsules.

`90 · (π/180) / (π/180) == 90` exactly in doubles (checked), so a lying capsule re-parses inside the range.

### Features in the manifest (`parseManifest`)

New in `map_compile_lib.hpp`:

```cpp
struct FeatureSource {
    FeatureLook look = FeatureLook::k_rock;
    std::uint32_t seed = 0;
    bool mirror = true;
    std::vector<StructurePrimitive> blocks;
    std::vector<StructurePlacement> block_placements;  // one per block, same order
};
```

`ManifestSpec::features`, after `callouts`.

Each entry of the optional top-level `"features"` array (else `manifest.features must be an array`) is an object. Keys:
- `"look"`: required, `"rock"`, `"cliff"` or `"crystal"`.
- `"seed"`: optional integer in [0, 4294967295]. Default: the entry's index in `"features"`.
- `"mirror"`: optional bool, default true.
- `"fill_color"`, `"grid_color"`, `"outline_color"`: optional, the layer colour rule. Each one is copied into every block placement that lacks that colour; the feature keeps no colour of its own.
- Exactly one shape form:
  - **Blocks** (every look): `"blocks"`, a non-empty array of structure objects.
    - Each block is parsed by `parseStructure`.
    - Kinds `arc` and `bend` are refused.
    - These keys are refused in a block: `"mirror"`, `"carve_terrain"`, `"carve_bottom_mm"`, `"carve_inset_mm"`, `"cuts"`, `"slope"`, `"bowl_ends"`.
    - `ground_relative` and the colour keys are kept.
  - **Capsule** (rock, crystal; used when `"blocks"` is absent): the feature's own `center_mm`, `radius_mm`, `half_length_mm`, `tilt_deg`, `tilt_toward_deg` and `ground_relative`. Parsed as one capsule block, exactly as `{"kind": "capsule", …those keys…}` would be.
  - **Cliff** (cliff; used when `"blocks"` is absent):
    - `"points_mm"`: an array of `[x, y]`, 2 to 64 points;
    - `"half_width_mm"`: > 0;
    - `"z_mm"`: `[bottom, top]`, two numbers with bottom < top, absolute world z.
- Any other key, including a key of another form, fails as unknown.

**Cliff expansion** (at parse), with `w = half_width_mm`, `zc = (bottom + top)/2` and `hz = (top − bottom)/2`. Blocks in this order: point 0's cap, segment 0's box, point 1's cap, …, point n−1's cap. So there are 2n − 1 blocks.
- Cap at point P: kind frustum, centre (P.x, P.y, zc), `radius_mm = top_radius_mm = w`, `half_z_mm = hz`.
- Segment P→Q box: centre ((P + Q)/2, zc), `yaw_rad = atan2(Q.y − P.y, Q.x − P.x)`, half extents (|Q − P|/2, w, hz).
- The union is the plan-view stadium polyline (the Minkowski sum of the polyline and a disc of radius w), extruded from bottom to top.

**Failures** read `manifest.features[<i>]: <reason>`, with the first that applies:
1. `expected an object`
2. `look must be rock, cliff or crystal` (missing, or any other value)
3. `unknown field "<key>"`. The allowed keys depend on the form: blocks form `look seed mirror fill_color grid_color outline_color blocks`; capsule form (rock, crystal, no blocks) the common six plus `center_mm radius_mm half_length_mm tilt_deg tilt_toward_deg ground_relative`; cliff form (cliff, no blocks) the common six plus `points_mm half_width_mm z_mm`.
4. `seed must be an integer in [0, 4294967295]`
5. `blocks must be a non-empty array`
6. Cliff only: `cliff needs 2 to 64 points` (also when `points_mm` is not an array of `[x, y]` pairs); `half_width_mm must be > 0`; `z_mm must be [bottom, top] with bottom < top`; `cliff points <k> and <k+1> coincide` (consecutive points equal).
7. A block's failures read `manifest.features[<i>].blocks[<j>]: <reason>`:
   - `kind <kind> cannot be a feature block`;
   - `"<key>" is not supported in a feature block`;
   - otherwise `parseStructure`'s own message, e.g. `structure.radius_mm must be > 0`.
   - The capsule form's errors read `manifest.features[<i>]: <parseStructure message>`.
   - A colour key's message is the existing `structure.<key>: …`, prefixed the same way.

Implementation note: wrap `parseStructure` in a try/catch that rethrows `std::runtime_error` with the prefix, through the file's `fail` helper.

### Bake (`bakeMap`)

Right after `map.structures = placeStructures(...)` and before `markJoinedPipeEnds`, append the features (a new helper beside `placeStructures`, same anonymous namespace). For each feature, in manifest order:

1. **Resolve each block** as `placeStructures` resolves a structure:
   - style = `spec.structure_style` overlaid with the block placement's colours;
   - a `ground_relative` block's z is raised by `topSurfaceHeight` at its centre, on the map with authored regions and no carve (the same surface structures see);
   - set `surface = StructureSurface::k_unstructured`.
2. **Emit the run:** the resolved blocks in order, then `map.features.push_back({look, first, count, seed})`, with `first` the index of the run's first structure.
3. **Mirror copies:** if `feature.mirror` and an axis is active, emit one more run per copy, in the order X, Y, then X and Y (the order `placeStructures` uses per piece). Each copy run holds every block reflected by `reflectStructureX`, `reflectStructureY` or both, in block order, and is its own `MapFeature` with the same look and seed.

Features never get the seam warning: a rock authored on a seam with `"mirror": true` is doubled in place, and the author sets `"mirror": false`. Every feature run follows every structure, so the runs are contiguous and ascending, and `mapFeaturesError(map)` holds for every baked map. `transformMapOrientation` keeps the order, so the runs stay valid through flip and rotation.

### Serialize and export

- **`serializeManifest`** writes `"features"` when non-empty, one object per feature:
  - `"look"`, `"seed"` (always);
  - `"mirror": false` only when false;
  - `"blocks"`: each block through `structureToJson` with its block placement (so `ground_relative` and colours where set).
  - It never writes the capsule or cliff short forms or feature-level colours.

  `parseManifest(serializeManifest(spec))` gives equal features (angles to the degree round trip).
- **`exportMap`:**
  - `spec.structures` takes, in order, every structure outside every feature run.
  - Each `MapFeature` becomes a `FeatureSource` with its look and seed and `mirror = false`. Its blocks are the run's structures with `surface` reset to `k_structured` (the manifest has no surface key; the bake sets it), and its block placements carry colours where they differ from `map.structure_style` (the structures' rule).
  - Re-baking an export of a baked map gives the same structures in the same order and the same features, because the bake puts every run after every structure.

### Dev map `rock_garden`

`maps/rock_garden_source/gen_rock_garden.py` follows `gen_tilt_park.py`: the same `png16`, `build()`, `main()` and `--check`, and a module docstring describing the map. Units are mm.

**Terrain:** one flat layer at z = 0, 61 × 41 samples at `cell_size_mm` 2000, `"mirror"` absent (none). So the map spans x ∈ [−60 m, 60 m] and y ∈ [−40 m, 40 m].

**Features**, in this order (12 features, 28 structures). All use absolute z (the ground is 0) and the default seed:

| # | Look | Form | Geometry | Fill colour |
|---|---|---|---|---|
| 0 | rock | capsule | upright: centre (−45000, 15000, 2000), radius 1500, half_length 1000 | grey (0.50, 0.48, 0.45, 1) |
| 1 | rock | capsule | lying: centre (−35000, 15000, 800), radius 1000, half_length 2500, tilt 90, toward 30 | grey |
| 2 | rock | capsule | leaning: centre (−45000, 0, 1500), radius 1200, half_length 1800, tilt 35, toward 200 | grey |
| 3 | rock | capsule | dome: centre (−30000, −20000, −2500), radius 4000, half_length 0 | grey |
| 4–8 | rock | blocks | trilithon k = 0…4, see below | grey |
| 9 | rock | blocks | altar: one box, centre (0, 0, 300), half (1500, 600, 300) | grey |
| 10 | cliff | cliff | points (30000, −25000), (38000, −5000), (36000, 15000), (44000, 30000); half_width 2500; z [−1000, 12000] | brown (0.45, 0.36, 0.28, 1) |
| 11 | crystal | capsule | radius 400, half_length 1500, tilt 60, placed by the rule below | cyan (0.35, 0.85, 1.0, 1) |

- **Trilithon k:**
  - Placement: ring angle `θ = 90° + 72°·k`, ring point `R = 7000·(cos θ, sin θ)`, tangent `t = (−sin θ, cos θ)`, yaw `θ + 90°`.
  - Two uprights: boxes centred `R ± 1300·t` at z 1600, half (500, 350, 1600), with that yaw.
  - One lintel: a box centred `R` at z 3500, half (1800, 400, 300), with that yaw.
  - The lintel's bottom (3200) meets the uprights' tops (3200), and its ends lie flush with the uprights' outer faces (1300 + 500 = 1800).
- **Crystal:**
  - Anchor: take the cliff's segment 1, from P = (38000, −5000) to Q = (36000, 15000). Its midpoint is M = (37000, 5000); its unit direction is d = (Q − P)/|Q − P|, and its west normal is n = (−d.y, d.x) ≈ (−0.995, −0.0995).
  - The lower axis end is `E = M + 1500·n` at z 6000. That is 1000 mm inside the west face, which lies 2500 from the centreline.
  - `tilt_toward_deg` is n's azimuth in degrees, `atan2(n.y, n.x)` (≈ −174.3, the same direction as 185.7). The axis `a` is then (sin 60°·n, cos 60°).
  - The centre is `E + 1500·a`. The generator computes all of this in `build()`, not as literals.
- **Spawn zones** (circles):
  - team 1 at the dome's centre (−30000, −20000), radius 1000, so it spawns on the dome;
  - team 2 at (0, −30000), radius 3000.
  - No objectives.

**Relations the map's numbers must satisfy** (recomputed from the table and the suit rows; the crystal, rock and dome figures were also recomputed numerically: centre ≈ (34215, 4721, 6750), upper end ≈ (32922, 4592, 7500), 1598 mm beyond the face). No probe was run: these are closed-form placements, and the smoke test asserts each relation on the baked map.
- Heavy between a trilithon's uprights: inner gap 2·(1300 − 500) = 1600 vs heavy diameter 1400, margin 200.
- Heavy under a lintel: underside 3200 vs heavy height 2200, margin 1000.
- Crystal embedded in the cliff: E lies 1000 inside the west face, and the end cap radius is 400, so the cap is inside by a margin of 600. Within the segment's span: M sits mid-segment, and the segment's half length is 10050 ≫ 400.
- Crystal juts out: the upper end `E + 3000·a` lies 1500 + 3000·sin 60° − 2500 = 1598 mm beyond the face horizontally, at z 6000 + 3000·cos 60° = 7500.
- Team 1 spawn on the dome: the dome's top over its centre is −2500 + 4000 = 1500. At the circle's edge (rho 1000) it is −2500 + sqrt(4000² − 1000²) = 1373, with a slope asin(1000/4000) = 14.5°.
- Dome footprint at the ground: radius sqrt(4000² − 2500²) = 3122. Team 2's spawn is 30 m from the ring centre, clear of every feature.
- Everything inside the map:
  - cliff x up to 44000 + 2500 = 46500 ≤ 60000, y up to 32500 ≤ 40000;
  - rock 1 spans x −38031…−31969 (centre ± 3500·cos 30°);
  - trilithons lie within radius 7000 + 1800 + 350 ≈ 9.2 m.

`maps/BUILD.bazel`, mirroring `tilt_park`:
- genrule `rock_garden_fpsmap_gen` (outs `rock_garden.fpsmap`);
- `py_test` `rock_garden_gen_check_test`;
- filegroup `rock_garden_fpsmap`;
- `":rock_garden.fpsmap"` in `default_fpsmaps`, sorted.

`maps/internal_maps.txt` gains `rock_garden`, sorted.

`maps/tools/README.md`:
- the `structures` bullet gains the capsule kind and its keys;
- a new `features` bullet states the three forms, the looks, seed, mirror and colours, the block restrictions and the cliff expansion;
- the generator list near `:54` names `rock_garden`.

### Public API sketch

`src/unbound/world/map_compile_lib.hpp`:

```cpp
#include "src/unbound/world/map_feature.hpp"

/// \brief One manifest "features" entry: an unstructured terrain feature as the blocks it bakes
///   to.
/// \detail parseManifest fills it from any of the three forms (blocks, capsule, cliff), the short
///   forms expanded to blocks and feature-level colours copied into the block placements, so a
///   FeatureSource no longer knows which form it was written in. Only `ground_relative`,
///   `fill_color`, `grid_color` and `outline_color` of a block placement are ever set.
struct FeatureSource {
    FeatureLook look = FeatureLook::k_rock;
    std::uint32_t seed = 0;
    bool mirror = true;                                // false opts the feature out of mirror copies
    std::vector<StructurePrimitive> blocks;            // surface ignored; the bake sets it
    std::vector<StructurePlacement> block_placements;  // one per block, same order
};

// ManifestSpec gains, after `callouts`:
    std::vector<FeatureSource> features;  // "features": manifest order, see parseManifest
```

`parseManifest`'s `\detail` gains two paragraphs:

```cpp
/// A structure of kind "capsule" requires "radius_mm" (> 0, `structure.radius_mm must be > 0`)
/// and takes "half_length_mm" (default 0, >= 0, `structure.half_length_mm must be >= 0`, into
/// half_z_mm), "tilt_deg" (default 0, in [0, 90] inclusive, `structure.tilt_deg must be in [0,
/// 90]`, into pitch_rad) and "tilt_toward_deg" (default 0, any number, into yaw_rad): the axis
/// leans tilt_deg from vertical, its top end toward tilt_toward_deg counter-clockwise from +x.
/// "yaw_deg" on a capsule fails `structure.yaw_deg: a capsule takes tilt_toward_deg`;
/// "tilt_deg" or "tilt_toward_deg" on another kind fails `structure.tilt_deg and
/// structure.tilt_toward_deg apply only to a capsule`; "pitch_deg"/"roll_deg" on a capsule fail
/// the box-and-wedge tilt rule; `"carve_terrain": true` on a capsule fails
/// `structure.carve_terrain: not supported for a capsule`. These checks run in the order listed.
/// An optional top-level "features" array (else `manifest.features must be an array`) fills
/// `spec.features` in order. Each entry is an object with "look" ("rock", "cliff" or "crystal"),
/// optional "seed" (an integer in [0, 4294967295]; absent: the entry's index), optional
/// "mirror" (bool, default true), optional "fill_color"/"grid_color"/"outline_color" (the layer
/// colour rule; each is copied into every block placement that lacks it), and one shape form:
/// "blocks", a non-empty array of structure objects parsed as top-level structures, except that
/// kind arc or bend fails `kind <kind> cannot be a feature block` and "mirror", "carve_terrain",
/// "carve_bottom_mm", "carve_inset_mm", "cuts", "slope" or "bowl_ends" fails `"<key>" is not
/// supported in a feature block`; or, without "blocks", for a rock or crystal the capsule keys
/// "center_mm", "radius_mm", "half_length_mm", "tilt_deg", "tilt_toward_deg" and
/// "ground_relative" on the entry itself, parsed as one capsule block; or, without "blocks", for
/// a cliff "points_mm" (2 to 64 [x, y] points, no two consecutive equal), "half_width_mm" (> 0)
/// and "z_mm" ([bottom, top], bottom < top, absolute z), expanded into 2n - 1 blocks: for each
/// point a frustum at (x, y, (bottom + top) / 2) with radius_mm = top_radius_mm =
/// half_width_mm and half_z_mm = (top - bottom) / 2, and between consecutive points P, Q a box at
/// ((P + Q) / 2, (bottom + top) / 2) with yaw atan2(Q.y - P.y, Q.x - P.x) and half extents
/// (|Q - P| / 2, half_width_mm, (top - bottom) / 2), in the order point 0, segment 0, point 1,
/// ..., point n - 1. Failures read `manifest.features[<i>]: <reason>` with the first that
/// applies: "expected an object"; "look must be rock, cliff or crystal"; "unknown field
/// \"<key>\"" (a key outside the form's set: every form allows look, seed, mirror and the three
/// colour keys; the blocks form adds blocks; the capsule form the six capsule keys; the cliff
/// form points_mm, half_width_mm and z_mm); "seed must be an integer in [0, 4294967295]";
/// "blocks must be a non-empty array"; "cliff needs 2 to 64 points"; "half_width_mm must be >
/// 0"; "z_mm must be [bottom, top] with bottom < top"; "cliff points <k> and <k+1> coincide". A
/// block's failure reads `manifest.features[<i>].blocks[<j>]: <reason>` (the two block reasons
/// above or the structure's own message); the capsule form's reads `manifest.features[<i>]:
/// <the structure's own message>`.
```

`bakeMap`'s `\detail` gains:

```cpp
/// Features. After the structures and their mirror copies (and before markJoinedPipeEnds and
/// the carve regions), each spec.features entry in order appends its blocks to map.structures as
/// one run: each block's style is spec.structure_style overlaid with its placement's colours, a
/// ground_relative block's z is raised like a structure's, and every block's surface is
/// StructureSurface::k_unstructured; map.features gains {look, index of the run's first
/// structure, block count, seed}. A feature with mirror true is followed by one more run per
/// active mirror copy, in the order X, Y, X then Y, each holding every block reflected by
/// reflectStructureX, reflectStructureY or both (in block order) and its own MapFeature with the
/// same look and seed. Features get no seam warning. So every run lies after every structure
/// that belongs to no run, runs are contiguous and in map.features order, and
/// mapFeaturesError(map) is empty; transformMapOrientation keeps the structure order.
```

`serializeManifest`'s `\detail` gains:

```cpp
///   A capsule writes "kind": "capsule", "center_mm", "radius_mm" and "half_length_mm" always,
///   "tilt_deg" and "tilt_toward_deg" (pitch_rad and yaw_rad in degrees) each only when non-zero,
///   and never "yaw_deg"; it re-parses to equal fields (angles up to the degree round trip). A
///   non-empty spec.features writes "features": per feature "look", "seed", "mirror": false only
///   when mirror is false, and "blocks" (each block as a structure with its block placement),
///   never a short form or a feature-level colour; parseManifest(serializeManifest(spec)) keeps
///   the features equal (angles up to the degree round trip).
```

`exportMap`'s `\detail` gains:

```cpp
/// Features export as "features" entries, one per map.features entry in order: its look and
/// seed, mirror false, and as blocks the structures of its run with surface reset to
/// k_structured and colour placements set where a component differs from map.structure_style
/// (the structures' rule); "structures" holds, in map order, only the structures outside every
/// run. Re-baking the export of a baked map gives back equal structures in the same order and
/// equal features.
```

### Blast radius

| Changed header | Target | rdeps (of 1605) |
|---|---|---|
| `world/map_compile_lib.hpp` | `//src/unbound/world:map_compile_lib` | 221 (mostly the map genrules through `:map_compile`) |

The header is not one the whole tree includes; every other file is a `.cpp`, a BUILD file, a script or a map source. Existing maps rebake to the same bytes, so their downstream actions stay cached.

Files: `map_compile_lib.{hpp,cpp}`, `src/unbound/world/BUILD.bazel`, `maps/rock_garden_source/{gen_rock_garden.py, rock_garden.json, rock_garden_layer0.png}`, `maps/BUILD.bazel`, `maps/internal_maps.txt`, `maps/tools/README.md`. That is 10 files (3 generated by the script), 2 modules. Expected size: about 90 to 120 coder turns, most of it in `map_compile_lib.cpp`.

`map_compile_lib.hpp` is 864 lines that mix data (`ManifestSpec`, placements) with algorithms (parse, bake, export). Splitting it is a follow-up (see the end), not part of this plan.

### Derived data

- **Baked maps:** every existing map rebakes to identical bytes (no capsule, no `features` key). `rock_garden.fpsmap` is new, a build output, not checked in.
- **Generated sources:** `rock_garden.json` and `rock_garden_layer0.png` are written by `gen_rock_garden.py`, and `rock_garden_gen_check_test` pins them.
- **No change:** `.fpsmap` layout, snapshot version, kernel hashes, replays.
- **Editor:** it carries `features` through unedited (part 6).
- **For the orchestrator:** `docs/status/maps.md` gains a line for features and `rock_garden`; `docs/status/simulation.md`'s "no authoring path yet" goes.

## Acceptance criteria

1. A manifest structure `{"kind": "capsule", …}` parses into `k_capsule` with `radius_mm`, `half_z_mm`, `pitch_rad`, `yaw_rad` from `radius_mm`, `half_length_mm`, `tilt_deg`, `tilt_toward_deg`. Every capsule rule and message in the API sketch holds.
2. `"features"` parses in all three forms into `FeatureSource`s. Every failure in the API sketch is raised with its exact message.
3. A cliff with n points expands to 2n − 1 blocks in the stated order and shapes. Every plan point within `half_width_mm` of the polyline and between bottom and top is contained in some block, and every point farther than that from the polyline is in none.
4. `bakeMap` appends feature runs after all structures, marks their structures unstructured, applies colours and `ground_relative`, and emits mirror copy runs in the stated order. `mapFeaturesError` of every baked map is empty.
5. `serializeManifest`/`parseManifest` round-trip capsules and features. Export then re-bake of a baked map with features gives equal structures, order included, and equal features.
6. Every existing map bakes to the same bytes: the `.fpsmap` outputs of `//maps:default_fpsmaps` are unchanged against the parent commit, checked by the reviewer with `cmp` on two builds.
7. `bazel build //maps:rock_garden_fpsmap` succeeds. `rock_garden_gen_check_test` passes. The baked map has 12 features (looks as the table), 28 structures, and every structure in a run.
8. `maps/internal_maps.txt` lists `rock_garden`. `maps/tools/README.md` documents the capsule kind and `features`.
9. `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.

## Test contract

Tests live in the world package's `map_compile` tests (a new `map_compile_feature_test.cc` is the tester's choice) and use only `map_compile_lib.hpp`, `map_data.hpp` and the geometry headers.

**`parseManifest`, capsule kind:**
- Defaults: no `half_length_mm`/`tilt_*` gives half_z 0, pitch 0, yaw 0.
- Each key maps to its field.
- Boundaries:
  - `tilt_deg` 0 and 90 accepted; −1e-9 rejected; 90.000001 rejected;
  - `half_length_mm` 0 accepted, −1e-9 rejected;
  - `radius_mm` 1e-9 accepted, 0 rejected.
- Rejections with exact messages: `yaw_deg` on a capsule; `tilt_deg` on a box; `pitch_deg` on a capsule; `carve_terrain` on a capsule. The unknown kind message lists `capsule`.
- A capsule in top-level `structures` bakes as `k_structured` and outside every run.

**`parseManifest`, features:**
- Each form gives the stated blocks.
- Default seed = entry index; explicit seed 0 and 4294967295 accepted; −1 and 4294967296 rejected.
- A feature colour reaches every block lacking it, and a block's own colour wins.
- Every listed failure message, each from a minimal manifest, including: an arc block; a `cuts` block key; a capsule-form key on a cliff; a cliff key on a rock; 1 point and 65 points; coincident points; `z_mm` with bottom == top; a bad block key inside `blocks` (message carries `blocks[<j>]`).

**Cliff expansion:**
- Counts and order for 2 and 4 points.
- Containment over sampled plan points, using `structureContainsPoint` over the blocks:
  - points at distance `half_width_mm − 1` from the polyline (including round outer corners and both ends) and between bottom + 1 and top − 1 are contained;
  - points at `half_width_mm + 1` are not;
  - points at bottom − 1 and top + 1 are not.

**`bakeMap`:**
- **Order and runs:** a manifest with 2 structures and 2 features (one with 3 blocks) gives structures [s0, s1, f0 blocks…, f1 blocks…] with `map.features` runs (2, 3) and (5, 1). Structures are `k_structured`, run members `k_unstructured`, and `mapFeaturesError` is empty.
- **Mirror:**
  - with `"mirror": "e"`, a mirrored feature gives two runs with the same look and seed, the second holding the reflected blocks (`structureContainsPoint(copy, reflected p) == structureContainsPoint(original, p)` on samples, a tilted capsule included);
  - a corner mirror gives four runs in X, Y, XY order;
  - `"mirror": false` gives one run.
- **`ground_relative`:** a ground_relative block's centre z equals its authored z plus the layer height under it.
- **Style:** the map default overlaid with block colours.
- **Orientation:** `flip_x` and `rotate_quarter_turns` keep runs valid (`mapFeaturesError` empty) and transform the blocks as structures.

**`serializeManifest`/`exportMap`:**
- `parseManifest(serializeManifest(spec))` equals spec's features and capsules (angles within 1e-12 rad).
- Through `exportMap` into a temp dir and `compileMap` back: equal structures in order (fields within the degree round trip), equal `features`, structured structures outside runs.

**Smoke (the app's path):**
- `compileMap("maps/rock_garden_source/rock_garden.json")` (or the built `//maps:rock_garden_fpsmap` through `loadMap`).
- Feature counts by look: 10 rock (four capsules, five trilithons, the altar), 1 cliff, 1 crystal; 28 structures, all unstructured.
- The crystal's lower axis end is contained in some cliff block; its upper axis end is not.
- `spawnSurfaceHeight` at the team-1 zone's anchor lies on the dome: above 1000 mm and equal to the dome's column top.
- Each trilithon's two uprights are separated by a gap larger than the heavy suit's capsule diameter.
- State relations, not literals, wherever the map table can change: the gap against `suitCapsule(heavy)`, the spawn against `structureColumnSpan`.

**Must not be tested:**
- colour values;
- the dev map's exact coordinates beyond the stated relations;
- warning text for features (there is none);
- byte layout of the generated JSON beyond `--check`.

## Playtest steps

The orchestrator files these as P-MAP-87 to P-MAP-89. First: `bazel build //... && cp -f bazel-bin/maps/*.fpsmap maps/`, then `./play --host`, `/dev_test_map rock_garden`, `bots 0`, 1280x720.

**P-MAP-87: unstructured terrain looks** (3D, then 2D).
- In 3D, look at each feature:
  - an upright rock (west, north);
  - a lying rock beside it, its long axis about 30° off east;
  - a rock leaning toward the south-west;
  - a low dome to the south-west;
  - five trilithons in a ring round a flat altar at the centre;
  - a long brown wall to the east with rounded ends and rounded outer corners;
  - a cyan crystal sticking up and out of the wall's west face at about head height of a jet climb.
- In the 2D view, slice through the lying rock, the dome and the crystal. Their outlines are smooth rounded shapes, not polygons with visible straight cuts; the trilithon uprights and lintels are rectangles.
- **Wrong:** a feature missing; a rock drawn as a box; the crystal floating free of the wall or buried; a 2D outline with corners.

**P-MAP-88: standing, spawning and no wall lock.**
- Team 1 spawns standing on the dome. Walk off it; ski down it.
- Jet onto the cliff top: stand and ski along it.
- Light, then heavy: run at a trilithon gap; the suit passes between the uprights and under the lintel.
- At the cliff's west face, hold ski and forward looking along it: no attach arrow, no lock; the same at a trilithon upright and at the dome's side.
- Then `/dev_test_map tilt_park` and the same at the slab: the lock opens there.
- **Wrong:** spawning inside the dome; a lock on any rock or the cliff; the heavy stuck in a trilithon gap.

**P-MAP-89: grapple.**
- Hook the lying rock from its side and swing round it: the rope wraps round its side.
- Hook the cliff top edge and climb.
- Hook the crystal.
- **Wrong:** the hook passing through a rock or the crystal; the rope cutting through the lying rock.

## Sequencing

Each step builds on its own and leaves the tree green.

1. **Header and BUILD:** `map_compile_lib.hpp` (`FeatureSource`, `ManifestSpec::features`, the include, the four Doxygen additions) and `src/unbound/world/BUILD.bazel` (`":map_feature"` in `:map_compile_lib`'s deps). Nothing reads `features` yet.
2. **Capsule kind:** in `parseStructure` and `structureToJson`.
3. **Features parsing:** `parseManifest`, including the cliff expansion.
4. **Bake:** the feature runs and mirror copies.
5. **Round trip:** `serializeManifest` and `exportMap`.
6. **Generator:** `maps/rock_garden_source/gen_rock_garden.py`; run it once to write `rock_garden.json` and `rock_garden_layer0.png`.
7. **Wiring:** `maps/BUILD.bazel` (genrule, gen-check test, filegroup, `default_fpsmaps`), `maps/internal_maps.txt` and `maps/tools/README.md`.

Steps 2 to 5 stay inside `map_compile_lib.cpp`. This plan shares no file with the other ready plans in `docs/plans/`.

## Out of scope / follow-ups

The rest of the series:

5. **PLAN-unstructured-meshes** (render, `Pair: art-ultra`; after this plan):
   - procedural meshes per feature: surface nets over the union of its blocks plus seeded noise bounded to a few cm of the collision surface;
   - the crystal's faceted mesh, emissive bloom and static local light in its fill colour;
   - the structure pass stops drawing feature blocks.
6. **Editor** (JS): show, select and edit features in `./run_map_editor`.

Noticed, for the developer to rank:
- `map_compile_lib.hpp` mixes the manifest data types with parse, bake and export over 864 lines. A data header (`manifest_spec.hpp`) split from the algorithms would let tools that only build a `ManifestSpec` stop depending on the bake.
- A seam warning for features, if mirrored maps with features appear.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (numbers, `generated/probe/<slug>-<n>/` path and `BASE`, not the probe source) with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
