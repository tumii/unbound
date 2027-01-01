# maps/tools

Map authoring tools. `map_compile` / `map_export` are the C++ targets under
`src/unbound/world` (they bake `maps/<name>_source/` into `maps/<name>.map.ubd`);
this directory holds the standalone Python tools, none of which enter the Bazel
game graph, and the browser editor, which the client embeds.

| Tool | Purpose |
|---|---|
| `ter_to_source.py` | Tribes 1 / 2 / Ascend map data to a `<name>_source/` directory |
| `ta_to_source.py` | An extracted Tribes: Ascend level bundle to a `<name>_source/` directory |
| `mesh_solid.py` | Triangle meshes to surface voxels, tiled outer-shell boxes, cylinder and trough fits |
| `mesh_fit.py` | Triangle mesh groups to fitted boxes, tapered boxes, wedges and frustums (`interior_fit.py` in world tiles) |
| `ta_dump.ts` | The extraction script that writes the Tribes: Ascend level bundles (runs in the Tribes_Ascend_Reborn importer, not built) |
| `gen_sky.py` | Small procedural skybox PNGs for the classic maps |
| `map_pack.py` | Pack, unpack and check the portable `.unbmap` bundle |
| `editor/` | Dependency-free browser map editor |
| `editor_check/` | Drives the map editor in a real Chromium and checks what it does (run by hand) |

Python tests: `bazel test //maps/tools:ter_to_source_test //maps/tools:map_pack_test //maps/tools:editor_style_defaults_test` (Linux only).

## Map source format

A map is `maps/<name>_source/`: one root-level manifest `<name>.json`, one
16-bit grayscale PNG per heightmap layer (`<name>_layerN.png`), a `skybox/` directory, an optional `editor.json` (editor session state,
ignored by `map_compile`) and optional generator scripts (`gen_<name>.py`).
Sources are checked in; `.map.ubd` files are build products. `maps/BUILD.bazel`
has one genrule per map, named by its stem; `bazel build //...` bakes them all
into the binaries' runfiles, `bazel build //maps:<name>` bakes one.
A source directory without a hand-written genrule (a map made with the editor's
New, say) gets one from `maps_sources()` (`maps/maps.bzl`) and joins
`:all`; a hand-written genrule (needed for a custom bake or
generator check) replaces the generated one.

Manifest keys (see `world/map_compile_lib.cpp` for the full grammar):

