# maps/tools

Build-time map authoring tools. `map_compile`/`map_export` are the C++
targets under `src/unbound/world`; this directory holds the standalone
Python converters that never enter the Bazel game graph.

## ter_to_source.py

Converts a freeware Tribes 2 mission (`.mis` TorqueScript + `.ter`
heightfield) into this engine's map source format: a 16-bit grayscale PNG
heightmap layer plus a JSON manifest (flag-stand objectives, pedestal/base
structures, per-team spawn-zone strips, a skybox reference). Pure stdlib, no
network, no third-party packages.

```sh
python3 maps/tools/ter_to_source.py --mis maps/classic_import/Katabatic.mis \
    --ter maps/classic_import/Katabatic.ter --name katabatic_t2 \
    --skybox skybox/snowy_park_01.jpg --out maps/katabatic_t2_source
```

Exits 2 with a message if the mission is missing `MissionArea`/`TerrainBlock`,
`squareSize` is not 8, it does not have exactly two flag stands (one team 1,
one team 2), or the terrain height under a flag disagrees with the flag's own
authored z by more than 2 m (the self-check: it usually means the `.ter`'s
header is a different length than assumed -- see `read_ter`'s docstring).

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
for Tribes 1, Tribes 2 and Tribes: Ascend on Mega; the developer named the
Tribes 2 pack as a possible shortcut over the 600 MB installer + `.vl2`
extraction (see the "Status" note below for what that pack actually turned
out to contain, and why this coder could not use it in the sandbox). No
licence is claimed over anything fetched by either route -- it is not
redistributed here, only converted to derived PNG/JSON source, per this
plan's Scope.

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

**Route B -- the Mega-hosted pack** the developer pointed at: fetch the
`.mis`/`.ter` pair the same way as Route A once extracted (a `mega`-capable
tool is needed to pull the file first: `megatools`, `megadl`, or
`pip install mega.py`; none is present in this coding sandbox and its network
egress does not reach `mega.nz`/`mega.co.nz`'s content hosts by policy, only
`g.api.mega.co.nz` answered -- see the Status note). Whichever machine
fetches it, inspect the pack's contents before assuming it matches Route A's
`.mis`/`.ter` pair -- it may instead be pre-rendered PNG/RAW heightmaps at
some resolution, which `ter_to_source.py`'s current input side (raw
`.ter`/`.mis`) does not read; adapt the converter's *input* side if so (its
output side -- the manifest shape -- is the fixed contract).

Once the six files (or whichever subset Route A/B produced) sit in
`maps/classic_import/`:

```sh
python3 maps/tools/ter_to_source.py --mis maps/classic_import/Katabatic.mis \
    --ter maps/classic_import/Katabatic.ter --name katabatic_t2 \
    --skybox skybox/snowy_park_01.jpg --out maps/katabatic_t2_source

python3 maps/tools/ter_to_source.py --mis maps/classic_import/DangerousCrossing.mis \
    --ter maps/classic_import/DangerousCrossing.ter --name dangerous_crossing_t2 \
    --skybox skybox/kloofendal_overcast_puresky.jpg --out maps/dangerous_crossing_t2_source

python3 maps/tools/ter_to_source.py --mis maps/classic_import/Riverdance.mis \
    --ter maps/classic_import/Riverdance.ter --name raindance_t2 \
    --skybox skybox/goegap.jpg --out maps/raindance_t2_source
```

Each `--out` directory also needs its skybox JPG + `LICENSE.txt` (Poly Haven,
CC0) beside it, per the Skybox section below, before `bazel build //maps:all`
can bake the three `.fpsmap`s (the `maps/BUILD.bazel` genrules and
`world/classic_maps_test.cc` fixture are PLAN-classic-maps.md Sequencing step
5, not yet added -- see STATUS below).

### Skybox assets (Poly Haven, CC0)

Verified reachable from this sandbox 2026-09-04 (`api.polyhaven.com` and
`dl.polyhaven.org` both answer): fetch a tonemapped equirect JPG, downscale
to 2048x1024 so it stays well under 1.5 MB, and drop it beside its
`LICENSE.txt` under `maps/<name>_source/skybox/`:

```sh
python3 - <<'PY'
import json, urllib.request
from PIL import Image

for asset_id, out_map in [
    ("snowy_park_01", "katabatic_t2"),
    ("kloofendal_overcast_puresky", "dangerous_crossing_t2"),
    ("goegap", "raindance_t2"),
    ("kloppenheim_06_puresky", "rolling_hills"),
]:
    files = json.load(urllib.request.urlopen(f"https://api.polyhaven.com/files/{asset_id}"))
    url = files["tonemapped"]["url"]
    raw_path = f"/tmp/{asset_id}.jpg"
    urllib.request.urlretrieve(url, raw_path)
    im = Image.open(raw_path).convert("RGB").resize((2048, 1024), Image.LANCZOS)
    out_dir = f"maps/{out_map}_source/skybox"
    import os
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

## Status (2026-09-04, this coder's run)

The coder implementing PLAN-classic-maps.md could not write any file under
`maps/<name>_source/` (an enforced ownership boundary for this role, not a
plan restriction) -- so **no map source was produced or committed**: not the
three `.mis`/`.ter` conversions, not the rolling_hills skybox asset, not the
`maps/BUILD.bazel` genrules/filegroups for the three new maps (those would
reference `<name>_source/` directories that do not exist and would break
`bazel build //...`), not `world/classic_maps_test.cc` (its `data` dependency
on the baked `.fpsmap`s cannot build without the source). Everything that
does not require writing under `maps/<name>_source/` is done: the skybox
engine feature (`world::Skybox`, `map_compile_lib::bakeSkybox`/parsing,
`render::SkyboxRenderer`) and this converter + its test. See the hand-over in
the coder's final report for the exact remaining commands.

Mega: `g.api.mega.co.nz` answers from this sandbox but the actual file-content
hosts do not, and no `mega`-capable CLI/library is installed, so Route B was
not attempted end to end here; Route A (the freeware installer) was not
fetched either, since the resulting `.mis`/`.ter` files could not be placed
anywhere committable regardless.
