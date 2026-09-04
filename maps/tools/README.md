# maps/tools

Build-time map authoring tools. `map_compile`/`map_export` are the C++
targets under `src/unbound/world`; this directory holds the standalone
Python converters that never enter the Bazel game graph.

## ter_to_source.py

Converts a freeware Tribes 2 mission into this engine's map source format: a
16-bit grayscale PNG heightmap layer plus a JSON manifest (flag-stand
objectives, pedestal/base structures, per-team spawn-zone strips, a skybox
reference). Two input routes:

- `--mis`/`--ter`: the mission's own TorqueScript + raw heightfield (Route A/B
  below). Pure stdlib, no network, no third-party packages.
- `--heightmap-png`: a 256x256 RGB PNG heightmap with no accompanying `.mis`
  (the developer's Tribes-heightmap pack, see "The heightmap-only pack"
  below). Needs Pillow (`pip install pillow`), imported lazily so this route
  is the only place the script is not pure stdlib.

```sh
python3 maps/tools/ter_to_source.py --mis maps/classic_import/Katabatic.mis \
    --ter maps/classic_import/Katabatic.ter --name katabatic_t2 \
    --skybox skybox/katabatic_sky.png --out maps/katabatic_t2_source

python3 maps/tools/ter_to_source.py --heightmap-png maps/classic_import/t2/Katabatic.png \
    --name katabatic_t2 --skybox skybox/katabatic_sky.png --out maps/katabatic_t2_source
```

Katabatic (and Raindance below) now point `--skybox` at a small procedural
sky `maps/tools/gen_sky.py` generates, not a fetched Poly Haven photo -- see
"Skybox assets" below for why (a 2026-09-04 playtest finding: neither stock
photo read as a convincing sky dome in-game) and run `gen_sky.py` after this
script to produce the PNG these paths name.

Exits 2 with a message if the mission is missing `MissionArea`/`TerrainBlock`,
`squareSize` is not 8, it does not have exactly two flag stands (one team 1,
one team 2), or the terrain height under a flag disagrees with the flag's own
authored z by more than 2 m (the self-check: it usually means the `.ter`'s
header is a different length than assumed -- see `read_ter`'s docstring; the
`--heightmap-png` route always passes this check since it re-derives its own
flag z from the cropped grid, see "The heightmap-only pack" below).

Run `python3 -m unittest maps/tools/ter_to_source_test.py` (or
`bazel test //maps/tools:ter_to_source_test`) to check it against the
synthetic fixtures in PLAN-classic-maps.md's Test contract.

### Obtaining the three classic maps' source files

**Provenance and licence**: no official redistribution of Tribes 2 game data
is checked into this repository. Sierra released Tribes 2 as freeware in
2004; the community-maintained installer is `tribes2gsi.exe` (~600 MB),
linked from tribesnext.com and mirrored at
`https://depot.tribes2.net/legacy/tribes2gsi.exe`. As of 2026-09-03/04 a
Reddit user in the Tribes community also posted pre-extracted heightmap packs
for Tribes 1, Tribes 2 and Tribes: Ascend on Mega; the developer fetched the
Tribes 2 pack (`Tribes 2 Heightmaps.zip`, extracted to
`maps/classic_import/t2/`) as a shortcut over the 600 MB installer + `.vl2`
extraction -- see "The heightmap-only pack" below for what it actually
contains and how the three classic maps were converted from it. No licence is
claimed over anything fetched by either route -- it is not redistributed
here, only converted to derived PNG/JSON source, per this plan's Scope.

### The heightmap-only pack (the route actually used, 2026-09-04)