- `cell_size_mm`, `layers` (heightmap layers with `base_layer`, `layer_offset`, `layer_gap`; per-layer style `fill_color` / `grid_color` / `height_line_color`, each `[r, g, b, a]` in 0..1; absent keeps the engine default; an optional height fade `fade_color` (`[r, g, b, a]` in 0..1) with `fade_heights_mm` (`[start, full]` in world mm, start < full), always given together: the 3D terrain pass mixes the layer's colour toward `fade_color` by its alpha from nothing at `start` to full at `full`). A layer carries no `kind_mask`: the key fails the bake, and a slab ends at a bounded pair's footprint or a void region. A ceiling layer (odd index) with a layer above may carry `bounded: true`: the slab between it and the layer above then exists only inside the `regions` entries with `sign: solid`, `extent: layer_gap` and that `base_layer`, whose boundary is the slab's vertical border face. Both layers of a bounded pair must be filled in, correctly ordered against the layers around them, on every sample within two cells of such a region, and may hold anything beyond; a bounded layer without such a region fails the bake. Layer roles follow the index: layer 0 and every even layer is a ground face (solid below it), every odd layer a ceiling (the underside of the slab that ends at the next layer). Layer 0 need not be the surface a player stands on: where it is buried under a slab, the slab's top is.
- `refine` (integer in 1..16, default 1): the bake refines the mirror-expanded heightfield to cells `refine` times finer than `cell_size_mm` through a slope-limited cubic that never overshoots (every authored sample keeps its height; no baked height leaves the range of its authored cell's corners), so collision and drawing both get the smoother surface; `width_m` and `depth_m` stay as authored, and everything else (normals, regions, `ground_relative`, carves, orientation) is baked on the fine grid. Only a single-layer map may use `refine` > 1 (else the bake fails), and `cell_size_mm` must be a multiple of it. The source PNG and the editor keep the authored grid.
- `structures` (box, wedge, pipe/arc, frustum, sphere, capsule; `ground_relative` false by default: `center_mm` z is absolute, as a bridge deck needs; true makes it an offset from the surface seen from above at the structure's centre (the top of the highest solid; on a one-layer map without regions, the terrain); `carve_terrain` (box, wedge, frustum, sphere; false by default) makes the bake cut a void z-span region from the structure's footprint, from its lowest z plus `carve_bottom_mm` (default 0, negative digs below it) up to above all terrain, so no terrain stands inside it (a tapered box, frustum, sphere or wedge carves its narrowest cross-section over the terrain under it, so a wedge's low side moves in and it stands in no moat; a wedge whose top the terrain under it reaches cannot carve); `carve_inset_mm` (>= 0, default 0) shrinks that footprint on every side; both need `carve_terrain`, and an arc or bend cannot carve; `pitch_deg` (in [-90, 90]) and `roll_deg` (in [-180, 180]), box and wedge only, default 0, tilt the shape: roll about its local x, then pitch about its local y (a positive pitch lowers the local +x end, a positive roll raises the local +y side), then `yaw_deg` about +z; a tilted structure cannot carve or be cut, and a tilted wedge needs every half extent > 0; per-structure `fill_color` / `grid_color` / `outline_color` override the map defaults `structure_fill_color` / `structure_grid_color` / `structure_outline_color`; an `outline_color` of `"team"` instead of a colour ties the outline to the team of the structure's base, the spawn zone whose centre is nearest in plan to the structure's centre (each cut piece, bowl end and mirror copy by its own centre; the bake fails without spawn zones; not in a feature or its blocks, nor for a region or a map default); `grid_offset_mm` (`[x, y, z]`, any kind, default 0) shifts the structure's drawn grid phase, and `map_export` writes it so an exported cut map keeps its pieces' grid). A `capsule` is a cylinder with hemispherical ends: `radius_mm` (> 0), `half_length_mm` (>= 0, default 0 = a sphere; half the straight part), `tilt_deg` (in [0, 90], default 0 = upright, 90 = lying) and `tilt_toward_deg` (default 0: the plan direction its top end leans toward, CCW from +x); it takes no `yaw_deg`, `pitch_deg` or `roll_deg` and cannot carve.
- `features`: unstructured terrain (rocks, cliffs, crystals). Every block of a feature bakes as an unstructured structure: it carries and skis like any structure, but no wall lock opens on it. Each entry has `look` (`rock`, `cliff` or `crystal`), optional `seed` (integer in [0, 4294967295], default the entry's index), optional `mirror` (default true: copied with the map's mirror like a structure, without a seam warning; set false for a feature on a seam), optional `fill_color` / `grid_color` / `outline_color` (copied into every block that lacks its own), and exactly one shape form: `blocks`, a non-empty list of structures (no arc or bend; no `mirror`, `carve_terrain`, `carve_bottom_mm`, `carve_inset_mm`, `cuts`, `slope` or `bowl_ends`; `ground_relative` and colours allowed); or, for a rock or crystal without `blocks`, one capsule written on the entry itself (`center_mm`, `radius_mm`, `half_length_mm`, `tilt_deg`, `tilt_toward_deg`, `ground_relative`); or, for a cliff without `blocks`, a stadium polyline: `points_mm` (2 to 64 `[x, y]` points, no two consecutive equal), `half_width_mm` (> 0) and `z_mm` (`[bottom, top]`, absolute, bottom < top), expanded into a vertical round cap (frustum of radius `half_width_mm`) at every point and a yawed box along every segment, so the wall has round ends and round outer corners.
- `regions` (circle, wall, polygon; `z_span`, `layer_offset`), `spawn_zones`, `zones` (named, team-owned `capture`, `course` or `flag` areas, `owner` in [0, 4], unique names of 1 to 32 bytes, at most 255 zones; a `flag` zone has `owner` 0, exactly one linked flag stand and at least one linked team-0 spawn zone, none of them with `mirror`, and needs `modes` `two_flag` and, outside it, a spawn zone for team 1 and one for team 2), `objectives` (`flag_stand`; `zone`: index of the `flag` zone this team-0 stand's flag captures, absent for a stand of no zone; `ground_relative` false by default, true makes `position_mm` z an offset from the surface seen from above at its (x, y) (the top of the highest solid, carve regions included; on a one-layer map without regions, the terrain)).
- `signs`: text drawn in the 3D view only. Each entry has exactly one of `text` (printable ASCII, `\n` breaks lines), `weapon` (a weapon token) or `suit` (`light` / `medium` / `heavy`); `weapon` and `suit` need `show`: `name` or `stats`, worded from the game's tables when drawn. Then `position_mm` (the text block's centre, inside the map), `height_mm` (cap height, > 0), optional `yaw_deg` (the direction the readable face looks toward, CCW from +x; absent = turns to face the camera), `color` (`[r, g, b, a]` in 0..1, default opaque white) and `max_distance_mm` (>= 0, 0 = always drawn).
- `terrain_paints`: plan-view areas that give chosen terrain layers their own fill and grid colour, drawn by the 3D terrain pass only (never the sim, the 2D view or the minimap). Each entry has exactly `layers` (non-empty, distinct layer indices in 0..31, each an existing layer), `points_mm` (`[x, y]` outline vertices, at least 2), optional `arc_deg` (one number per point: 0 = straight edge to the next point, else a circular arc turning that many degrees, |value| in 1..359, positive counter-clockwise seen from +z so it bulges to the right of the edge's direction; a full circle is two points with 180 each; absent = all straight), `fill_color` and `grid_color` (`[r, g, b, a]` in 0..1). Inside is even-odd; later paints lie over earlier ones; at most 8 paints and 96 outline points per layer; a paint may reach beyond the map; never mirror-expanded; `flip_x` / `rotate_quarter_turns` move it with the map.
- `callouts`: named plan-view areas for location callouts (the spot chat names where an enemy is); the sim and renderers never read them. Each entry has exactly `name` (1 to 32 bytes of printable ASCII, distinct across entries) and `points_mm` (`[x, y]` outline vertices, at least 3 and at most 64). Inside is even-odd; where areas overlap the first listed wins; an area may reach beyond the map; never mirror-expanded; `flip_x` / `rotate_quarter_turns` move it with the map. A point in no area takes its compass ninth of the play bounds: "North West", "North", "North East", "West", "Center", "East", "South West", "South", "South East".
- `play_bounds`: the area suits are confined to. `shape` is `rectangle` (default; `x_mm` and `y_mm`, each `[min, max]`) or `circle` (`center_mm` and `radius_mm` > 0); neither shape accepts the other's keys. `color` and `grid_spacing_mm` (> 0) style the boundary wall. A circle's bounding square must lie inside the map extent.
- `skybox` (`equirect` path relative to the source directory, `face_size`, `yaw_deg`, `stars`: false leaves the star field out, default true; `sun`: `{azimuth_deg, elevation_deg, diameter_deg}`, a round disc in the sky; azimuth counter-clockwise from +x in the authored map, turned and mirrored with `rotate_quarter_turns` and `flip_x`, independent of `yaw_deg`; elevation in [0, 90]; `diameter_deg` in (0, 10], default 0.53, the real sun).
- `flip_x` (bool) and `rotate_quarter_turns` (0..3, CCW seen from +z, applied after the flip): bake-time orientation of the whole map (grid, structures, regions, zones, objectives, signs, skybox yaw). When changing the flag axis, re-derive `k = argmax over {dy, dx, -dy, -dx}` on `flag2 - flag1` so the baked map has team 1 south, team 2 north, `|dy| >= |dx|`.
- A linked spawn zone (`"zone": i`) means: team 0 = follow the zone's owner (an unowned `flag` zone is closed to every numbered team), else serve that team while the zone is open.

A map that hosts `slice_wars` must satisfy `rules/slice_wars.hpp`'s
`sliceWarsLayoutError` contract, or `./play --host` / `--serve` refuses to
start: (1) `zones.size()` is odd and >= 3; (2) exactly one `flag_stand` per
team; (3) team 1's stand lies inside `zones[0]` and team 2's inside
`zones[n-1]`; (4) every zone has a linked spawn zone for team 1 and for team 2.
`ubd_slice_valley_source/gen_slice_valley.py` generates the reference map.

Generated maps: `cave`, `cave_stress`, `testbed`, `drop`, `slice_valley`,
`rabbit_hole`, `tilt_park`, `rock_garden` have `gen_*.py` scripts beside their source (`rabbit_hole`'s layers 0 and 1
lie at the apron height under its hill outside the tunnels; outside the roof all three coincide); `ubd_tutorial_source/gen_tutorial.py`
writes `ubd_tutorial_source/ubd_tutorial.json` and its heightmaps.

## ter_to_source.py

Converts classic Tribes map data into the source format above: a 16-bit PNG
layer plus a manifest with flag-stand objectives, pedestal and base-block
structures, per-team spawn boxes and a skybox reference. Four mutually
exclusive input routes:

| Route | Flags | Input | Needs |
|---|---|---|---|
| A | `--mis P --ter P` | a real Tribes 2 mission and its raw `.ter` heightfield | stdlib |
| B | `--heightmap-png P` | 256x256 8-bit RGB heightmap-only pack (no `.mis`; stub mission) | Pillow |
| C | `--heightmap-png16 P --height-range-m LO HI [--mis P]` | 16-bit grayscale PNG (Tribes 1 pack), optional `.mis` for flags and interiors | Pillow |
| D | `--r16 P --r16-size W H --height-range-m LO HI` | raw little-endian u16 heightmap (Tribes: Ascend pack); always a stub mission | stdlib |

Other flags: `--name`, `--out` (`<name>_source`), `--skybox` (a manifest
reference only, written verbatim as `skybox.equirect`; nothing is fetched),
`--upsample N` (Catmull-Rom resample of the source grid to N times finer
before cropping; default 1, and no shipped classic map uses another value), `--cell-m` (source pitch, default
8), `--flip-rows` (source row 0 is north), `--ter-header-bytes` (default 1),
`--flag-tolerance-m` (default 2), `--rezone MANIFEST_JSON` (recompute only the
two spawn boxes of an existing manifest from its `objectives` and heightmap
size, in place, touching nothing else), `--unsample MANIFEST_JSON --factor F
--offset O` (keep every `F`-th row and column of an existing map's single
layer heightmap, starting at index `O` and ending `O` before the last; in
place, multiplying the manifest's `cell_size_mm` and `refine` (1 when absent)
by `F` and touching nothing else; `--factor` defaults to 2, `--offset` to 0).

### Classic packs and the default variants

The classic ports live in one pack per generation, each map at its original
terrain density with no `refine` key, named by a generation prefix:

| pack (`//maps` filegroup) | stems | source density |
|---|---|---|
| `:classic_t1` | `t1_raindance`, `t1_dangerous_crossing`, `t1_rollercoaster`, `t1_stonehenge`, `t1_scarabrae`, `t1_ice_ridge`, `t1_snowblind` | 8 m Torque triangles (`cell_size_mm` 8000) |
| `:classic_t2` | `t2_katabatic`, `t2_dangerous_crossing`, `t2_raindance`, `t2_riverdance`, `t2_scarabrae`, `t2_slapdash`, `t2_reversion`, `t2_quagmire`, `t2_firestorm`, `t2_desiccator`, `t2_death_birds_fly`, `t2_damnation`, `t2_sanctuary` | the mission's Torque square: 8 m (`cell_size_mm` 8000), `t2_scarabrae` 9 m (`cell_size_mm` 9000) |
| `:classic_ta` | `ta_katabatic`, `ta_raindance`, `ta_dangerous_crossing`, `ta_arx_novena`, `ta_drydock`, `ta_bella_omega`, `ta_permafrost`, `ta_sun_star`, `ta_terminus` | every terrain sample of the extracted level at 5.12 m (`cell_size_mm` 5120) |

The default playtest set (`:default`, the only maps `//dist` ships)
keeps the smoothed postfix maps, each baked from a source folder of its own
(see "Hand-edited content"). `raindance_t1`, `dangerous_crossing_t1`,
`dangerous_crossing_t2` and `raindance_t2` have hand-edited sources carrying
`"refine": 8` (1 m cells); `katabatic_t2` has one generated from `t2_katabatic`,
also `"refine": 8`; `katabatic_ta`, `raindance_ta`, `dangerous_crossing_ta` and
`arx_novena_ta` have hand-edited sources baked at 2.56 m cells. `t2_riverdance`,
`t2_scarabrae` and `ta_drydock` have no default variant. `:all` is the default set plus the three packs.
Every classic and default source sets `structure_outline_color` to opaque black (the three converters write it), so every structure's crease edges draw as black lines.

Behaviour worth knowing:

- Route A (`--mis`/`--ter`) converts no shipped map: every T2 map comes from `t2_to_source.py`, every T1 map from `t1_to_source.py`; route A stays for experiments.
- Exit code 2 with a message when the mission lacks `MissionArea` / `TerrainBlock`, `squareSize` does not match `--cell-m`, there are not exactly two flag stands (one per team), or the terrain height under a flag differs from the flag's authored z by more than `--flag-tolerance-m` (the self-check). Routes B, D and C without `--mis` always pass it.
- A real T2 flag sits on top of an elevated base structure, 10-30 m above bare terrain, so route A needs a generous per-map `--flag-tolerance-m` (a failing self-check is not evidence of a wrong `.ter` header length; the header is 1 byte). Find the value by running with a large throwaway tolerance and reading the diagnostic.
- `spawn_boxes`: a rectangle behind each team's flag (0.5 L wide, from 0.25 L behind the flag to at least 50 m behind it, clipped to the map).
- `classify_interior` turns interiors into base-block boxes; bridge stems become absolute-z boxes (`ground_relative: false`, 60 x 12 x 1.5 m); rocks and spires are skipped. `parse_mis` negates a `.mis` interior's `rotation "0 0 1 <deg>"` angle to get this engine's CCW yaw.
- `crop_grid` moves its sample lattice by less than half a source cell so that every sample lands on a source vertex (never midway between two, which rounding would turn into pairs of equal samples), and returns the centre of the moved lattice as the map origin. Outside the source it clamps each axis to its own extent (non-square sources work), or with `wrap` repeats the source, as the Torque engine tiles a terrain. The crop area is `(cols - 1) x (rows - 1)` cells, matching `map_compile_lib`'s `(grid_width - 1) * cell_mm` convention.
- **Regeneration overwrites** a map's `.json` and `_layer0.png` from scratch. Hand-authored keys (colours, orientation, extra structures, dimensions, bridges, moved bases; see "Hand-edited content") are lost and must be restored from git afterwards.

### Source data (route A, C, D)

No game file is checked in: everything under `maps/classic_import/` is
gitignored, and only the converted PNG / JSON sources are committed (their terrain
and layout come from the games, see `LICENSE.md`). T2 missions
come from `exogen/t2-mapper` (MIT-licensed viewer hosting the extracted
freeware base game and Classic mod files); the T1 missions and terrains come
from the Tribes 1.41 server repository (download under "t1_to_source.py",
"Inputs"); the Tribes: Ascend level bundles are extracted with `ta_dump.ts` into
`maps/classic_import/ta/extract/` (see "ta_to_source.py", "Inputs").

```sh
B=https://raw.githubusercontent.com/exogen/t2-mapper/main/docs/base/@vl2
mkdir -p maps/classic_import/t2mis
curl -fsSL -o maps/classic_import/t2mis/Katabatic.mis $B/missions.vl2/missions/Katabatic.mis
curl -fsSL -o maps/classic_import/t2mis/Katabatic.ter $B/missions.vl2/terrains/Katabatic.ter
curl -fsSL -o maps/classic_import/t2mis/RiverDance.mis $B/missions.vl2/missions/RiverDance.mis
curl -fsSL -o maps/classic_import/t2mis/RiverDance.ter $B/missions.vl2/terrains/RiverDance.ter
for f in DangerousCrossing_nef Raindance_nef; do
  curl -fsSL -o maps/classic_import/t2mis/$f.mis $B/Classic_maps_v1.vl2/missions/$f.mis
  curl -fsSL -o maps/classic_import/t2mis/$f.ter $B/Classic_maps_v1.vl2/terrains/$f.ter
done
```

### Conversion commands

`I=maps/classic_import`; after each group run `gen_sky.py` for the new names,
then `bazel build //maps:all`.

The T1 and T2 inputs can also be taken from local copies instead of the downloads:
`T1` a flat GameData copy, and for T2 a folder `$T2` holding each interior as
`<name>.dif` (a copy stored as `int_<name>.dif` is linked without the prefix),
passed as `--game-data` and `--t2-data`.

Every command converts at the source's own density (no `--upsample`, no
`refine` key); each default variant refines through the `"refine"` key in its
own source folder's manifest.

```sh
# T2: the original missions, converted by t2_to_source.py (inputs under "t2_to_source.py").
# --style-from names the map's own manifest, read before it is overwritten.
T=$I/t2
python3 maps/tools/t2_to_source.py --t2-data $T --mission Katabatic --name t2_katabatic \
    --out maps/t2_katabatic_source --skybox skybox/katabatic_sky.png \
    --style-from maps/t2_katabatic_source/t2_katabatic.json
python3 maps/tools/t2_to_source.py --t2-data $T --mission DangerousCrossing_nef --name t2_dangerous_crossing \
    --out maps/t2_dangerous_crossing_source --skybox skybox/kloofendal_overcast_puresky.jpg \
    --style-from maps/t2_dangerous_crossing_source/t2_dangerous_crossing.json
python3 maps/tools/t2_to_source.py --t2-data $T --mission Raindance_nef --name t2_raindance \
    --out maps/t2_raindance_source --skybox skybox/raindance_sky.png \
    --style-from maps/t2_raindance_source/t2_raindance.json
python3 maps/tools/t2_to_source.py --t2-data $T --mission RiverDance --name t2_riverdance \
    --out maps/t2_riverdance_source --skybox skybox/t2_riverdance_sky.png \
    --style-from maps/t2_riverdance_source/t2_riverdance.json
python3 maps/tools/t2_to_source.py --t2-data $T --mission Scarabrae_nef --name t2_scarabrae \
    --out maps/t2_scarabrae_source --skybox skybox/t2_scarabrae_sky.png
# T2 base-game missions: $T is the flat folder staged under "t2_to_source.py", "Inputs".
for m in Slapdash:t2_slapdash Reversion:t2_reversion Quagmire:t2_quagmire \
         Firestorm:t2_firestorm Desiccator:t2_desiccator DeathBirdsFly:t2_death_birds_fly \
         Damnation:t2_damnation Sanctuary:t2_sanctuary; do
  python3 maps/tools/t2_to_source.py --t2-data $T --mission ${m%%:*} --name ${m#*:} \
      --out maps/${m#*:}_source --skybox skybox/${m#*:}_sky.png
done

# T1: the original missions and terrains, converted by t1_to_source.py.
for m in Raindance:t1_raindance DangerousCrossing:t1_dangerous_crossing \
         Rollercoaster:t1_rollercoaster Stonehenge:t1_stonehenge Scarabrae:t1_scarabrae \
         IceRidge:t1_ice_ridge Snowblind:t1_snowblind; do
  python3 maps/tools/t1_to_source.py --game-data $I/t1gd --mission ${m%%:*} --name ${m#*:} \
      --out maps/${m#*:}_source --skybox skybox/${m#*:}_sky.png
done

# Tribes: Ascend: the extracted level bundles, converted by ta_to_source.py (inputs under
# "ta_to_source.py"). --style-from names the map's own manifest, read before it is overwritten.
A=$I/ta/extract
for m in Katabatic:ta_katabatic Raindance:ta_raindance DangerousCrossing:ta_dangerous_crossing \
         ArxNovena:ta_arx_novena Drydock:ta_drydock \
         BellaOmega:ta_bella_omega Permafrost:ta_permafrost \
         SunStar:ta_sun_star Terminus:ta_terminus; do
  python3 maps/tools/ta_to_source.py --ta-data $A --level TrCTF-${m%%:*} --name ${m#*:} \
      --out maps/${m#*:}_source --skybox skybox/${m#*:}_sky.png \
      --style-from maps/${m#*:}_source/${m#*:}.json
done
```

The TA fit runs a pool of `os.cpu_count()` workers; on a machine with under 16 GB free, prefix the
conversion command with `PYTHON_CPU_COUNT=4` (Bella Omega then needs about 6.5 GB).

Gotchas:

- Route D (`ter_to_source.py --r16`) converts no shipped map; it crops a stub mission at a chosen pitch and stays for experiments.

### Hand-edited content

These live only in the checked-in classic sources (the default variants inherit them) and are lost by a re-conversion. The T1, T2 and T:A classic sources have none. `t1_scarabrae`, `t2_riverdance` and the T:A sources are exactly what today's conversion commands write (the T2 and T:A colours and sun are carried over by `--style-from`); the other eight T1 and T2 sources stay as checked in, written by the earlier rules of these converters, until they are regenerated. The T2 bake orientation is the converter's `rotate_quarter_turns` (team 1 south), applied on purpose.

- `rotate_quarter_turns` on `rolling_hills`.
- `raindance_t1` has its own source, `maps/raindance_t1_source/`: the `t1_raindance` conversion with each base as one block running into a round back of its width without foundation, each flag tower as one tapered box from the ground to its top with a room and a door cut in at balcony level, a flat balcony and a railing round it, the pagodas as a roof over a 45° bevelled base, and each bridge pillar as one piece under the roof's slant. A re-conversion of `t1_raindance` does not reach it.
- `raindance_t2` has its own source, `maps/raindance_t2_source/`: the `t2_raindance` conversion with each base closed (no entry, no interior) between its wing ramps and ending in a round back of the base's width, each flag tower as one tapered box from the ground to its top with a room and a door cut in at deck level, a one-piece deck and a railing, the pagodas as a roof over a 45° bevelled base, the side tower's legs as one piece each, and each bridge pillar as one piece. A re-conversion of `t2_raindance` does not reach it.
- `raindance_ta` has its own source, `maps/raindance_ta_source/`: the `ta_raindance` conversion with each base as one closed block running into a round back with three ramps in front and six one-piece antennas, each flag tower as one tapered box with a room and a door cut in at deck level, a one-slab deck and a flat railing, the pagodas as a square roof over a 45° bevelled base, the vehicle pads as flat discs bevelled into the ground, the forward towers as a box with a slanted roof wedge, a side-tower wedge, a ledge and one antenna, the heaps as round frustum foundations, and the bridge as one deck with two rails, eight pillars and a roof of two bars with crossbars. A re-conversion of `ta_raindance` does not reach it.
- `dangerous_crossing_t1` has its own source, `maps/dangerous_crossing_t1_source/`: the `t1_dangerous_crossing` conversion with each base as one tapered box with cuts (flag tunnel, niches, shaft, roof tunnel), the pagodas as a roof over a 45° bevelled base on a straight skirt set into the terrain, and each bridge block as a deck filler with two poles. A re-conversion of `t1_dangerous_crossing` does not reach it.
- `dangerous_crossing_t2` has its own source, `maps/dangerous_crossing_t2_source/`: the `t2_dangerous_crossing` conversion with a roof tunnel cut through each base's roof, each bridge as one straight deck with two railings over its round head discs, and the pagodas as a roof over a 45° bevelled base on a straight skirt set into the terrain. A re-conversion of `t2_dangerous_crossing` does not reach it.
- `katabatic_t2` has its own source, `maps/katabatic_t2_source/`, generated from `t2_katabatic` by `gen_katabatic_t2.py` (`--check` in `//maps:katabatic_t2_gen_check_test`; rerun it after a reconversion of `t2_katabatic`). It contains:
  - each main base as a diagonal-cut plate bevelled 45° on a straight skirt, with a uniform 1 m fence;
  - two point-symmetric buildings, each with a lower room entered under its porch and an upper room in a symmetric roof, reached by an entry in the roof's 45° face, with a window that every suit can shoot through but not pass and a drop hole into the lower room;
  - one tunnel under the flag from ramp hole to ramp hole;
  - the vehicle pads with one ramp, plain rails with three teeth and a back wall;
  - the side towers with a top deck and two half-disc balconies.

  The terrain holes under the bases are gone. A reconversion of `t2_katabatic` reaches it only through the generator.
- `dangerous_crossing_ta` has its own source, `maps/dangerous_crossing_ta_source/`: the `ta_dangerous_crossing` conversion's bridge deck with each base as a lower frustum, a box and a roof frustum with corner buttresses, a plus-shaped tunnel, two wedge balconies and a roof tunnel to the flag, each pier as one box, and the pagodas as a square roof over a 45° bevelled base. A re-conversion of `ta_dangerous_crossing` does not reach it.
- `katabatic_ta` has its own source, `maps/katabatic_ta_source/`: the `ta_katabatic` conversion with each base as one plate bevelled into the ground, a solid flag building with four quarter-pyramid corner pylons, a side tower as one tapered box whose top band is cut into four corner columns under a block and a pyramid, a tilted bridge deck from the tower's arch floor to the roof with four quarter-pyramid posts, and the vehicle pads as flat discs bevelled into the ground; the low slab east of each heap is gone. The sniper towers are one tapered box each with a room cut out of its top band and a pyramid on top; the centre towers are the same, larger, with a hollow behind four doors at the bottom and a shaft from the hollow up to the room. The heaps in front of the bases and the stepped pile at team 2's pad are rock features of a few stacked stones; the gullies under the heaps are plain terrain. A re-conversion of `ta_katabatic` does not reach it.
- `arx_novena_ta` has its own source, `maps/arx_novena_ta_source/`: the `ta_arx_novena` conversion with each base as one podium with a chamfered top edge, cut back at the front to a 61 m apron in front of the passage under the flag, under a solid main building whose flag deck is bevelled from the turrets to the walls and notched at the front between the inner buildings, two inner buildings with frustum roofs and a corridor through both at flag level, four corner turrets, the three slim towers and the two kiosks off the plaza as a box with a frustum roof, the annex with a frustum roof and its link, a back entrance block, on the corner plaza one deck with a pagoda by the vehicle pad, a house, and a round plate inside the aqueduct bend, and the vehicle pads as flat discs with a bevelled edge. The aqueduct is a 7.5 m half pipe with a flat 3 m ledge each side and walls straight down, on block piers with one tube arch per bay; both open ends finish in a solid block that stands 2.3 m over the ledges and hides the hill's cut, its outer faces run smooth to the ground, and the three jumps are solid ramps from the trough floor; the four gates are block towers with frustum roofs and a flat bridge. Each jump is a slanted ramp, a short flat part and a slanted ramp; the buildings along the centre aqueduct are one block per building with its roof, standing beside the trough on side arcades where the ground falls away, with two bridges across. Houses are a block with a gable roof, the two mini bridges a deck from bank to bank on one arch whose crown is the deck and whose ends run into the ground, every ruin piece one box or column, and the puddle patches and their voxel rims are gone. The two side towns are one layout, the -x town the point image of the +x town: the crawl space under the 58 m plaza is one solid block, and the alley from that plaza up to the 88 m deck is one 32° ramp that fills the alley from wall to wall, and the town's front to the plaza is one block from the strip building to the ramp entry. A re-conversion of `ta_arx_novena` does not reach it. The terrain carves under the aqueduct stay 2 cm inside its outer faces and edges (each bend's carve is one polygon following the curve in steps under 1°, so its cut face has no seams), so no slit opens beside the ledge.
- `rolling_hills` spawn zones: north zone team 2, south zone team 1. `cave` spawn triangles are south and north (`gen_cave.py`).
- `"stars": false` on the day and overcast skies.

## Widen spawn zones

`python3 maps/tools/widen_spawn_zones.py [--check] MANIFEST_JSON...` widens the team-1 and team-2 spawn zones of two-team manifests so a respawn spreads over the back field. It does not touch zones of other teams or any other key.

Rule, per team (axis = x when the flag-to-flag vector is mostly along x, else y; "front" is the zone edge facing the enemy flag):

- width across the axis = max(current width, 2/3 of the play area's extent across the axis);
- depth along the axis = max(current depth, 2/3 of the distance from the front edge to the play edge behind the base);
- the front edge stays where it is; the zone is centred across on its old centre, shifted inward the least amount that keeps it inside the play area;
- the play area is `play_bounds` (rectangles only) when present, else the heightmap extent;
- a team already meeting both minimums within 1 mm is left as is, and a team that does not must have one axis-aligned rectangle zone, else the tool exits 2.

Without `--check` it rewrites the manifests that change (indent 2, trailing newline); with `--check` it only lists them and exits 1 if any would change. `//maps:widened_spawn_manifests` lists the 24 two-team sources it governs (every source with a team-1 and a team-2 flag stand except `ubd_tutorial` and `ubd_slice_valley`).

Rerun it after `--rezone` or after reconverting a classic map: `ter_to_source.py` still writes the narrow `spawn_boxes` rectangle.

## ta_to_source.py

Converts one Tribes: Ascend CTF level, extracted from the game files, into a
`<name>_source/` directory: the terrain at its own 5.12 m samples, the terrain
holes as void carves, the flag stands on their floor, spawn zones, the play
bounds, the buildings as fitted boxes, tapered boxes, wedges and frustums
(`mesh_fit.py`), the buildings a ride band reaches (and a terrain sculpt mesh
the merge gate refuses) as 1 m and 2 m voxel boxes (`mesh_solid.py`), every
rock and cliff that shows above the terrain as an unstructured terrain feature
of tilted boxes (`ta_rocks.py`), Drydock's corvettes as cylinders and Arx
Novena's aqueduct as one ride of trough arcs and level bends. A terrain sculpt
mesh that caps the terrain is merged into the heightmap. Foliage and water are
left out, and so are rocks rising less than 0.5 m above the terrain.

### Inputs

`ta_dump.ts` runs inside the Tribes_Ascend_Reborn importer (`tools/ta-import`,
Apache-2.0): copy it into that importer's `src` folder and run
`node --import tsx tools/ta-import/src/ta_dump.ts <TribesGame/CookedPC> maps/classic_import/ta/extract TrCTF-ArxNovena TrCTF-Drydock TrCTF-Katabatic TrCTF-DangerousCrossing TrCTF-Raindance TrCTF-BellaOmega TrCTF-Permafrost TrCTF-Stonehenge2 TrCTF-SunStar TrCTF-Terminus`.
`TrCTF-Stonehenge2` dumps but does not convert to a shipped map: its bases come out hanging off the slope.
Per level it writes `<level>.heights.f32` (float32 little-endian metres, index
`j * res_x + i`) and `<level>.ta.json` (terrain grid and hole vertices, gameplay
entities, every colliding mesh once and its placed instances as 3x4 matrices),
all in the importer's frame: metres, y up. Nothing of it is committed.

The `.ta.json` keys `ta_to_source.py` reads:

- `terrain`: `res_x`, `res_z` (sample counts), `cell_x`, `cell_z` (metres), `origin_x`,
  `origin_z` (the position of sample (0, 0)), `heights` (the `.heights.f32` file name, next to
  the json), `holes` (hole vertex indices k, i = k mod res_x, j = k div res_x).
- `entities`: objects with `kind` (`flag_stand` is read; others are ignored), `team` (0 or 1),
  `x`, `y`, `z` (metres) and `yaw`.
- `meshes`: objects with `name`, `hidden`, `force_field` (booleans), `positions` (flat x, y, z
  list) and `indices` (flat triangle list).
- `instances`: objects with `mesh` (an index into `meshes`) and `m` (12 numbers, the 3x4
  row-major placement matrix).

### CLI

```sh
python3 maps/tools/ta_to_source.py --ta-data DIR --level TrCTF-<Level> --name ta_<map> \
    --out maps/ta_<map>_source --skybox skybox/ta_<map>_sky.png [--style-from MANIFEST]
```

It prints `ta_to_source: grid CxR, bounds X x Y m, buildings B instances, solids N (fitted F), features G (blocks L), cylinders K, troughs T, bends E, carves H`
(B no rocks and no merged sculpt mesh, N the building solids written, F those from the fit path, G the feature entries written and L their blocks) and exits 0; on a bad command line, a missing or malformed bundle, or any check
below failing it exits 2 with `ta_to_source: <message>` on stderr.
`--style-from` copies layer 0's colours and fade keys and the skybox stars and
sun, as for `t2_to_source.py`. One map takes 2.5 to 13 minutes (16 workers).

### Rules

1. Frame: an importer point (x, y, z) is ours (x, -z, y); an instance's points are `m · (p, 1)` then that map. Bundle team 0 is team 1, team 1 is team 2.
2. Terrain: `cell_x` must equal `cell_z`. Sample (i, j) lies at ours (origin_x + i·cell, -(origin_z + j·cell)); grid row 0 (south) is j = res_z - 1. Manifest x/y are relative to the grid centre. Every z is raised by z_off = -floor(min height) whole metres; a height unit is round((h + z_off) · 32), at most 65535 (`z_zero_mm` 0, `z_step_mm` 31.25). `cell_size_mm` is 5120.
3. Play bounds: exactly four `SM_CreativityWall` instances; `play_bounds` is the rectangle of their AABB centres.
4. Instances, first match: hidden or force field, centre outside the bounds, or largest extent under 3 m: skipped; foliage and rock names skipped (but see rock features, rule 5); names containing `water` (any case) skipped; `_HP` names are half pipes, except names containing `aquaduct` (Arx Novena's aqueduct bodies, which are buildings); corvette and `ShipPart` names are hulls; names ending in `_WW_Ramp` are ride ramps; other names containing `_WW` (Arx Novena's waterway pieces) are ride sections; everything else is a building.
5. Rock features: a rock or cliff instance (rock name, not a foliage name) that passes the first three tests is a rock; no rock is ever a building solid. A rock whose AABB top rises at least 0.5 m above the highest terrain height (before the sculpt merge, rule 12) at the nine points {lo, mid, hi} x {lo, mid, hi} of its x/y AABB becomes one `features` entry, in instance order; a lower rock gives nothing.
   - Look: `cliff` when the mesh name contains `cliff` not followed by `bldg` (any case), else `rock`; no `seed`, no colours.
   - Cover (`ta_rocks.asset_cover`), once per mesh: cells of the mesh in its own frame at a cell of the largest extent / 12, capped so a cell is at most 4 m in the world at the largest scale of the instances using it (inside cells by ray parity for a closed mesh; a mesh with an open component takes `mesh_fit.mesh_cells` with every cell column filled from its lowest to its highest cell, so an open rock is solid); the boxes of the six merge partitions are the candidates, and the box adding the most uncovered cells is taken until 90 % of the cells are covered.
   - Blocks (`ta_rocks.place_cover`): each cover box placed by the instance as a `box` with `yaw_deg`, `pitch_deg` and `roll_deg` (a mirrored instance flips one box axis), half extents scaled per axis, `ground_relative` false.
   - Support: a building that rests on a feature rock (x/y AABBs overlap within 0.5 m each, the rock's bottom below the building's and its top reaching to 1 m under it; a contact column is a 1 m column where a surface cell of the rock lies within 2 cells under the building's lowest surface cell) gets untilted support blocks of that feature wherever the feature's blocks top out more than 0.5 m under the building there: the columns needing support merged into rectangles, each from the building's lowest bottom over its columns down into the rock's top cell (at least 1 m tall). A rock resting on another rock gets no support.
   - Burial, carrying and headroom: each feature's blocks go through `drop_buried` against the carved terrain, then the seating of rule 12; then a feature is dropped when it touches nothing (`carried_features`): it stays when a point sampled on its blocks' faces lies at most 1 m above the terrain (or below it), or lies on its vertical line inside, or at most 1 m above, a box structure or a block of a kept feature (so a rock that rested only on a mesh this converter does not route goes); then `clear_flag_headroom` (features are never flag floors); a feature left without blocks is dropped.
6. Ships: hull instances cluster when their AABBs lie at most 2 m apart; a cluster at least 50 m long becomes a closed cylinder arc along its principal axis; shorter clusters are buildings. Arc fields: `center_mm` the fit centre, `yaw_deg` = fit yaw - 90 (the arc extrudes along local y), `length_mm` the fit length, `radius_mm` r = (W + H)/4, `sweep_deg` 360, `concave` false, `thickness_mm` r - 1 m (a 1 m core), `ground_relative` false. The cylinder's space is cut out of the voxel boxes (rule 12): a box passing through it is split into the part below and the part above, and a box wholly inside it dropped (axis-parallel cylinders split a box's footprint at the cylinder's sides and ends first).
7. The ride: the half pipes and the waterway half sections become one network of concave trough arcs (the lower segment of an 11 m circle whose chord is the half pipes' median rim chord) and level bends.
   - Sections: a ride section's axis is its local x axis in our frame (reversed when the instance is mirrored), its origin the instance translation. Sections spanning at most 10.5 m along their axis pair up when two lie at one origin (within 0.05 m), with parallel axes (within 0.57 degrees), one mirrored; every other section (the diagonal corner pieces, the one-sided pieces, the grate) is dropped.
   - Lines: the pairs and the half pipes join axis lines (parallel, offset at most 0.2 m); their spans along a line merge into intervals (gaps up to 0.1 m).
   - Profile runs: each interval's floor is sampled every 0.5 m (the highest mesh triangle 0.3 m either side of the axis) and split greedily into runs whose samples lie within 0.05 m of the run's chord line; the end runs reach the interval ends; a run rising at most 0.05 m end to end is made level at its mean height. Each run is one arc whose axis lies at the sampled floor plus the network's axis offset (the median over the half pipes of their fitted axis height minus the sampled floor).
   - Corners: two interval ends on perpendicular lines whose runs slope at most 0.07, whose floors agree within 0.05 m and whose lines meet ahead of both ends at distances agreeing within 0.5 m (at most 40 m) become one level 90 degree bend of radius their mean distance, joining both ends.
   - Arc fields: `center_mm` the axis at mid-length, `yaw_deg` = direction - 90, `length_mm`, `radius_mm` 11000 (the ride surface), `sweep_deg` the chord's angle, `sweep_start_deg` = -`sweep_deg` / 2 (opening upward), `concave` true, `slope`, `ground_relative` false. Bends carry the same cross-section with `bend_radius_mm` and `bend_deg` 90.
   - Thickness: one for the whole network, the median over its arcs of the depth that reaches the building voxels under each (the median, over samples every 2 m along the centre line, of the distance from the ride floor down to the highest voxel under it, at least 1 m, searched to 16 m), at most the bend radius - 11.01 m, at least 1 m; so the shell sits on the viaduct's deck and its arches stay open. A bend whose radius is below 12.01 m (11 m + 1 m + 0.01 m) fails the conversion.
   - Viaduct: triangles wholly more than 1.5 m below the ride floor (a 1 m shell with half a metre to spare, not the network thickness) stay buildings: for a half pipe below its own fitted floor, for a pair below the network's ride floor at that point.
   - Band cut: every arc's and bend's open trough space (inside the 11 m ride circle, below the rim chord) is cut out of the voxel boxes (rule 12), so boxes above the rims stay whole and those under the trough end at the ride surface; boxes in a bend's quadrant are split on 4 m lines first.
   - Carves: each arc is cut along its axis into 8 m segments, and each segment's chord-wide rectangle, grown by 0.25 m on every side, becomes a void `z_span` region from 0.5 m under its lowest ride floor up to the sky; each bend gives 8 sector polygons over the same width, from 0.5 m under its ride floor; neighbouring sectors overlap by 0.5 m at the inner rim. They are written after the hole carves.
   - Ramps: each becomes one arc fitted to its own mesh as above, with its own thickness; it lies inside the network trough, so it cuts and carves nothing, and its remaining triangles are dropped.
8. Buildings: every building triangle counts for the ride thickness (rule 7), but the solids come from two paths.
   - Fit path: one triangle group per building instance, per short hull cluster (rule 6) and per half pipe's and section pair's kept viaduct triangles (rule 7), except the groups of rule 12. `mesh_fit.fit_world` turns each group into its 1 m solid (closed components by ray parity, thin closed parts and open sheets by their own cells) and fits the union with `interior_fit.fit_pieces` in 128 m tiles with a 24 m overlap: boxes, tapered boxes and wedges, yawed where the building is yawed, and frustums for round towers. A box candidate is judged by its raster IoU (`raster_judge`): the region's cells over the 1 m lattice cells whose centres lie in the tight yawed box around them, so a solid diagonal wall scores as well as an axis one and fits as one yawed box. Rooms whose openings are all under 6 m are filled, except in a flag's open region (the voxels whose centre lies within 40 m horizontally of a flag stand and from 5 m below to 20 m above it), where only fully enclosed rooms are filled; the empty space about each stand stays open. The pieces are written by `classic_placement.place_fitted`, every float rounded to three decimals.
   - Voxel path: the groups of rule 12 (never a rock). Their 1 m surface voxels become absolute boxes (`building_boxes`): voxels in a flag's open region go through `tiled_shell_boxes` with no opening fill and a 1 m merge, every other voxel with its defaults (256 m tiles, 24 m overlap, one global z lattice, openings under 6 m filled, 2 m merge).
9. Flags: exactly one `flag_stand` per team, none more than 0.5 m under the terrain. After the low patches go, each flag stands on its floor among all solids, fitted and voxel: the highest surface from 1.5 m below to 0.5 m above the stand that carries the 1.5 m stand disc (`classic_placement.flag_floor` with `below_mm` 1500; TA stands sit about 1.2 m above their floor). There is no pedestal. A flag whose floor is the terrain gets a pad (`classic_placement.flag_pad`: an untilted box the stand disc's size, its top 0.3 m above the highest terrain under it and its bottom 1 m below the lowest) and stands on its top. A flag with no such floor fails the conversion.
10. Holes and terrain: a hole square gets no carve when one of its four corner nodes was raised by the sculpt merge (rule 12), or when a rock (rule 5, feature or not) overlaps it in x/y with its bottom below the terrain at the square's centre + 1 m (the rock or the sculpt fills that hole). Every other hole vertex's square becomes a void `z_span` carve over open space under it (`t2_to_source.hole_carve`, reading the voxel boxes after the bands and the fitted boxes without top insets). A solid is kept only when its top lies above the carved terrain somewhere under its footprint (`classic_placement.drop_buried`). A fitted piece copied into team 2's base square and its original in team 1's go together: both stay unless both are buried (`drop_buried_twins`). Then low patches go, among the voxel boxes only: a connected group of touching voxel boxes is dropped when every one of its boxes has its top less than 1.5 m above the highest carved terrain under its footprint (`drop_low_patches`), so flat box tops that only break through a slope are removed while base floors that anything stands on stay. The 3 m headroom column over each flag's floor is cleared (`classic_placement.clear_flag_headroom`); spawn zones follow `spawn_boxes`; `rotate_quarter_turns` puts team 1 south.
11. Twin bases (`symmetry_mode`, `copy_base`, `copy_base_pieces`): the candidates are a point reflection about the flags' x/y midpoint, and a mirror in x (or y) about it when the flags lie on a line within 0.5 degrees of the x (or y) axis. A building instance (names ending in `_BSP` ignored) whose AABB centre lies within 60 m of a flag is paired when an instance of the same mesh has its centre within 0.5 m of the image, horizontally and in z. The candidate with the largest paired fraction wins if that fraction is at least 0.8. Then team 2's base square (120 x 120 m, the image of the square about team 1's flag) is replaced by the image of team 1's square. Voxel boxes are cut at its edges, those inside dropped, and the parts of the boxes in team 1's square mirrored in; this runs right after the voxel boxes are made, before the cylinder and ride bands, so the bands, carves and burial rules see the copied bases. Fitted pieces go by their centre alone: those centred in team 2's square are dropped and those centred in team 1's square mirrored in (`mesh_fit.image_piece`: yaw and top insets follow the reflection), before placement. The base squares must not overlap.
12. Terrain sculpt and voxel routes: the building instances whose mesh name ends in `_bsp` (any case; each map's one terrain sculpt mesh, `<Map>_Ter_bsp`) go to the merge gate (`ta_rocks.sculpt_merge`). At every terrain sample their triangles' heights are collected; the sample is raised when the top one lies more than 0.5 m above the terrain, and a raised sample is a cave when two of its sculpt layers above the terrain + 0.5 m leave a gap of 2.5 m or more. When at least one sample inside the play bounds is raised and at most 2 % of the raised samples inside the bounds are caves, every raised sample takes its top height (so the png, burial, carves and flag floors see it) and the sculpt instances become nothing else; then every untilted, untapered box (building solid or feature block) whose footprint lies within one terrain cell of a raised sample and whose bottom hangs at most 1 m over the lowest carved terrain under it gets its bottom lowered to that terrain, its top kept (`seat_on_merged`: what stood on the sculpt's voxel floor stands on the merged ground); otherwise the heights stay and the sculpt instances take the voxel path. Every fit group whose AABB, grown by 2 m on every side (`GROUP_BAND_MARGIN_M`), a cylinder band (rule 6) or a ride arc or bend band (rule 7) reaches (`meets_band`) takes the voxel path too; the bands then cut those voxel boxes as before. The margin covers how far a fitted piece reaches beyond its group's AABB: its cells lie within 1 m of it, and a face snap moves at most 0.5 m. Every structure from this path is an axis-aligned box with no yaw and no top inset.

## t1_to_source.py

Converts an original Tribes 1 mission into the source format above, reading
the terrain, flags and interiors from the Tribes 1 files themselves. Stdlib
only. Helpers: `darkstar_volume.py` (LZH, PVOL/zip volumes, `.dtf`, `.dtb`,
`.dis`, `.dig` decoders), `interior_solid.py` (the interiors' BSP decoders and
their outer-shell boxes), `interior_slopes.py` (the box and slope-wedge
shapes), `interior_fit.py` (the fitted shapes) and `classic_placement.py`
(interior placement, the burial drop, flag floors and headroom, twin flags,
quarter turns and flag stands).

### Inputs

Per map, from the Tribes 1.41 `GameData` tree: `missions/<Map>.mis` (text
mission; Raindance's is `Raindance.MIS`), `missions/<Map>.ted` (terrain
volume), `missions/<Map>.zip` (the map's `.dis` interior shapes), and
`human1DML.zip` and `lushDML.zip` (the `.dig` geometry). Nothing is checked in.

```sh
GD=https://raw.githubusercontent.com/shaykbake/Tribes-1.41-Server/HEAD/GameData
mkdir -p maps/classic_import/t1gd/missions
for m in Raindance.MIS DangerousCrossing.mis Rollercoaster.mis Stonehenge.mis Scarabrae.mis \
         IceRidge.mis Snowblind.mis; do
  curl -fsSL -o maps/classic_import/t1gd/missions/$m $GD/missions/$m
done
for m in Raindance DangerousCrossing Rollercoaster Stonehenge Scarabrae IceRidge Snowblind; do
  curl -fsSL -o maps/classic_import/t1gd/missions/$m.ted $GD/missions/$m.ted
  curl -fsSL -o maps/classic_import/t1gd/missions/$m.zip $GD/missions/$m.zip
done
for z in human1DML.zip lushDML.zip; do
  curl -fsSL -o maps/classic_import/t1gd/$z $GD/$z
done
```

### CLI

```sh
python3 maps/tools/t1_to_source.py --game-data maps/classic_import/t1gd \
    --mission Raindance --name t1_raindance --out maps/t1_raindance_source \
    --skybox skybox/t1_raindance_sky.png
```

`--game-data` is searched by case-insensitive file name, first in
`missions/`, then at the top (a `GameData` tree or a flat copy both work).
`--skybox` is written verbatim as `skybox.equirect`. Prints one line: the
terrain block's height range, the grid size, the interiors kept and skipped
and the interior structures written (`interiors kept K skipped S, boxes B,
wedges W, frusta R, fitted N`: K counts the non-rock interiors with at least
one structure in the manifest, S every other placed interior, B the interior
boxes including tapered boxes, W the interior wedges, R the interior
frustums, N the interior files that use the fitted shapes; then `fragments
dropped F`). Every manifest structure is an interior's; there are no
pedestals.
Exit 0 on success, 2 with a message on any input or validation error,
including a flag with no floor (`flag ... has no floor within`, Rule F) and a
flag sealed inside an interior (`flag ... is sealed inside interior`, Rule F).

### Rules

- Terrain: the `.ted` holds `<stem>.dtf` (index: `unit` = 1 << scale metres
  per square, block map) and `<stem>#<n>.dtb` (one block of `size` squares; `n` is the block-map value).
  Exactly one distinct block is supported; it repeats endlessly from the
  `SimTerrain` position.
- Crop: the `MissionCenterPos` rectangle grown by 64 m per side and snapped
  outward to the terrain lattice; heights sampled at lattice points, no
  interpolation; row 0 south; the map origin is the crop's centre;
  `cell_size_mm` = `unit` x 1000.
- Height encoding: `z_step_mm` 31.25; `z_zero_mm` = 1000 x floor(lowest
  height in m) when that is negative, else 0; a level above 65535 is an error.
- Interior shapes, once per interior file (`interior_fit.classic_shapes`):
  rocks (`classify_interior`) are skipped. Each other `InteriorShape` loads
  its `.dis` (from `<Map>.zip`, then every other zip) and the first `.dig` it
  lists; a missing one, or one whose `ITRGeometry` BSP does not decode, is an
  error. Every file uses the fitted shapes (Rule S, `classic_shapes` has no
  other result). The legacy shapes below and Rule W
  (`interior_slopes.interior_shapes`) are no longer written by the
  converters; their text describes the functions as they stand. Legacy
  shapes: the BSP is sampled into 1 m cells (a cell is solid when any of its
  eight sample points at 0.25/0.75 m is), padded by `VOXEL_PAD_CELLS` 8 empty
  cells per side. The outer shell then fills every empty cell a cube of
  `SHELL_OPENING_M` 3 m cannot reach from outside, so arches, gaps under
  bridges and overhangs stay open while rooms behind openings narrower than
  3 m fill. The shell is coarsened to `SHELL_CELL_M` 2 m cells and merged
  greedily into boxes in each of the six axis orders (`MERGE_ORDERS`); the
  order with the fewest boxes wins, ties to the first. Each box's faces are
  then tightened on a `TIGHTEN_STEP_M` 0.25 m lattice to half a step beyond
  the outermost solid sample, snapped to an axis-aligned BSP plane within
  half a step, and clipped to the interior's bounds; a face lying on another
  box's face keeps that shared seam, so no slit opens between boxes. The
  boxes partition the shell (no overlaps). Openings are kept at 2 m
  resolution only. Sloped surfaces become 2 m steps, except the slopes of
  Rule W.
- Rule W, slope wedges (`interior_slopes.py`, local unscaled frame, once per
  interior file): `slope_wedges` fits a wedge to each visible, axis-aligned
  slope that faces up and is at most `WEDGE_MAX_SLOPE_DEG` 89 degrees steep,
  or faces down and is at most `WEDGE_MAX_DOWN_SLOPE_DEG` 89 degrees steep.
  W1: the faces of the solid BSP cells (`leaf_faces`) with
  `cos(89 degrees) <= n_z < WEDGE_FLAT_NZ` (1 - 1e-4) or
  `cos(89 degrees) <= -n_z < WEDGE_FLAT_NZ`, and a horizontal direction within `WEDGE_AXIS_TOL_DEG` 0.1 degrees of x or
  y. W2: a face takes part when at least `WEDGE_VISIBLE_MIN` 0.5 of its area
  is visible, a sample (`face_samples`: fan triangles split into k x k parts,
  k from `FACE_SAMPLE_STEP_M` 1 m edges, at most `FACE_SAMPLE_CAP` 24)
  being visible when the point `VISIBLE_PUSH_M` 0.01 m out along the normal
  is open air: not BSP solid, and in a 1 m cell the shell flood reached
  (shell 0), or in the raw solid cell holding the surface with a reached
  neighbour cell. Air the shell filled (under a sealed roof, in a sealed
  room) is not open, so such slopes are hidden. W3: faces group by plane.
  W4, W5: each plane's faces are
  rastered into `WEDGE_RASTER_M` 0.5 m cells and the cells merged greedily
  into rectangles. W6: rectangle ends snap within `WEDGE_SNAP_M` 0.5 m to
  axis-aligned BSP planes (a slope end to where a horizontal plane meets the
  slope). W7: candidates largest first. W8: a candidate is rejected below
  `WEDGE_MIN_SIDE_M` 0.1 m, `WEDGE_MIN_AREA_M2` 2 m2 or a rise of
  `WEDGE_MIN_RISE_M` 0.5 m, or when its column (footprint x [z_lo, z_hi])
  overlaps an accepted one; it is accepted when, on a `WEDGE_LATTICE_M`
  0.5 m lattice over its column (points within `WEDGE_SLOPE_SKIP_M` 0.05 m of
  the slope skipped), at least `WEDGE_SOLID_MIN` 0.95 of the points on the
  solid side of the slope (below an upward slope, above a downward one) are
  shell solid and 0.95 of those on the other side are open air, and (rule A)
  no point of the 0.25 m tightening lattice inside the column on the air side
  of the slope by more than `WEDGE_SLOPE_SKIP_M` is shell solid, so the solid
  standing on a slope is never swallowed by its column; otherwise it is
  split in halves along the slope (rise >= 1 m and length >= 1 m) or across
  it (width >= 2 m) and the halves are tried, else rejected. Without a wedge
  an interior keeps exactly its box output above. With wedges, `cut_boxes`
  cuts every wedge column out of the merged 2 m boxes, drops the pieces
  holding no solid point of the 0.25 m lattice outside the columns, joins
  pieces back where they share a whole face, and tightens them as above
  (points inside a column count as empty, column faces are snap
  coordinates, and a face lying on another box or on a column keeps its
  place, so boxes and wedges partition the shell without slits). A wedge
  with a box over its slope (overlapping its footprint and, upward, with its
  bottom below the column top + 0.25 m and its top above z_lo; downward, with
  its top above z_lo - 0.25 m and its bottom below z_hi) is covered (rule B):
  it is replaced by its parts outside the first covering box's footprint (the
  bands across the slope at full length, then the parts along the slope in
  the middle band), each kept when it passes the size minima, the lattice
  test and rule A, and the cut is redone until no wedge is covered, so no
  empty slot stays between a slope and a box resting on it. Slopes steeper
  than 89 degrees, slopes more than 0.1 degrees off the axes, hidden slopes
  and the covered parts of slopes stay 2 m steps. Thickness is judged by
  the lattice test only, per rectangle tried: the solid under a candidate or
  split piece must reach down to that piece's own low end height over its
  footprint. A slab over air therefore becomes a run of wedges on split
  pieces whose rise fits in the slab's vertical thickness (a 0.5 m slab at
  30 degrees, 0.577 m vertical, gives wedges on 1 m pieces), and the same
  slab over solid ground gives one wedge.
- Rule S, fitted shapes (`interior_fit.py`, local unscaled frame, once per
  interior file). The fit reads only an occupancy grid, its source planes
  (here the BSP's node planes) and the bounds, plus `tighten_box` for the
  pool, so it can serve other voxel sources. The target is the outer shell
  above (1 m cells, openings under 3 m filled) with the empty space around
  the file's flag points kept open (`open_flag_space`): from the 1 m cell
  1 m above each flag point, every raw-empty cell connected to it within
  `FLAG_OPEN_RADIUS_M` 8 m horizontally and from 0.5 m under the flag to
  `FLAG_OPEN_HEIGHT_M` 12 m above it is empty again, and no piece may hold
  such a cell's centre.
  1. Round extraction: groups of source planes at one tilt that are all
     tangent to one vertical cone or cylinder (at least 5 off-axis azimuths
     spanning 120 degrees, within 0.1 m) give its axis; every 1 m layer whose
     disc is at least 90 % solid and whose outside ring is at least half open
     air becomes part of a frustum, and those cells leave the fit. The file
     keeps this when the frustums put at least `ROUND_MIN_SURFACE_M2` 20 m2
     of round surface in open air (per layer 2 pi r times the open share of
     its outside ring), whatever it costs in pieces around them: replacing
     stepped round faces outranks the piece count. An extracted frustum never
     holds the centre of a cell of the flags' open space.
  2. The shell's 6-connected regions are fitted top down: per region the
     candidates in the frame yaws (0, the two most frequent wall yaws of the
     vertical planes, and the region's own minimum-area-rectangle yaw moved
     to a nearby plane azimuth) are a box, a tapered box (pyramids and
     inverted pyramids as one piece), a cylinder and a frustum (round
     regions; never for a file placed tilted) and a wedge. The candidate
     with the best IoU is taken when it reaches `FIT_IOU_MIN` 0.90, or
     `PLANE_IOU_MIN` 0.80 for a box or tapered box whose four sides each lie
     on a source plane, and covers no through-passage (the empty cells inside
     it form no connected group touching both its lowest and highest 1 m
     layer along a frame axis), so arches and tunnels stay open.
  3. Otherwise the region is cut where its halves fit best (of the largest
     extent-profile break and the largest slab-count jump per axis) and the
     halves are fitted again; a region under `SPLIT_MIN_M3` 64 cells or at
     `SPLIT_MAX_DEPTH` 8 cuts goes to a pool. For T1 and T2 interiors
     (`classic_shapes`) the pool becomes facet slabs (`interior_slabs.py`,
     below); for other voxel sources (`fit_pieces` without `slab_pool`, as
     `mesh_fit.py` calls it) it is coarsened to 2 m (1 m next to the flags'
     open space), merged best-of-six and tightened like the legacy boxes,
     keeping the faces that touch another piece.
  4. Faces with no solid just beyond them move onto the original surfaces:
     a side of a box or tapered box takes the source plane that best fits
     the region's surface on that side (azimuth within 3 degrees, slope
     within 20 degrees, RMS within `SNAP_MAX_M` 0.5 m), offset and slope, so
     stacked pieces on one sloped wall share its plane; bottoms, tops, wedge
     faces and frustum heights snap to the plane within `SNAP_ANGLE_DEG`
     1 degree and 0.5 m of the face's expected surface (the fitted face less
     the voxelisation's outward bias: 0.25 m for a bottom or top). A tapered
     top is at least `TAPER_MIN_TOP_M` 0.1 m wide per axis.
  5. Of the pieces only the connected group (bounding boxes touching within
     1e-4 m) with the largest volume is kept. Curved walls and rims that are
     neither a full cone nor a planar facet the region yaw catches stay 2 m
     steps from the 2 m pool; the slab pool lays them as flat facets. Groups
     are formed from each piece's bounds with its tilt.
  Facet slabs (`interior_slabs.pool_slabs`): every face of a solid BSP leaf
  (`leaf_faces`) of at least `SLAB_MIN_AREA_M2` 0.25 m2 that is exposed and
  backs onto the pool becomes a slab laid behind the exact face. Exposed:
  marching from the face's centroid out along its normal (from 0.05 m, in
  0.1 m steps, up to 3 m) through non-solid points of partly solid 1 m cells
  reaches open air: a non-solid point whose 1 m cell is outside the grid or
  one a 1 m cube reaches from outside (`outer_shell(raw, 1)`), so a room
  behind a door narrower than the shell opening counts and a closed cavity
  does not, and a face off the 1 m lattice counts as its neighbouring cell
  does. Backs onto the pool: one of its sample points (the centroid and the
  points 80 % of the way to each vertex), 0.05 m behind the face, lies in a
  pool cell. Faces go largest first; a face whose sample points all lie
  0.02 m inside earlier slabs gives none (the far side of a thin wall). A
  face that fills at least 95 % of its rectangle in the face frame (one axis
  horizontal along the face) gives one box; a triangle or trapezoid with
  edges parallel to a frame axis gives one tapered box (ends at least
  0.1 m wide); any other face is cut at each of its vertex levels along the frame's
  vertical axis into trapezoid slices, each a box (equal spans at both ends)
  or a tapered box with the slice's exact outline. Depth:
  the least solid run behind five points of the outline (0.1 m march, last
  step bisected to 1 mm), at most 3 m, at least 0.05 m. A slab holding the
  centre of a cell of the flags' open space is replaced by the face's
  0.5 m strips (the only use of strips), and a strip still holding one is dropped. Coplanar boxes that
  share a span and touch merge. A box's local z is its most vertical axis
  turned up, so floors, ceilings and vertical walls carry no pitch or roll;
  ramps and roofs are tilted boxes, triangular faces tapered boxes.
- Detached fragments: of an interior's boxes and wedges only the connected
  group (face or edge contact; a wedge takes part as its column) with the
  largest volume is kept; every other group is dropped, so a wedge touching
  the main group stays. This removes the pieces of thin frames the 1 m sampling catches
  only in fragments (the gate frames over T2 Dangerous Crossing's bridge
  ends); a genuinely detached part of an interior is dropped too. The summary
  line counts these boxes and wedges (`fragments dropped F`, summed over
  every placed non-rock interior).
- Rule P, placement: the fitted shapes go through
  `classic_placement.place_fitted` (one structure per piece in piece order: a
  box, a tapered box as a box with `top_inset_mm`, a frustum without angle
  keys, a wedge; each turned and moved like the interior, a tilted slab with
  the interior's rotation times its own yaw, pitch and roll, angles rounded
  to 1e-6 degrees). Tilt (rx, ry) is ignored with a warning. A structure
  centred outside the crop is skipped (each by its own centre).
- Burial drop (`drop_buried`), once per interior file: a structure is kept
  only when the top of its hull lies above the terrain (bilinear) at some
  point of its footprint, sampled on a `BURIAL_STEP_MM` 1 m lattice plus the
  footprint's edges (a tapered box's footprint widened by its overhang, a
  frustum's the square around its larger radius). A piece kept on any copy of
  its file is kept on every copy (`unify_burial`), so copies of one file are
  identical twins.
- Rule F, flags: the flag points of a file are the flags' local points in
  every placed copy whose bounds hold the flag's (x, y); they keep the space
  around the flag open (Rule S). A flag point is sealed when the 1 m cell
  0.5 m above it (`FLAG_REACH_RISE_M`) lies in the interior's grid and is
  solid in its raw cells or in its 3 m outer shell
  (`interior_fit.sealed_flags`); a sealed flag is an error (exit 2). Twin flags (`twin_flags`): when both flags'
  floors are copies of one file and their local points differ by at most
  `TWIN_FLAG_XY_M` 1 m horizontally and `TWIN_FLAG_Z_M` 0.5 m vertically,
  team 2's flag moves to team 1's local point in team 2's copy. Each flag
  then stands on its floor (`flag_floor_mm`): the highest untilted box top
  (top insets applied), frustum top disc or terrain under its (x, y) from
  `FLAG_FLOOR_BELOW_MM` 1.5 m below to `FLAG_FLOOR_ABOVE_MM` 0.5 m above the
  authored z that carries the whole flag stand disc (`FLAG_STAND_RADIUS_MM`
  1.5 m, the engine's stand radius; sampled at the centre and 16 points on
  each of three rings, every sample on a top face at that height, pieces of
  one floor counting together); a block narrower than the disc, such as the
  cargo crates T1 Scarabrae's flags stand on, is never the floor and falls
  to the headroom rule below. Wedges and tilted structures are never floors,
  and a flag with no floor is an error. Headroom (`clear_flag_headroom`): the
  column is the whole stand disc times 3 m above the floor. A structure whose
  footprint reaches into the disc (a disc sample point in its footprint, its
  footprint's centre within 1.5 m, or for a frustum its circle within 1.5 m)
  and whose z range enters the column is cleared: a plain untilted box gets its
  bottom raised to floor + 3 m and is dropped below `MIN_CLEARED_HEIGHT_MM`
  500 mm of height; a wedge, tapered box, frustum or tilted structure is
  dropped. Pieces whose top is at most 1 mm above the floor (the floor itself
  and everything under it) are never touched, so there is no pit and no
  pedestal. Each flag gets an
  absolute `flag_stand` at its floor (`flag_objectives`).
- Rule T, summary: `boxes B` counts the interior boxes (tapered boxes
  included), `wedges W` the interior wedges, `frusta R` the interior
  frustums written, `fitted N` the files using the fitted shapes (every
  placed interior file, since there is no other route).
- Spawn zones: `spawn_boxes` behind each flag stand (after the twin move);
  `rotate_quarter_turns` from the mission's `flag2 - flag1` by the rule above.
- Layer style by the `.dtf` material list (any other is an error):

  | Material list | `fill_color` | `grid_color` | `height_line_color` |
  |---|---|---|---|
  | `lush.dml` | [0.42, 0.46, 0.4, 0.5] | [0.65, 0.78, 0.6, 0.25] | [0.2, 0.24, 0.2, 0.4] |
  | `mars.dml` | [0.55, 0.36, 0.27, 0.5] | [0.78, 0.55, 0.42, 0.25] | [0.3, 0.18, 0.12, 0.4] |

- Sky and sun: `face_size` 512, `yaw_deg` 0, `stars` false. From the
  `Planet`: `elevation_deg` = incidence, `azimuth_deg` = (90 - azimuth) mod
  360 (DarkStar azimuth taken as clockwise from north), white. With a
  `Snowfall`: `diameter_deg` 0, `intensity` 0.6, `ambient` 1.05; without:
  default diameter, `intensity` 1.35, `ambient` 0.8. No `Planet`: no `sun`.
- Drop-point check: every `Marker` under a `DropPointGroup` or a group named
  `DropPoints` (not `ObserverDropPoints`) must sit no more than 0.5 m under
  the terrain (bilinear), else exit 2: a wrong terrain frame buries spawns.

## t2_to_source.py

Converts an original Tribes 2 mission into the source format above with the
same placement rules as `t1_to_source.py`: bases are the real interior shapes
at the mission's positions, and flags stand on their base's floor. Stdlib
only. Interior shapes come from `interior_fit.py`, `interior_solid.py` and
`interior_slopes.py`. Reuses
`parse_mis`, `read_ter`, `crop_grid`, `sample_grid_height_m`, `spawn_boxes`,
`write_png16` and `classify_interior` from `ter_to_source.py` and the rules of
`classic_placement.py`.

### Inputs

Per map: `<Map>.mis`, `<Map>.ter` and every `.dif` the mission places (its
`InteriorInstance` `interiorFile` names), from the t2-mapper tree. Each file
lives in a `.vl2` pack folder (`missions.vl2` for the base game,
`Classic_maps_v1.vl2` for the Classic maps; an interior may come from another
pack):

```sh
B=https://raw.githubusercontent.com/exogen/t2-mapper/main/docs/base/@vl2
mkdir -p maps/classic_import/t2/missions maps/classic_import/t2/terrains maps/classic_import/t2/interiors
curl -fsSL -o maps/classic_import/t2/missions/Katabatic.mis $B/missions.vl2/missions/Katabatic.mis
curl -fsSL -o maps/classic_import/t2/terrains/Katabatic.ter $B/missions.vl2/terrains/Katabatic.ter
# one per placed interior, from the pack that holds it:
curl -fsSL -o maps/classic_import/t2/interiors/sbunk2.dif $B/<pack>.vl2/interiors/sbunk2.dif
```

The base-game missions (`t2_slapdash`, `t2_reversion`, `t2_quagmire`, `t2_firestorm`,
`t2_desiccator`, `t2_death_birds_fly`, `t2_damnation`, `t2_sanctuary`) are staged instead from a
Tribes 2 install's `missions.vl2` (`missions/`, `terrains/`) and `interiors.vl2` (`interiors/`),
flattened into one folder that is passed as `--t2-data`:

```sh
T=$(mktemp -d)
unzip -j -o -q missions.vl2 'missions/*.mis' 'terrains/*.ter' -d "$T"
unzip -j -o -q interiors.vl2 'interiors/*.dif' -d "$T"
```

### CLI

```sh
python3 maps/tools/t2_to_source.py --t2-data maps/classic_import/t2 \
    --mission Katabatic --name t2_katabatic --out maps/t2_katabatic_source \
    --skybox skybox/katabatic_sky.png \
    [--style-from maps/t2_katabatic_source/t2_katabatic.json]
```

`--t2-data` is searched by case-insensitive file name in `missions/`,
`terrains/`, `interiors/`, then at the top. The terrain is `<mission>.ter`.
Prints one line: the grid size, the interiors kept and skipped, the interior
structures and the terrain carves written (`interiors kept K skipped S,
boxes B, wedges W, frusta R, fitted N, carves C, fragments dropped F`, K, S,
B, W, R, N and F as in `t1_to_source.py`, C the regions). Exit 0 on
success, 2 with a message on any input or validation error: a missing `.mis`,
`.ter` or `.dif`, a `.dif` whose detail-0 BSP `interior_solid.dif_bsp` cannot
decode (not container version 44, a preview image, interior version not 0),
a `parse_mis` check (exactly one flag per team 1 and 2, `squareSize` 8 or 9), a
flag more than 0.5 m under the terrain, a flag with no floor, or a flag sealed
inside an interior (Rule F).

### Rules

- Terrain: `read_ter` and `crop_grid` as route A at the mission's own
  `squareSize` (8 or 9 m); `z_zero_mm` 0, `z_step_mm` 31.25, `cell_size_mm`
  = `squareSize` x 1000.
- Terrain origin: the 256-square terrain starts at x = y = -128 x
  `squareSize` m, whatever the `TerrainBlock` position says (the same for
  8 m maps; at 9 m the mission's -1024 would bury one base in a hill).
- Full resolution: `crop_grid` lands every crop sample on a `.ter` vertex,
  so neighbouring heightmap samples are neighbouring `.ter` samples.
- Tiling: a `MissionArea` that reaches past the terrain's edge reads the
  terrain repeated with its 256-square period (`crop_grid` with `wrap`), as
  the engine draws it. Scarabrae_nef starts at x -1215, about 127 m west of
  -1152 with the crop margin; that strip is the terrain's east edge, not
  clamped edge heights.
- Interior shapes: detail 0's BSP of the `.dif`, made into fitted shapes
  once per file exactly as in `t1_to_source.py` (Rule S); a file with a
  tilted copy gets no frustum. Bridges get no special rule.
- Rule P, yaw: a `rotation = "ax ay az deg"` turns the interior by -deg
  about the axis; the box heading is that rotation's image of local +x
  projected on the ground, so `0 0 1 30` is yaw -30 degrees. The pieces
  of an untilted interior are placed as in `t1_to_source.py` with that yaw.
- Rule P, tilt: `t2_angles` splits the rotation into yaw, pitch and roll
  (R = Rz(yaw)·Ry(pitch)·Rx(roll), the engine's structure rule). An
  interior whose pitch or roll exceeds `TILT_MIN_DEG` 0.05 degrees is placed
  whole by `place_fitted` with those angles: every structure centre turned
  by R, each structure's orientation R composed with the piece's own yaw,
  pitch and roll, rounded to 1e-6 degrees (a tilted piece needs a uniform
  scale, which RiverDance's are). RiverDance's bridge pieces are the tilted interiors of the T2
  pack.
- Scale: the per-axis `scale` multiplies every local piece (a frustum's radii by
  the x scale).
- Rocks and spires are skipped. A structure centred outside the crop is
  skipped (each by its own centre). Per interior, its structures keep the
  piece order.
- Terrain holes: every square of the `TerrainBlock`'s `emptySquares`
  (`empty_squares`: x = v & 0xFF, y = (v >> 8) & 0xFF, a run of v >> 16
  squares along +x) is placed at its centre, `terrain origin + (x + 0.5,
  y + 0.5)` squares; of its tile copies at -256, 0 and +256 squares (x outer,
  y inner) the first whose centre lies in some interior box's footprint is
  used, and a square with none is skipped. Only untilted, untapered boxes
  count here and in `hole_carve` (no wedge, tapered box, frustum or tilted
  structure). `hole_carve` then makes it a void
  `z_span` polygon region of the square, from the highest box top under the
  terrain (bilinear, `terrain_height_m`) up to the highest crop height plus
  1 m (the bake's carve sky margin). When a box there reaches through the
  terrain surface, the carve instead goes down to the lowest bottom of such
  boxes (`carve_through`, T2 only; the TA converter makes no region there).
  No region is made when no box top lies under it and no box reaches through,
  or when the open depth to the highest box top under it is under
  `HOLE_MIN_DEPTH_M` 0.5 m. Regions go to the
  manifest's `regions` in square order, the key only when there is one.
- Burial drop as in `t1_to_source.py`, against the bilinear terrain lowered
  inside every carve square to the carve's floor; a tilted structure is kept
  when the highest of its world corners (`structure_world_corners`) lies
  above the terrain somewhere in the axis-aligned rectangle around them.
- Flag points, twin flags, flag floors (against the carved terrain), headroom
  (with the 500 mm minimum height), flag stands, spawn zones and
  `rotate_quarter_turns` as in `t1_to_source.py` (Rule F); a tilted structure
  whose corner rectangle reaches into a flag's stand-disc column is dropped,
  never clipped.
- Rule T, summary: as in `t1_to_source.py`, `wedges W, frusta R, fitted N`
  after `boxes B`.
- Style: `--style-from` copies `layers[0]`'s `fill_color`, `grid_color`,
  `height_line_color`, `fade_color`, `fade_heights_mm` and `skybox.stars` and
  `skybox.sun` from an existing manifest, only the keys it has; it is read
  before anything is written, so it may be the manifest `--out` overwrites.
  Without it: the `lush.dml` colours of the table above, `stars` false, and a
  white sun at `azimuth_deg` 135, `elevation_deg` 45, `intensity` 1.35,
  `ambient` 0.8. `skybox.equirect` is `--skybox`, `face_size` 512, `yaw_deg` 0.

## gen_sky.py

`python3 maps/tools/gen_sky.py [name ...]` writes each classic map's small
procedural equirect sky PNG, keyed by classic stem (256x128, pure stdlib, deterministic, gradient
only: stars are drawn by `render/star_renderer.hpp` unless the manifest's
`skybox.stars` is false). Row 0 is the zenith, no
flip. Raindance / Riverdance (T2, T1, T:A) get a rainy grey, Katabatic T2 a cold
blue-black night, the other T:A and T1 maps a table-driven two-colour gradient
(`SKIES` in the script). `t2_katabatic` and `t2_raindance` write
`katabatic_sky.png` and `raindance_sky.png`, every other stem
`skybox/<stem>_sky.png`. The default variants share their classic source's
sky. It only (re)writes PNGs; each manifest's
`skybox.equirect` already names the file.

`t2_dangerous_crossing`, `dangerous_crossing_t2` and `rolling_hills` keep CC0 Poly Haven photos (2048x1024 JPEG with a `LICENSE.txt` beside them) under `skybox/`.

## map_pack.py

Packs, unpacks and checks the portable bundle: a `<name>.unbmap` is a zip of
exactly one `maps/<name>_source/` directory's files at the archive root (no
directory prefix). Pure stdlib.

```sh
python3 maps/tools/map_pack.py pack   maps/ubdev_testbed_source            [-o testbed.unbmap]
python3 maps/tools/map_pack.py unpack testbed.unbmap                  [-o maps/ubdev_testbed_source] [--force]
python3 maps/tools/map_pack.py check  testbed.unbmap | maps/ubdev_testbed_source
```

- `pack` writes `<name>.unbmap` to the cwd by default; exit 2 unless the source has exactly one root-level `*.json` besides an optional `editor.json`.
- `unpack` writes to `maps/<name>_source` by default, refuses to overwrite an existing directory without `--force` (then files with matching names are replaced, others kept), and rejects entries with an absolute name or a `..` component.
- `check` reports every finding (missing, wrong-depth or wrong-dimension heightmaps, a layer's `kind_mask` key, unsafe path, malformed or duplicated manifest, non-positive `cell_size_mm`): exit 0 with `ok: <name> (<n> layers, <w>x<h>)`, or 1 with one finding per line. It does not re-implement the bake's geometric validation (layer ordering, play bounds); `map_compile` / `bazel build //maps:<name>` is the gate for those.
- A bundle may carry `editor.json` (`{"observer_mm": [x, y] | null, "active_layer": int, "plan_zoom": number}`), which the editor writes to resume a session.

## Browser editor

`maps/tools/editor/index.html` is a static single-page editor with classic
`<script>` files (`png.js`, `zip.js`, `frames.js`, `server.js`, `model.js`, `brushes.js`,
`geometry.js`, `viewsync.js`, `views.js`, `editor.js`), no npm, no build step of its own.
Bazel embeds these files in the configure server through
`//maps/tools:editor_files`. Open it from `file://` (Save downloads a `.unbmap`) or through
`./run_map_editor` (open, save in place, bake).

It edits a bundle's heightmap layers (raise / lower / smooth brushes, resize,
rescale), structures (box, wedge, arc), regions (circle, wall, polygon), spawn
zones, zones, objectives, features (rock, cliff, crystal), `play_bounds`, `mirror` / `flip_x` /
`rotate_quarter_turns`, the skybox and every layer, bounds and structure
colour, in a plan view plus two section views once an observer is placed.
Layout: the page always fits its window (or frame) and never scrolls; only the
property panel scrolls, inside its cell. A toolbar (Open / Save / New / Undo /
Redo / Check / Fit height and the status line) runs across the top, one line
high where the buttons and a short status fit and wrapped below that; a long status is cut with an
ellipsis and its tooltip has the full text. Below an
aspect ratio of 16:10 the plan view is top-left, the x-section right of it, the
y-section below it and the tool palette / property panel bottom-right. From
16:10 up the palette / panel is a 320 px column on the left over both rows, the
plan view and the y-section stand in the middle column, and the x-section takes
both rows on the right. A bigger window shows more map at the same scale. Property fields commit on Enter or blur and the panel only
rebuilds on an explicit change, so keyboard focus survives pointer moves.

- **Synced views.** The section views always show exactly the stretch of map the plan view shows: the x-section (cut at the observer's y) its x range, the y-section (cut at the observer's x) its y range, left to right. Panning or zooming in any of the three moves all three.

  | Input | Plan view | Section view |
  |---|---|---|
  | left | the active tool | select, or drag a handle |
  | Space + left drag | pan | pan, as right drag |
  | right drag | pan | pan along the section's axis; vertical motion pans the height window |
  | middle click | observer to the clicked point | observer's coordinate on the section's axis to the clicked position |
  | wheel | zoom about the cursor | zoom the plan view about the cursor's position along the axis |
  | Shift + wheel | as wheel | zoom the height window about the cursor's height |

  Middle click works with any tool active and is one undo step.
- **Height window.** Both section views show the same height range. It fits the whole terrain plus 20% until the first vertical pan or Shift+wheel in a section view, then stays where it was put; `H` or the `Fit height` button returns to the automatic fit, as does opening or creating a map.
- **Unsaved edits.** The editor asks before unsaved edits are lost: opening another map (dropdown or Open), New, and leaving the page (reload, Back, closing the tab, a link), where the browser words the question. In the panel, quitting says that the edits will be lost, and choosing another player asks. Save, or undoing every edit, ends the asking.
- **Zones and linked spawn zones.** The Zone tool draws a rectangle; the zone panel's `shape` select toggles polygon and circle. A spawn zone's `zone` select links it to a zone; its `team` then reads "0 = zone owner"; a linked spawn zone draws filled in its effective owner's colour with a dotted line to the zone's anchor. The zone panel's `kind` select offers `capture`, `course` and `flag`; an objective's `zone` select links a flag stand to its `flag` zone. Live ownership is map data plus `world/spawn_zone.hpp`'s `effectiveSpawnZoneTeam`.
- **Section views.** Clicking selects the smallest-area object under the pointer; empty click deselects. Dragging a selected object's interior moves it along that axis (structures, features and objectives also in z; a region's z moves via its top / bottom edge). A box / wedge's along-axis edges and a circle's radius are handles that keep the opposite edge fixed. A tilted box or wedge has none.
- **Keyboard nudges** (selection exists, no field focused): arrows move one grid cell in x / y (Up = +y); Shift+arrow resizes in that dimension; Ctrl+Up / Down move in z (a region moves `z_min_mm` and `z_max_mm` together); Ctrl+Shift+Up / Down resize in z; Alt makes the step a tenth of a cell. One undo step per press. A shape with no size on an axis (a wall, a non-rectangular polygon) reports "cannot resize this shape with keys".
- **Drafts.** Polygon tools show placed points, a dashed rubber band and (from 3 points) a dashed closing segment; Enter closes (below 3 points the draft stays), Esc cancels, Ctrl+Z removes the last point before falling back to undo. Rectangle tools show a dashed rectangle; the wall tool a dashed segment.
- **Structure colours.** The map panel edits the three map-level structure colours, each structure's panel its three overrides (colour plus alpha pair) and a "team outline" checkbox, which writes `"outline_color": "team"` and hides the outline colour field while it is ticked.
- **Tilted structures.** A box or wedge panel has `pitch_deg` and `roll_deg` fields. A tilted one (either non-zero) draws in the plan view as the bake's footprint (the yaw-turned rectangle around its corners) and in the section views as the box around its corners. It has no resize handles and no key resize; move and rotate stay, and its sizes are edited in the panel. Out-of-range values show as the bake's error.
- **Features.** The Rock [K] and Crystal [Y] tools place a capsule feature at the click (an upright rock; a cyan crystal leaning toward +x), both ground-relative; the Cliff [C] tool clicks points and Enter places a cliff from 2 points (below that the status reads "cliff needs 2 points" and the draft stays; the draft has no closing segment). The editor draws collision shapes, not the game's feature meshes: a capsule as its plan outline (two end circles joined by tangent lines), a cliff as a band with round ends and corners around a dashed centre line, a blocks-form feature as its blocks, each in its `fill_color` or its look colour; a capsule structure draws the same way and has `radius_mm`, `half_length_mm`, `tilt_deg` and `tilt_toward_deg` instead of `yaw_deg`. The feature panel has `look` (a capsule offers rock and crystal, a cliff shows cliff disabled, a blocks feature offers all three), `seed` (empty is the bake's default, the feature's index, shown as the placeholder "index"), `mirror` and the three colours, then by form: capsule centre, shape fields and `ground_relative`; cliff `half_width_mm`, z bottom and top and each point's x and y; a blocks feature only "<n> blocks; edit them in the manifest" -- it moves as a whole and its blocks are edited in the manifest. Cliff points work like polygon vertices: drag one, double-click a segment to insert one (never between the last and first point), Delete removes the grabbed point down to 2 points. A feature moves by drag, arrows, Ctrl+arrows and section drags; it has no resize handles or key resize.
- **Browser floor.** `CompressionStream` / `DecompressionStream` with `deflate` and `deflate-raw` (Chrome / Edge 113, Firefox 113, Safari 16.4); otherwise a banner and Open / Save are disabled.
- **Limits.** Concave polygon regions can be authored; a concave polygon spawn zone's 3D fill can miss triangles at a reflex corner (ISSUE 26-08-03-00). A skybox's `sun` is kept on save but has no field.

## ./run_map_editor

`./run_map_editor` (repo root) starts the built client with `--map-editor`: the
configure panel, opened in the browser on its map editor page. A map can be
opened, edited, saved into `maps/<name>_source/` and baked there without
handling a `.unbmap` by hand.

```sh
bazel build //src/unbound/app:main    # once, and after every change to the editor's own files
./run_map_editor                      # further arguments go to the client
```

Without a built client it prints that build command and exits 1. The editor's
files are embedded in the client, so a change to them shows only after that build
and a restart of the panel.

- **Open.** The toolbar dropdown lists every map source folder. In the repo these are in `maps/`; in a shipped folder, in the `maps/` folder beside the program.
- **Save** writes the map's files into its source folder, creating it for a new map, and leaves files the editor does not know (none are deleted). It checks file names and the manifest's name, not the map: a bad map is reported by the bake.
- **Bake** bakes what is saved on disk, one map at a time, while the panel keeps answering: in the repo with `bazel build //maps:<name>`, in a shipped folder with the `map_compile` program beside the client, which writes `maps/<name>.map.ubd`. A failed bake shows its last output line on the status line and its last 20 lines in the browser console. A game that is already running keeps the map it loaded; start a new game to play the new one.
- The panel answers this computer only. The endpoints are documented in `src/unbound/serve/map_editor_api.hpp`.
- Opened from disk (`file://`), the page has no dropdown and no Bake button and sends no network requests; Open and Save work on `.unbmap` files. The Open button takes a `.unbmap` in the panel too.

## Checking the editor in a browser

`editor_check/check.py` works the editor with mouse and keyboard in a headless Chromium and checks
the model, the saved files, the status line and the bakes:

```sh
bazel build //src/unbound/app:main //src/unbound/world:map_compile
python3 maps/tools/editor_check/check.py                 # all groups
python3 maps/tools/editor_check/check.py --only editing  # one group, may repeat
```

| Group | Covers | Needs built |
|---|---|---|
| `views` | layout at several window sizes, synced views, wheel, pans, middle click, lost releases, focus | nothing |
| `editing` | every tool but the feature ones and most panel fields (its docstring lists the fields left out), on several maps; save, reopen, bake; the questions of Open, New and a reload | `map_compile` |
| `features` | rocks, crystals, cliffs and block features on `ubdev_rock_garden`; save, reopen, bake | `map_compile` |
| `panel` | the editor in the panel of `./run_map_editor`: its tab, open, save, bake, a failed bake, the questions of the dropdown, quit and player choice, the wizard of a first start | the client |

It prints a line per check, one per group and a last line `editor_check: <n> checks, <m> failed`.
Exit 0: every check passed; 1: a check failed; 2: something it needs is missing, named on stderr;
130: interrupted. Screenshots go to `--out` (default `generated/editor_check`); `--chromium` names
another browser than `/usr/bin/chromium`.

- Chromium only, and it needs Python's `playwright` module. It is not in Bazel or CI; run it by hand after a change to the editor, its endpoints or its tab in the panel.
- Run it outside a command sandbox: Chromium does not start inside one.
- The `panel` group writes `maps/zz_editor_check_source` and removes it again, and checks the editor embedded in the client, so rebuild the client first. Its bakes use the `bazel` on `PATH`.
