# PLAN-structure-tilt-authoring: manifest keys, bake rules and the tilt_park map (structure tilt, part 3b)

Status: ready
Pair: low (recommended: 9 files, no sim, wire or threading change; every code change and the map generator are given verbatim)
Backlog source: the structure tilt series (PLAN-structure-tilt.md, part 3b); developer decision: the browser editor is part 3c.
Concept sources: none (engine capability)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Box and wedge carry pitch and roll in data, world geometry, collision, spawn tops, the 3D mesh and the 2D slice (parts 1 to 3a), but no map can hold a tilt yet. This plan adds the manifest keys `pitch_deg` and `roll_deg`, makes the bake reject the combinations it cannot build, and adds the internal showcase map `tilt_park` with its playtest steps. Map authors then have tilted boxes and wedges, and the classic-interior work can use them.

## Scope

- In:
  - `parseStructure` reads `pitch_deg`/`roll_deg` on box and wedge and fails, in a fixed order: on other kinds, out of range, with `carve_terrain`, with `cuts`, and on a tilted wedge with a half extent <= 0.
  - `structureToJson` (serializeManifest, exportMap) writes both when non-zero.
  - Doxygen in `map_compile_lib.hpp`: the parse grammar, serializeManifest, exportMap, bakeMap's mirror sentence, and transformMapOrientation's "centre + yaw".
  - `maps/tools/README.md`: the keys, the editor caveat, `tilt_park` among the generated maps.
  - The new map `tilt_park` (generator plus checked-in json and png, genrule, `_gen_check_test`, `_fpsmap` filegroup, `default_fpsmaps`, `internal_maps.txt`).
  - ISSUE 26-07-20-01 item (a) reworded.
- Out (do not add):
  - The browser editor (part 3c, below).
  - Carving or cutting a tilted structure.
  - Tilt on arc, bend, frustum or sphere.
  - Emitting tilt from `t1_to_source.py` (it drops interior tilt, rx/ry, with a warning).
  - Any change to world, physics or render code; retitling the issue.

## Current state

- **`parseStructure`** (`src/unbound/world/map_compile_lib.cpp`, about line 804):
  - It reads `yaw_deg` with `optNumber(s, "yaw_deg", 0.0, "structure.yaw_deg") * k_deg_to_rad` (`k_deg_to_rad = k_pi / 180.0`, line 40).
  - It runs the placement checks (carve, colours, top inset, `cuts` into `placement->cuts`, slope, bowl_ends), then the kind chain ending in `else { fail("structure.kind: unknown value ..."); } return out;`.
  - It rejects no unknown key, so a `pitch_deg` today is silently ignored.
  - A box's half extents must be > 0 (`structure.half_mm must be > 0 on a box`). A wedge's half extents are not checked at all.
  - `fail(msg)` throws `std::runtime_error("map_compile: " + msg)`.
- **`structureToJson`** (same file, about line 2289) writes `yaw_deg` when non-zero and, for box and wedge, `kind`, `half_mm` and (tapered box) `top_inset_mm`. `serializeManifest` and `exportMap` both go through it.
- **The rest of the bake is already right for a tilted box or wedge, or the new rules close it:**
  - Mirror copies use `reflectStructureX/Y` (`world/structure_reflect.hpp`: roll negated, pitch kept).
  - `rotateStructureOnce` adds pi/2 to yaw, which is correct for R = Rz(yaw) Ry(pitch) Rx(roll) (`world/structure_frame.hpp`).
  - `ground_relative` offsets the centre only.
  - Pipe joins read arcs and bends only.
  - The yaw-only code left is `terrainSpanUnderMm`/`appendCarveRegions` (carve) and `pieceToBox` (cuts), and this plan rejects both on a tilt.
- **Consumers.** `spawnSurfaceHeight`'s `\pre` (`world/spawn_surface.hpp`) requires a tilted box or wedge to have half extents > 0 and a tilted box to be `boxShapeValid` (`structureColumnSpan`'s precondition). The bake gives a box both today; the wedge check below adds the wedge half.
- **`map_compile_lib.hpp`**:
  - Line ~302: parse grammar ("Sphere and frustum accept ground_relative, mirror, the three colour keys and yaw_deg ...", then carve, top inset and cuts).
  - Line ~418: transformMapOrientation's "structures (centre + yaw, ...; a flip goes through reflectStructureX, ...)".
  - Line ~471: bakeMap's "each copy's centre and yaw reflect and a box swaps its local-y top insets".
  - Line ~806: serializeManifest.
  - Line ~820: exportMap.