`maps/classic_import/t2/*.png` (gitignored, one file per Tribes 2 map, no
`.mis`) are 256x256 8-bit RGB PNGs. Verified against `Katabatic.png`,
`DangerousCrossing.png` and `Raindance.png` 2026-09-03/04: the red channel is
0-20, the green channel the full 0-255 range, and blue equals red on every
pixel of all three files. **2026-09-04 correction**: an earlier reading of
this treated R as the height's high byte the way `read_ter` reads a raw
`.ter`'s little-endian u16 -- height (metres) = `(R * 256 + G) / 32` -- but
that was wrong and is exactly why the three T2 maps rendered as a terraced
staircase (flat treads, ~8 m risers) even after Catmull-Rom upsampling: R
does not wrap the way a genuine high byte would, it rises smoothly with G
(it is a coarse copy, `R ~= round(G * 20 / 255)`), so every R step the old
formula injected a spurious 256-unit (8 m) riser. The true encoding is the
8-bit G channel alone; height (metres) = `G * HEIGHTMAP_PNG_METRES_PER_UNIT`
(see `read_heightmap_png`'s docstring). This pack normalises height per map,
so its absolute metres-per-unit scale is unknown outside the `.mis`/`.ter`
route (not present for this heightmap-only pack) --
`HEIGHTMAP_PNG_METRES_PER_UNIT` is a SEED with no ground truth, chosen only
so the overall height range matches what the earlier (wrong) decode happened
to produce (Katabatic's max around 151-167 m, a plausible Tribes 2 range),
not a measured pack scale; getting the real scale needs the `.mis`/`.ter`
route's own `TerrainBlock`/`.ter` instead. Blue mirroring red is a
pack-format sanity check only (`read_heightmap_png` raises if it does not
hold on some future pack) -- neither red nor blue plays any part in the
height decode. There is no `.mis`, so `--heightmap-png` builds a stand-in
Mission instead of parsing one (`stub_mission_from_heightmap`): the terrain
origin is the T2 convention `(-1024, -1024, 0)` (a real map's own
`TerrainBlock.position` may differ; unverifiable without the `.mis`), the
mission area is the full grid's own vertex-to-vertex extent (`(256 - 1) *
CELL_M` per side, not `256 * CELL_M` -- a 2026-09-04 fix, see
`stub_mission_from_heightmap`'s docstring; the earlier `256 * CELL_M` sizing
put the crop's centre 4 m off the grid's true centre) shrunk by
`CROP_MARGIN_M` on every edge (so `crop_grid`'s own margin restores that same
extent -- `crop_grid`'s own sample-count convention then reads back 255
samples per axis, one fewer than the source 256, since a span of `(256 - 1) *
CELL_M` literally spans 255 cells, not the 256 the earlier, off-centre sizing
coincidentally round-tripped exactly), and the two flags are placed on the
map's south/west and north/east edges --
`HEIGHTMAP_PNG_FLAG_BAND_FRACTION` of the grid in from that edge, on
whichever axis has the larger elevation contrast between its outer bands (a
proxy "base axis" absent real flag data), centred on the cross-axis so the
two are exactly equidistant from the map centre -- the raw grid's own centre
(world `origin + (grid size // 2) * CELL_M`, from the flags' shared
cross-axis index alone), which is 4 m off the manifest's own local origin
(`crop_grid`'s centred-on-`(size - 1) * CELL_M` extent, per the centring fix
above), so in the baked map's local millimetres the two flags sit at
cross-axis 4000 mm, not 0. This is a heuristic, not
reconstructed mission data -- **playtest step 2 (ISSUES/PLAYTEST) is the real
check**: ski the map and confirm the terrain reads like the original and
team 1's flag is on team 1's actual side. Two assumptions this coder could
not verify without a `.mis` or a picture reference, flagged for that
playtest: (a) which edge is actually the "front" base vs. the far one --
`stub_mission_from_heightmap` always puts team 1 at the grid's row-0/col-0
edge, an arbitrary but consistent choice; (b) whether the PNG's row 0 is the
map's south edge (matching `read_ter`'s own row convention, assumed here) or
its north edge -- if a converted map reads mirrored north/south on the
playtest, the fix is a vertical flip in `read_heightmap_png`, not a re-run of
the converter's math.

```sh
python3 maps/tools/ter_to_source.py --heightmap-png maps/classic_import/t2/Katabatic.png \
    --name katabatic_t2 --skybox skybox/katabatic_sky.png --out maps/katabatic_t2_source

python3 maps/tools/ter_to_source.py --heightmap-png maps/classic_import/t2/DangerousCrossing.png \
    --name dangerous_crossing_t2 --skybox skybox/kloofendal_overcast_puresky.jpg \
    --out maps/dangerous_crossing_t2_source

python3 maps/tools/ter_to_source.py --heightmap-png maps/classic_import/t2/Raindance.png \
    --name raindance_t2 --skybox skybox/raindance_sky.png --out maps/raindance_t2_source
```

The **`--mis`/`--ter` routes below remain available** (unexercised by this
coder, no real `.mis` was in hand) for whoever later obtains the real mission
files and wants authored flag positions, spawn zones and interiors instead of
the heuristic above.

**Route A -- the full freeware installer** (self-contained, no third-party
account or link needed):

```sh
mkdir -p /tmp/t2_extract
curl -L -o /tmp/t2_extract/tribes2gsi.exe https://depot.tribes2.net/legacy/tribes2gsi.exe
cd /tmp/t2_extract && 7z x tribes2gsi.exe
for vl2 in $(find /tmp/t2_extract -iname '*.vl2' -path '*base*'); do
    unzip -o "$vl2" -d /tmp/t2_extract/base_unpacked
done
find /tmp/t2_extract/base_unpacked -iname 'Katabatic.mis' -o -iname 'Katabatic.ter' \
    -o -iname 'DangerousCrossing.mis' -o -iname 'DangerousCrossing.ter' \
    -o -iname 'Riverdance.mis' -o -iname 'Riverdance.ter'
```

Copy the six files this finds into `maps/classic_import/` (gitignored), named
`Katabatic.mis`/`.ter`, `DangerousCrossing.mis`/`.ter`,
`Riverdance.mis`/`.ter` (Raindance's Tribes 2 remake is named *Riverdance*;
`--name raindance_t2` at the convert step below).

**Route B -- the Mega-hosted pack** the developer pointed at: this turned out
to be `Tribes 2 Heightmaps.zip`, 256x256 RGB PNGs per map with no `.mis` --
see "The heightmap-only pack" above for the route actually used to convert
the three classic maps from it, and `--heightmap-png`'s own contract. A
`mega`-capable tool (`megatools`, `megadl`, `pip install mega.py`) is still
needed to fetch it fresh; this coder worked from an already-fetched, already-
extracted copy at `maps/classic_import/t2/` (`g.api.mega.co.nz` answers from
this sandbox but the content hosts do not, and no `mega` client is
installed, so a from-scratch Route B fetch was not exercised here).

Once the six `.mis`/`.ter` files (Route A) sit in `maps/classic_import/`:

```sh
python3 maps/tools/ter_to_source.py --mis maps/classic_import/Katabatic.mis \
    --ter maps/classic_import/Katabatic.ter --name katabatic_t2 \
    --skybox skybox/katabatic_sky.png --out maps/katabatic_t2_source

python3 maps/tools/ter_to_source.py --mis maps/classic_import/DangerousCrossing.mis \
    --ter maps/classic_import/DangerousCrossing.ter --name dangerous_crossing_t2 \
    --skybox skybox/kloofendal_overcast_puresky.jpg --out maps/dangerous_crossing_t2_source

python3 maps/tools/ter_to_source.py --mis maps/classic_import/Riverdance.mis \
    --ter maps/classic_import/Riverdance.ter --name raindance_t2 \
    --skybox skybox/raindance_sky.png --out maps/raindance_t2_source
```

Dangerous Crossing's `--out` directory needs its skybox JPG + `LICENSE.txt`
(Poly Haven, CC0) beside it, per the Skybox section below; Katabatic's and
Raindance's need `python3 maps/tools/gen_sky.py` run afterward instead (no
JPG/LICENSE.txt -- see the note above and gen_sky.py's own docstring).
`bazel build //maps:all` bakes the three `.fpsmap`s once either is done.

### Skybox assets (Poly Haven, CC0)

Verified reachable from this sandbox 2026-09-04 (`api.polyhaven.com` and
`dl.polyhaven.org` both answer -- but see the `User-Agent` note below): fetch
a tonemapped equirect JPG, downscale to 2048x1024 so it stays well under
1.5 MB, and drop it beside its `LICENSE.txt` under `maps/<name>_source/skybox/`:

```sh
python3 - <<'PY'
import json, urllib.request, os
from PIL import Image

# Cloudflare (fronting api.polyhaven.com) 403s urllib's default User-Agent
# ("Python-urllib/x.y"); any ordinary browser/curl-like one passes.
HEADERS = {"User-Agent": "curl/8.5.0"}

def fetch_json(url):
    return json.load(urllib.request.urlopen(urllib.request.Request(url, headers=HEADERS)))

def fetch_bytes(url, path):
    req = urllib.request.Request(url, headers=HEADERS)
    with urllib.request.urlopen(req) as resp, open(path, "wb") as f:
        f.write(resp.read())

for asset_id, out_map in [
    ("snowy_park_01", "katabatic_t2"),
    ("kloofendal_overcast_puresky", "dangerous_crossing_t2"),
    ("goegap", "raindance_t2"),
    ("kloppenheim_06_puresky", "rolling_hills"),
]:
    files = fetch_json(f"https://api.polyhaven.com/files/{asset_id}")
    url = files["tonemapped"]["url"]
    raw_path = f"/tmp/{asset_id}_raw.jpg"
    fetch_bytes(url, raw_path)
    im = Image.open(raw_path).convert("RGB").resize((2048, 1024), Image.LANCZOS)
    out_dir = f"maps/{out_map}_source/skybox"
    os.makedirs(out_dir, exist_ok=True)
    im.save(f"{out_dir}/{asset_id}.jpg", "JPEG", quality=90, optimize=True)
    with open(f"{out_dir}/LICENSE.txt", "w") as f:
        f.write(f"{asset_id}, Poly Haven, CC0 1.0, https://polyhaven.com/a/{asset_id}\n")
PY
```

Picks (verified to exist via `api.polyhaven.com/info/<id>` 2026-09-04; swap
for a same-theme id if one goes away): Katabatic -> `snowy_park_01` (snow);
Dangerous Crossing -> `kloofendal_overcast_puresky` (overcast, hilltop/rock);
Raindance -> `goegap` (desert, desolate, sun -- a badlands read); rolling_hills
-> `kloppenheim_06_puresky` (clear-day "pure sky"). These differ from the
plan's own placeholder suggestions (`kiara_1_dawn`,
`kloofendal_48d_partly_cloudy_puresky`) because those ids are not tagged
overcast/desert on Poly Haven today; a same-theme id was substituted per the
plan's own instruction to do so.