- **Maps.**
  - `carve_slope` is the pattern: `maps/carve_slope_source/gen_carve_slope.py` writes `carve_slope.json` and `carve_slope_layer0.png` byte for byte, and `--check` compares.
  - `maps/BUILD.bazel` has its genrule, `carve_slope_gen_check_test`, the `carve_slope_fpsmap` filegroup and an entry in `default_fpsmaps`; `all_fpsmaps` = `all` = `default_fpsmaps` + the classic packs.
  - `maps/internal_maps.txt` lists `carve_slope` (hidden from `/map`, reachable with `/dev_test_map`).
  - `structure_mesh_test` (every map in `maps/`) and `map_catalog_test` (every internal stem names a baked map) pick up a new map automatically.
  - No shipped manifest or conversion tool writes `pitch_deg` or `roll_deg` (grep).
- **ISSUE 26-07-20-01** (`docs/issues/low-26-07-20-01-structure-primitive-extensions.md`): item (a) reads "Add full 3-axis orientation (yaw+pitch+roll; ...)". The title is linked from `src/unbound/world/map_data.hpp:104` and `unbound/structure/structure_primitive.hpp:53`, so it stays.
- **Walk support:** `k_walk_support_cos = 0.5` (`unbound/kinematics/tuning.hpp`): faces up to 60° off flat support a body. **Suits** (`unbound/common/suit/suits.hpp`): height / radius 1800/300, 2000/500, 2200/700 mm. A spawn starts `k_spawn_height_above_ground_mm` (10 m) above `spawnSurfaceHeight` (`rules/spawn_state.cpp`).

## Design

### Probe results this design rests on

**`generated/probe/tilt-park-1/`** (BASE 7ec909d41aaa26fe6f7a930d4017a7506889ac91). The parse and export code and the generator below were applied verbatim, with no fixes.
- **Sanity.** On a flat floor every suit settles grounded at z 0. The flat team-2 spawn surface is 0. `carve_slope_smoke_test`, `map_compile_carve_test`, `structure_mesh_test` (now including tilt_park), `map_catalog_test` and `tilt_park_gen_check_test` pass.
- **Parse.** The messages and the order of the "Bake rules" table below come out exactly as listed. Measured cases: ±90 and ±180 accepted, ±90.000001 and ±180.000001 rejected; `-0.0` with carve accepted; empty `cuts` accepted; untilted wedge with half_z 0 accepted; sphere with pitch 200 fails on kind; box with pitch 100 and carve fails on range.
- **Export.** `serializeManifest` writes the keys only when non-zero, and re-parsing gives the same radians for (-25, 40), (0, 180), (90, -180) and (0, 0).
- **Baked map.**
  - 120 m x 80 m, 6 structures (5 authored, the tumbler's mirror copy last), 2 spawn zones, every structure tilted.
  - Top-face normal z: ramp 0.9848, slab 0.3420, pyramid 0.8660.
  - Overhang lowest corner 3000 mm; tumbler lowest corner 2736.9 mm.
- **Spawn.** At 9 points over the team-1 disc, `spawnSurfaceHeight` equals the ramp's `structureColumnSpan` top exactly (680 to 1350 mm).
- **Stand.** Every suit settled on the ramp top: grounded, 0.0 mm drift over 300 idle ticks. Its feet sit 4.57 / 7.75 / 10.75 mm above the column top (light / medium / heavy). This is r(1/cos 10° - 1) = 4.63 / 7.71 / 10.80 mm, a sphere resting on a 10° plane, to the 1 mm position grid.
- **Slide.** Every suit placed 30 mm off the slab's 70° face ends on the ground at z 0 within 400 ticks, never grounded above 300 mm.
- **Overhang.** Every suit walking +x from 14 m west of the overhang's centre passes 2 m beyond its east end (sample 263) with feet z at most 12 mm.
- **Mirror.** The copy has yaw 150 (from 30), pitch -25 (kept), roll -40 (from 40), and 0 containment mismatches in 200 000 samples under (x, y, z) -> (-x, y, z).

### Files

| File | Change |
|---|---|
| `src/unbound/world/map_compile_lib.cpp` | tilt block in `parseStructure`; two export lines in `structureToJson` |
| `src/unbound/world/map_compile_lib.hpp` | Doxygen only (texts below) |
| `maps/tools/README.md` | `structures` bullet; "Generated maps" list |
| `maps/tilt_park_source/gen_tilt_park.py` | new (verbatim below, executable) |
| `maps/tilt_park_source/tilt_park.json`, `tilt_park_layer0.png` | new, written by running the generator |
| `maps/BUILD.bazel` | genrule, gen check test, filegroup, `default_fpsmaps` entry |
| `maps/internal_maps.txt` | `tilt_park` line |
| `docs/issues/low-26-07-20-01-structure-primitive-extensions.md` | item (a) reworded |

No new BUILD dependency: the tilt test is `pitch_deg != 0.0 || roll_deg != 0.0` on the parsed values, which is `structureTilted` for a box or wedge (the only kinds that get this far with a key), without depending on `:structure_frame`.

### Bake rules

They run after every existing check of `parseStructure`, in this order:

| # | Condition | Message after `map_compile: ` |
|---|---|---|
| 1 | `pitch_deg` or `roll_deg` present (any value, 0 included) on arc, bend, frustum or sphere | `structure.pitch_deg and structure.roll_deg apply only to a box or wedge` |
| 2 | `pitch_deg` not a number | `structure.pitch_deg: expected a number` |
| 3 | `roll_deg` not a number | `structure.roll_deg: expected a number` |
| 4 | pitch outside [-90, 90] | `structure.pitch_deg must be in [-90, 90]` |
| 5 | roll outside [-180, 180] | `structure.roll_deg must be in [-180, 180]` |
| 6 | tilted (pitch or roll != 0; -0 is 0) and `carve_terrain` true | `structure.carve_terrain: not supported on a tilted box or wedge` |
| 7 | tilted and at least one cut | `structure.cuts: not supported on a tilted box` |
| 8 | tilted wedge with any half extent <= 0 | `structure.half_mm must be > 0 on a tilted wedge` |

Export: `s.pitch_rad / k_deg_to_rad` never leaves the range on re-parse. A stored value came from a degree value in range, and rounding is monotone (the boundaries ±90 and ±180 round-trip exactly, probe). Mirroring negates roll exactly.

### Implementation

**`parseStructure`**: insert between the closing `}` of the kind chain's final `else` and `return out;`:

```cpp
    bool const has_tilt_key = s.contains("pitch_deg") || s.contains("roll_deg");
    if (has_tilt_key && out.kind != StructureKind::k_box && out.kind != StructureKind::k_wedge) {
        fail("structure.pitch_deg and structure.roll_deg apply only to a box or wedge");
    }
    double const pitch_deg = optNumber(s, "pitch_deg", 0.0, "structure.pitch_deg");
    double const roll_deg = optNumber(s, "roll_deg", 0.0, "structure.roll_deg");
    if (!(pitch_deg >= -90.0 && pitch_deg <= 90.0)) fail("structure.pitch_deg must be in [-90, 90]");
    if (!(roll_deg >= -180.0 && roll_deg <= 180.0)) {
        fail("structure.roll_deg must be in [-180, 180]");
    }
    out.pitch_rad = pitch_deg * k_deg_to_rad;
    out.roll_rad = roll_deg * k_deg_to_rad;
    if (pitch_deg != 0.0 || roll_deg != 0.0) {
        if (placement->carve_terrain) {
            fail("structure.carve_terrain: not supported on a tilted box or wedge");
        }
        if (!placement->cuts.empty()) fail("structure.cuts: not supported on a tilted box");
        if (out.kind == StructureKind::k_wedge &&
            !(out.half_x_mm > 0.0 && out.half_y_mm > 0.0 && out.half_z_mm > 0.0)) {
            fail("structure.half_mm must be > 0 on a tilted wedge");
        }
    }
```

**`structureToJson`**, case `k_box`/`k_wedge`, right after `j["half_mm"] = {s.half_x_mm, s.half_y_mm, s.half_z_mm};`:

```cpp
            if (s.pitch_rad != 0.0) j["pitch_deg"] = s.pitch_rad / k_deg_to_rad;
            if (s.roll_rad != 0.0) j["roll_deg"] = s.roll_rad / k_deg_to_rad;
```

**`maps/tilt_park_source/gen_tilt_park.py`** (verbatim, mode 755). Run it once to write the json and png; the probe's outputs are in `generated/probe/tilt-park-1/probe.patch`.

```python
#!/usr/bin/env python3
"""Generates the "tilt_park" internal test map: flat ground with boxes and wedges tilted by
pitch_deg and roll_deg.

- Terrain: one layer at z = 0, mirrored east ("mirror": "e"): 31 x 41 authored samples at 2 m, so
  the baked map is 61 x 41 samples (120 m x 80 m) with the seam on x = 0.
- ramp: a box at (-40 m, 20 m) pitched 10 degrees, its low (+x) end level with the ground: a
  walkable slope up to about 2 m. Team 1 spawns on its top.
- slab: a box at (-40 m, -20 m) pitched 70 degrees, its top face a 70-degree slope from the ground
  to about 7.4 m: too steep to stand on.
- overhang: a wedge at (-10 m, 20 m) rolled 180 degrees (sloped face down, flat roof up), its
  lowest edge 3 m above the ground.
- leaning pyramid: a tapered box (top_scale 0.5) at (20 m, 20 m), yawed 20 and rolled 30 degrees,
  its lowest corner just below the ground.
- tumbler: a tapered box with unequal insets at (-15 m, -20 m), yawed 30, pitched -25 and rolled
  40 degrees, floating with its lowest corner above a heavy suit's height. The only mirrored
  structure: its copy stands at (15 m, -20 m).
- Team 2 spawns on flat ground at (45 m, 0). No objectives.

Outputs (next to this script, byte-identical on every run): tilt_park.json and
tilt_park_layer0.png. Run from anywhere:
python3 maps/tilt_park_source/gen_tilt_park.py [--check]
--check regenerates into memory and exits 1 naming the first output that differs from the file
on disk; 0 when both match.
"""
import json
import os
import struct
import sys
import zlib

GRID_X = 31
GRID_Y = 41
CELL_MM = 2000

SPAWNS = [((-40000, 20000), 2000, 1), ((45000, 0), 4000, 2)]

STRUCTURES = [
    {
        "kind": "box",
        "center_mm": [-40000, 20000, 0],
        "half_mm": [6000, 4000, 1000],
        "pitch_deg": 10,
        "mirror": False,
    },
    {
        "kind": "box",
        "center_mm": [-40000, -20000, 3300],
        "half_mm": [4000, 3000, 1000],
        "pitch_deg": 70,
        "mirror": False,
    },
    {
        "kind": "wedge",
        "center_mm": [-10000, 20000, 4000],
        "half_mm": [5000, 4000, 1000],
        "roll_deg": 180,
        "mirror": False,
    },
    {
        "kind": "box",
        "center_mm": [20000, 20000, 3200],
        "half_mm": [3000, 3000, 2000],
        "top_scale": 0.5,
        "yaw_deg": 20,
        "roll_deg": 30,
        "mirror": False,
    },
    {
        "kind": "box",
        "center_mm": [-15000, -20000, 6000],
        "half_mm": [2500, 2000, 1500],
        "top_inset_mm": [500, 1500, 0, 1000],
        "yaw_deg": 30,
        "pitch_deg": -25,
        "roll_deg": 40,
    },
]


def png16(width, height, value):
    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", width, height, 16, 0, 0, 0, 0)
    row = b"\x00" + struct.pack(">H", value) * width
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(row * height, 9))
            + chunk(b"IEND", b""))


def build():
    manifest = {
        "name": "tilt_park",
        "cell_size_mm": CELL_MM,
        "mirror": "e",
        "layers": [{"heightmap": "tilt_park_layer0.png", "z_zero_mm": 0, "z_step_mm": 1}],
        "structures": STRUCTURES,
        "spawn_zones": [
            {"shape": "circle", "center_mm": list(center), "radius_mm": radius, "team": team}
            for center, radius, team in SPAWNS
        ],
        "objectives": [],
    }
    return {
        "tilt_park_layer0.png": png16(GRID_X, GRID_Y, 0),
        "tilt_park.json": (json.dumps(manifest, indent=2) + "\n").encode(),
    }


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    outputs = build()
    if "--check" in sys.argv[1:]:
        for name, data in outputs.items():
            path = os.path.join(here, name)
            if not os.path.exists(path) or open(path, "rb").read() != data:
                print(name + " differs")
                return 1
        return 0
    for name, data in outputs.items():
        with open(os.path.join(here, name), "wb") as f:
            f.write(data)
    return 0


if __name__ == "__main__":
    sys.exit(main())
```

**`maps/BUILD.bazel`**:
- After the `carve_slope_gen_check_test` block:

```python
# "tilt_park": flat ground with boxes and wedges tilted by pitch_deg and roll_deg. See
# maps/tilt_park_source/gen_tilt_park.py.
genrule(
    name = "tilt_park_fpsmap_gen",
    srcs = glob(["tilt_park_source/**"]),
    outs = ["tilt_park.fpsmap"],
    cmd = "$(location //src/unbound/world:map_compile) $(location tilt_park_source/tilt_park.json) $@",
    tools = ["//src/unbound/world:map_compile"],
)

# The checked-in tilt_park outputs are what gen_tilt_park.py writes, byte for byte.
py_test(
    name = "tilt_park_gen_check_test",
    srcs = ["tilt_park_source/gen_tilt_park.py"],
    args = ["--check"],
    data = glob(["tilt_park_source/tilt_park*"]),
    legacy_create_init = False,
    main = "tilt_park_source/gen_tilt_park.py",
)
```

- After the `pipe_park_fpsmap` filegroup:

```python
filegroup(
    name = "tilt_park_fpsmap",
    srcs = [":tilt_park.fpsmap"],
    visibility = ["//visibility:public"],
)
```

- In `default_fpsmaps`: `":tilt_park.fpsmap",` between `":testbed.fpsmap",` and `":tutorial.fpsmap",`.

**`maps/internal_maps.txt`**: the line `tilt_park` between `testbed` and `tutorial`.

**`maps/tools/README.md`**:
- In the `structures` bullet, after the `carve_inset_mm` clause ("... and an arc or bend cannot carve;"), insert: "`pitch_deg` (in [-90, 90]) and `roll_deg` (in [-180, 180]), box and wedge only, default 0, tilt the shape: roll about its local x, then pitch about its local y (a positive pitch lowers the local +x end, a positive roll raises the local +y side), then `yaw_deg` about +z; a tilted structure cannot carve or be cut, and a tilted wedge needs every half extent > 0; the browser editor does not keep `pitch_deg` and `roll_deg` yet and drops them on save;".
- In "Generated maps:", add `tilt_park` after `rabbit_hole` (`` `rabbit_hole`, `tilt_park` have ``).

**ISSUE 26-07-20-01**: replace item (a) with "- [ ] (a) Pipes of different pitch: box and wedge take pitch and roll (`pitch_deg`, `roll_deg`); level corners and bowls (`k_bend`) and a sloped pipe (`slope`) exist. Still missing: a corner between pipes of different pitch, and a sloped pipe joining anything (the bake joins level ends only)." Title and file name unchanged.

### Public API sketch

No signature changes. The Doxygen below is the contract the tester writes from (`src/unbound/world/map_compile_lib.hpp`):

1. **parseManifest**: insert after the sentence ending "`structure.cuts.half_mm must be > 0`." and before "An arc may carry":

```cpp
/// A box or wedge may carry "pitch_deg" and "roll_deg" (numbers in degrees, default 0, stored as
/// pitch_rad and roll_rad = degrees * pi / 180; the rotation is StructurePrimitive::pitch_rad's).
/// These checks run after every other check of the structure, in this order: either key on any
/// other kind, whatever its value, fails `structure.pitch_deg and structure.roll_deg apply only to
/// a box or wedge`; a non-number fails `structure.pitch_deg: expected a number` (then likewise
/// roll); pitch outside [-90, 90] fails `structure.pitch_deg must be in [-90, 90]`, then roll
/// outside [-180, 180] `structure.roll_deg must be in [-180, 180]` (both bounds included). A
/// tilted structure -- pitch or roll non-zero, -0 counting as 0 -- with "carve_terrain": true
/// fails `structure.carve_terrain: not supported on a tilted box or wedge`, then one with at least
/// one cut `structure.cuts: not supported on a tilted box` (an empty "cuts" array is no cut), then
/// a tilted wedge with a half extent <= 0 `structure.half_mm must be > 0 on a tilted wedge` (an
/// untilted wedge's half extents stay unchecked).
```

2. **transformMapOrientation**: replace "structures (centre + yaw, yaw wrapped with std::remainder(yaw, 2*pi) into [-pi, pi]; a flip goes through reflectStructureX, so a box also swaps its top_inset_neg_y_mm and top_inset_pos_y_mm and a tapered box's containment mirrors with it)" with "structures (centre + yaw, yaw wrapped with std::remainder(yaw, 2*pi) into [-pi, pi]; a quarter turn keeps pitch_rad and roll_rad; a flip goes through reflectStructureX, which also negates roll_rad, so a box also swaps its top_inset_neg_y_mm and top_inset_pos_y_mm and a tilted or tapered box's containment mirrors with it)". Keep the line breaks in the comment's style.

3. **bakeMap**: replace "each copy's centre and yaw reflect and a box swaps its local-y top insets" with "each copy's centre and yaw reflect, its roll_rad negates (pitch_rad kept) and a box swaps its local-y top insets", and "tapered boxes included" with "tapered and tilted boxes and wedges included".

4. **serializeManifest**: insert before the `\todo ISSUE 26-07-31-04` line:

```cpp
///   A box or wedge writes `"pitch_deg"` and `"roll_deg"` (pitch_rad and roll_rad in degrees) each
///   only when non-zero; no other kind writes either. parseManifest(serializeManifest(spec)) keeps
///   both to within 1e-12 rad.
```

5. **exportMap**: after "and a sloped arc writes its "slope"" add "; a tilted box or wedge writes its "pitch_deg" and "roll_deg" (a mirror copy with its roll negated)".

### Blast radius

| Changed | Target | Dependents |
|---|---|---|
| `map_compile_lib.hpp` (Doxygen) and `.cpp` | `//src/unbound/world:map_compile_lib` | 202 |
| `maps/BUILD.bazel` (`default_fpsmaps`) | `//maps:all_fpsmaps` | every test with `data = ["//maps:all_fpsmaps"]` (about 10) |

- `map_compile_lib` is a build tool: its rdeps are the bake genrules (every map rebakes when the `.cpp` changes) and the map tests. Its 202 dependents rebuild once, in step 1.
- 9 files, 2 modules (world, maps) plus docs, about 30 to 50 coder turns.

### Derived data

- **Baked maps:** every `.fpsmap` rebakes because the tool changed. No shipped manifest carries `pitch_deg` or `roll_deg` and the parse path for an absent key is unchanged, so every shipped map's content is unchanged.
- **Unchanged:** the `.fpsmap` format and the snapshot version (both kept pitch and roll since part 1); the kernel identity hashes (no sim change).
- **New:** `tilt_park.fpsmap` (shipped in `default_fpsmaps`, hidden by `internal_maps.txt`). The `//dist` zip's entry list follows `default_fpsmaps` automatically.
- **STATUS:** the orchestrator updates `docs/status/simulation.md`'s "nothing can author a tilt yet" and `docs/status/maps.md` when the plan lands.

## Acceptance criteria

- `parseStructure` and `structureToJson` contain exactly the code of "Implementation", at the places named; no other `.cpp` change.
- `map_compile_lib.hpp` carries the five Doxygen changes of the API sketch and no signature change.
- `python3 maps/tilt_park_source/gen_tilt_park.py --check` exits 0, and `//maps:tilt_park_gen_check_test` passes.
- `bazel build //maps:tilt_park_fpsmap_gen` bakes; `tilt_park` is in `default_fpsmaps` and `internal_maps.txt`.
- `structure_mesh_test`, `map_catalog_test`, `map_compile_carve_test`, `map_compile_test` and `carve_slope_smoke_test` pass without edits.
- README and issue text as given; the issue title and its two code links are unchanged.
- The diff touches only the 9 files listed and new test files.
- `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

**`parseManifest` on structures** (new file `src/unbound/world/map_compile_tilt_test.cc`, deps like `map_compile_carve_test`). The message is the documented text after `map_compile: `.
- Accepted, stored: a box and a wedge with pitch and roll inside the ranges give `pitch_rad == pitch_deg * pi / 180` and likewise roll (1e-12). Absent keys give 0.
- Boundaries: pitch ±90 and roll ±180 are accepted. Pitch ±(90 + 1e-6) and roll ±(180 + 1e-6) fail with the range message; ±(90 - 1e-6) is accepted.
- Kind rule: each of arc, bend, frustum and sphere, with `pitch_deg` 0 and with `roll_deg` 5, fails with rule 1.
- Type: a string pitch or roll fails with rule 2 or 3.
- Tilt rules 6 to 8, each with its untilted counterpart accepted:
  - pitch 10 + carve fails, pitch 0 + carve and pitch -0.0 + carve are accepted;
  - roll 10 + one cut fails, roll 10 + `"cuts": []` is accepted;
  - a wedge with roll 10 and half_z 0 (also half_x -1) fails, the same wedge with pitch 0 is accepted.
- Order: kind before range (sphere, pitch 200); roll type before pitch range (pitch 100, roll "x"); range before carve (pitch 100 + carve); carve before cuts; carve before wedge half. An existing check wins over every tilt rule (a box with half_mm z 0 and pitch 200 fails `structure.half_mm must be > 0 on a box`).
- **`serializeManifest`:** a tilted box and wedge round-trip pitch and roll within 1e-12 rad, ±90 and ±180 included. An untilted box writes neither key (the text holds no `pitch_deg`/`roll_deg`). A box with only roll writes only `roll_deg`.
- **`bakeMap` mirror:** a manifest with `"mirror": "e"` and one tilted tapered box gives a copy with roll negated, pitch kept, and `structureContainsPoint(copy, (-x, y, z)) == structureContainsPoint(original, (x, y, z))` on sampled points.

**Smoke** (new `tools/course_dims/tilt_park_smoke_test.cc`, `size = "medium"`, data `//maps:tilt_park_fpsmap`, deps like `carve_slope_smoke_test` plus `//src/unbound/world:spawn_surface`, `:structure_frame`, `:structure_section`). It loads `maps/tilt_park.fpsmap` and reads every position from the baked map. Structure indices follow the generator's documented order: 0 ramp, 1 slab, 2 overhang, 3 pyramid, 4 tumbler, 5 its mirror copy. Spawn zone 0 is team 1's. For every suit:
- Every structure is `structureTilted`. The ramp's top normal (`structureAxes(s).z.z`) is >= `k_walk_support_cos`, the slab's is < it.
- Structure 5 is the reflection of structure 4 (containment relation as above; roll negated, pitch equal).
- `spawnSurfaceHeight` at the centre and 8 points at 0.95 r of spawn zone 0 equals `structureColumnSpan(ramp, x, y)->top_mm` (1e-6 mm).
- **Stand:** settled at zone 0's centre (`runManeuver`, feet 50 mm above the column top, 300 idle ticks). The last sample is grounded, the drift is <= 50 mm, and feet z minus the column top at the end lies in [0, r(1/cos(pitch) - 1) + 2 mm], with r the suit radius and pitch the ramp's.
- **Slide:** placed airborne with velocity 0, lower sphere centre 30 mm off the slab's top-face centre along that face's normal, 400 idle ticks. The body ends with feet z <= 100 mm, and no sample is grounded above 300 mm.
- **Clearance:** walking +x from 14 m west of the overhang's centre for 2500 ticks, the body passes x = overhang centre + half_x + 2 m with feet z <= 50 mm throughout. Also, the overhang's lowest corner z > the heavy suit's height.

**Must not be tested:** the exhibits' exact positions, angles or extents; PNG bytes (the gen check covers them); the order of keys in the JSON text; values not named in the Doxygen.

## Playtest steps

Setup for all three: `bazel build //maps:all //src/unbound/app:main`, `./play --host`, chat `bots 0`, then `/dev_test_map tilt_park`, 1280x720. From team 1's spawn on the ramp (west), the slab stands 40 m south, the overhang 30 m east, the leaning pyramid 60 m east, and the tumbler and its mirror copy float at (-15 m, -20 m) and (15 m, -20 m).

- **P-MAP-71 Tilted structures in 3D** (3D, medium suit). Walk round each exhibit.
  - Correct: every face is flat and closed, and the grid lies on each face, square and aligned with its edges. The tumbler and its copy are mirror images across the map's centre line (north-south), not two copies with the same handedness.
  - Wrong: a face missing or seen from inside; a gap at an edge; grid lines skewed or stretched on a tilted face; the copy turned like the original instead of mirrored.
- **P-MAP-72 Standing, sliding and spawning on tilted tops** (light and heavy suit each).
  - Spawn as team 1: you drop onto the ramp's top and stand still, with no creep downhill. Walk east down the ramp onto the ground and back up with no step or stall. The west end is a 2 m drop.
  - Jet onto the slab's large east-facing face: you slide down to the ground without catching. Its narrow top edge (7 m up) holds you.
  - As heavy, walk west to east under the overhang without touching it; jet onto its flat roof and stand.
  - Stand on the leaning pyramid's top face (tilted 30°).
  - Wrong: creeping on the ramp; standing on the 70° face; a heavy blocked under the overhang; a spawn inside the ramp or beside it.
  - Over-corrected: sliding off the 10° ramp or the pyramid top.
- **P-MAP-73 2D slice of tilted structures** (bind `bind_toggle_slice_view` in the settings, press it for the side view, medium suit).
  - On the ramp, the cut is a slab rising toward the west at 10°, the suit standing on its upper edge.
  - Turn and walk to each exhibit: the overhang's cut is a triangle with its flat side up and its point toward the west, floating 3 m above the ground; the tumbler's cut changes shape as you cross it; every cut sits where the 3D view shows the structure and where you collide with it.
  - Wrong: an upright rectangle where a tilted outline belongs; a cut offset from the place you collide.

## Sequencing

1. `map_compile_lib.cpp` (both code blocks) and `map_compile_lib.hpp` (all five Doxygen changes) in one commit. It builds alone; no map uses the keys yet, so every bake is unchanged.
2. `gen_tilt_park.py`; run it; commit it with `tilt_park.json`, `tilt_park_layer0.png`, the `maps/BUILD.bazel` additions and `internal_maps.txt`. It builds on step 1 (the bake needs the keys).
3. `maps/tools/README.md` and the issue file.

Each step passes `tools/run_tests.sh`. The plan is file-disjoint from part 3c (editor JS) and from any plan not touching `map_compile_lib` or `maps/BUILD.bazel`.

## Out of scope / follow-ups

- **Part 3c, PLAN-structure-tilt-editor** (next, JS only, no Bazel build):
  - `model.js` round-trips `pitch_deg`/`roll_deg` on box and wedge records (today unknown keys are dropped on save).
  - `editor.js` gets number fields like `yaw_deg`, for box and wedge only.
  - `geometry.js` `structureAabb` follows `structureFootprint`'s tilted rule (the corners to world, their yaw-frame extent, z from the corners).
  - `views.js` draws that plan footprint.
  - The README's editor caveat goes.
- **`t1_to_source.py`** could emit interior tilt (rx, ry) once its Euler order is mapped to z-y-x; developer's call.
- **Carving or cutting a tilted structure** would need a tilt-aware `terrainSpanUnderMm`/carve footprint and `pieceToBox`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no signature changes; the parse grammar states every input class and its outcome).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (the stand bound r(1/cos p - 1) checked against the probe's 4.57 / 7.75 / 10.75 mm).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Layout, stand, slide, clearance, spawn and mirror carry `generated/probe/tilt-park-1/` (BASE 7ec909d4) with passed sanity lines; derived data listed.
- [x] Playtest IDs P-MAP-71 to 73 are free; the issue ID exists; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; the 202-dependent header changes in step 1 only, Doxygen only; 9 files, 2 modules.
- [x] Simulation invariants hold: no sim code changes; shipped maps unchanged.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