**2026-09-04 update**: `snowy_park_01`/`goegap` (Katabatic/Raindance) never
read as convincing sky domes in-game, so a later coder run removed both JPGs
and their `LICENSE.txt` and replaced them with `maps/tools/gen_sky.py`'s
small procedural skies -- see that script's docstring. Dangerous Crossing
and rolling_hills keep their Poly Haven photos as fetched above.

## Status (2026-09-04, second coder run -- PLAN-classic-maps.md remaining path)

The developer relaxed the coder role's `maps/<name>_source/` write guard
2026-09-04, and provided an already-fetched, already-extracted copy of the
Mega heightmap pack at `maps/classic_import/t2/` (gitignored). This run:

- Verified the pack's encoding against `Katabatic.png`, `DangerousCrossing.png`
  and `Raindance.png` (R in 0-20, G the low byte, B == R on every pixel of all
  three) and added the `--heightmap-png` input route (`read_heightmap_png`,
  `choose_base_axis`, `stub_mission_from_heightmap`) -- see "The
  heightmap-only pack" above.
- Converted the three classic maps through it: `maps/katabatic_t2_source/`,
  `maps/dangerous_crossing_t2_source/`, `maps/raindance_t2_source/` (a JSON
  manifest + 16-bit PNG heightmap each).
- Fetched and downscaled the four Poly Haven skybox JPGs (`snowy_park_01`,
  `kloofendal_overcast_puresky`, `goegap`, `kloppenheim_06_puresky`; each with
  its own `LICENSE.txt`) and added `rolling_hills_source/rolling_hills.json`'s
  own `skybox` entry.
- Added the three `maps/BUILD.bazel` genrule/filegroup pairs and
  `world/classic_maps_test.cc` (`TEST_P` over the three fixtures, per the
  plan's Test contract); `bazel build //maps:all` bakes all seven `.fpsmap`s
  hermetically, `bazel test //...` and `scripts/dependency-graph.sh --check`
  are green.
- Fixed a pre-existing half-cell edge overhang in `build_manifest`'s
  `crop_area` (it used `cols * CELL_M` for the crop's width/height, one cell
  more than `map_compile_lib`'s own `width_m = (grid_width - 1) * cell_mm`
  convention -- an (N-1)-cells-per-N-samples heightfield -- so every
  converted map's spawn-zone strips reached slightly past the actual baked
  map edge). Now `(cols - 1) * CELL_M`/`(rows - 1) * CELL_M`, matching
  `crop_grid`'s own internal sample-position formula; affects both input
  routes, not just `--heightmap-png`.

Not done, and not verifiable without the viewer (see the coder's final
report for the exact `scene_viewer` commands and the two orientation
assumptions "The heightmap-only pack" flags above): playtest steps 1-6.

Mega: `g.api.mega.co.nz` answers from this sandbox but the actual file-content
hosts do not, and no `mega`-capable CLI/library is installed, so a from-
scratch Route B fetch was not exercised here (this run worked from the
already-extracted copy the developer provided); Route A (the freeware
installer) was not fetched either -- the heightmap-only pack was sufficient.

## Status (2026-09-04, third coder run -- heightmap-png decode fix)

Defect fix, no plan file: developer screenshots showed the three T2 maps
still terraced (flat treads, ~8 m risers) after `--upsample 2`. Traced to
`read_heightmap_png`'s decode itself, not the upsampling -- see "The
heightmap-only pack" above for the corrected `G * HEIGHTMAP_PNG_METRES_PER_UNIT`
formula and why the earlier `(R * 256 + G) / 32` reading was wrong. Also
fixed while regenerating anyway: `stub_mission_from_heightmap`'s `area_m`
now uses the grid's own `(256 - 1) * CELL_M` vertex-to-vertex extent, not
`256 * CELL_M` (ISSUES "Tribes 2 terrain is faceted" leftover (a), a 4 m
off-centre of the crop -- `crop_grid`'s own margin no longer round-trips
the full 256 samples exactly, reading back 255 per axis instead, since a
span of `(256 - 1) * CELL_M` literally spans 255 cells; the missing far-edge
row/column falls inside `CROP_MARGIN_M` (64 m) either way). The three T2
sources were regenerated from the pack with this fix and `--upsample 2` (same
commands as above); `bazel build //maps:all`, `bazel test //...` and
`scripts/dependency-graph.sh --check` stay green. See the coder's final
report for the new per-map height ranges and `scene_viewer` commands to
confirm the terraces are gone.
