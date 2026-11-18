# PLAN-sky-light-maps: every shipped map gets its authored light

Status: ready
Pair: low
Requires: `PLAN-sky-light-keys` and `PLAN-scene-light-authored` merged (the manifest keys and the scene light that reads them).
Backlog source: none (developer request in the planning session of 2026-11-18; piece VF-30 of docs/plans/PLAN-RUNWAY-visual-fidelity.md, decision 25)
Concept sources: none (map content; no guidance row describes lighting)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Each public map is lit the way its sky looks: clear-sky maps keep the strong sun contrast, rain maps are flat and a little dull, hazy maps get a soft sun, the dusk map a low orange sun with faint stars, and the night maps a moon one can see.
After `PLAN-scene-light-authored` only `skatepark` has authored levels; this plan writes the values for the rest, so no map depends on a level built into the renderer.

## Scope

- In:
  - `skybox.sun` values for 16 maps (table below) and `skybox.stars` for one.
  - A flat night-sky image for `drop` and `slice_valley`, so their moon disc is drawn (a disc needs sky faces).
  - Four more shots in `tools/scene_viewer/scenes/scene_light_a_maps.sh`.
- Out (non-goals and follow-ups):
  - Unauthored on purpose, neutral light as before: `rolling_hills` (its sky is a photo with its own sun; matching it is a follow-up), `carve_slope`, `cave_stress`, `pipe_park`, `testbed`, `tutorial` (internal maps and the tutorial stay bright).
  - `skatepark`: its moon is `PLAN-scene-light-authored`'s.
  - A moon disc on `cave` (no sky image; it gets the light only), the star level drawn (`PLAN-star-level`; until it lands `arx_novena_ta`'s stars draw at full brightness), entities (`PLAN-scene-light-entities`).
  - No C++, shader, BUILD or test change. No terrain, structure, zone or spawn value changes in any manifest.

## Current state

Read at `35bc462`; the keys are those of `PLAN-sky-light-keys`, the light rule that of `PLAN-scene-light-authored` (`key = color * intensity`, `ambient` level, direction from azimuth and elevation, a diameter of 0 lights without a disc).

- Sun today: `drydock_ta` (azimuth 160, elevation 35), `katabatic_ta` (-90, 40), `rabbit_hole` (20, 50), each without levels.
- Sky images (`maps/*_source/skybox/`, read as pictures): `drydock_ta`, `katabatic_ta`, `rabbit_hole` clear blue; `raindance_t1`, `raindance_t2`, `raindance_ta`, `riverdance_t2` flat rain grey; `dangerous_crossing_t2` an overcast photo sky; `dangerous_crossing_t1`, `dangerous_crossing_ta` blue-grey haze; `katabatic_t2` dark blue; `arx_novena_ta` a dusk gradient (orange at the horizon, blue above). `katabatic_t2` and `arx_novena_ta` have no `stars` key (stars on); the grey and blue ones have `"stars": false`.
- `drop`, `slice_valley` and `cave` have no `skybox` object: the 3D view clears to (20, 20, 30) / 255 (`render/sky.cpp` `skyClearColor`) and draws stars.
- Manifests written by generators: `rabbit_hole` (`gen_rabbit_hole.py`, `manifest()` line 617; `rabbit_hole_gen_check_test` compares its output with the checked-in files), `drop` (`gen_drop.py`, `manifest` dict at line 259), `slice_valley` (`gen_slice_valley.py`, line 222), `cave` (`gen_cave.py`, line 181); the last three have no check test. The other eleven manifests are edited by hand.
- `gen_skatepark.py` `write_sky` (line 727) writes an 8-bit RGB equirect PNG with `struct` and `zlib` only; `gen_drop.py` and `gen_slice_valley.py` import both already.
- Maps are baked by genrules whose `srcs` glob the whole `<map>_source/` directory (`maps/BUILD.bazel`), so a new PNG needs no BUILD change.
- `manifest.skybox.face_size` must be a power of two in [64, 2048] (`map_compile_lib.cpp` `parseSkybox`).
- `scene_light_a_maps.sh` shoots `rabbit_hole` (top, 60 m), `skatepark` and `rolling_hills_1600x1600` (side, 12 m).

## Design

Module `maps` (data) and one scene script. A face lit by the sun alone reaches `0.65 * ambient + 0.35 * intensity`, a face turned away `0.65 * ambient`; every row below stays at or under 1, the bloom threshold.

### Values

Azimuth and elevation in degrees, in the manifest's authored frame. "keep" means the value in the manifest today.

| Map | Edit in | azimuth | elevation | diameter | color | intensity | ambient | lit / shadow |
|---|---|---|---|---|---|---|---|---|
| `drydock_ta` | json | keep | keep | (default) | (default) | 1.35 | 0.8 | 0.9925 / 0.52 |
| `katabatic_ta` | json | keep | keep | (default) | (default) | 1.35 | 0.8 | 0.9925 / 0.52 |
| `rabbit_hole` | generator | keep | keep | (default) | (default) | 1.35 | 0.8 | 0.9925 / 0.52 |
| `raindance_t1`, `raindance_t2`, `raindance_ta`, `riverdance_t2`, `dangerous_crossing_t2` | json | 51 | 50 | 0 | [1.0, 1.0, 1.0] | 0.6 | 1.05 | 0.8925 / 0.6825 |
| `dangerous_crossing_t1`, `dangerous_crossing_ta` | json | 51 | 50 | 0 | [1.0, 1.0, 1.0] | 1.1 | 0.9 | 0.97 / 0.585 |
| `katabatic_t2` | json | 60 | 35 | 1.06 | [0.80, 0.86, 1.0] | 0.6 | 0.65 | 0.6325 / 0.4225 |
| `arx_novena_ta` | json | 250 | 8 | 0.8 | [1.0, 0.72, 0.45] | 0.9 | 0.7 | 0.77 / 0.455 |
| `drop` | generator | 135 | 45 | 1.06 | [0.80, 0.86, 1.0] | 0.6 | 0.65 | 0.6325 / 0.4225 |
| `slice_valley` | generator | 45 | 45 | 1.06 | [0.80, 0.86, 1.0] | 0.6 | 0.65 | 0.6325 / 0.4225 |
| `cave` | generator | 51 | 50 | 0 | [0.80, 0.86, 1.0] | 0.6 | 0.65 | 0.6325 / 0.4225 |

- `arx_novena_ta` also gets `"stars": 0.4`.
- Sources: the clear-sun and moon levels, the rain and haze levels and the list of night maps are the developer's choices of 2026-11-18. Positions of the new lights, the dusk row and the colours are the planner's. 51 / 50 is the fixed direction of the neutral light (`k_default_light_direction`), so a size-0 sun keeps roughly the old shading side; a map's `rotate_quarter_turns` turns it with the map. 1.06 is twice the default disc.
- Where a `sun` object is new it is added inside the existing `skybox` object after its last key; `stars` values that exist stay.

### Night-sky image for `drop` and `slice_valley`

Each generator gains a `write_sky(path)` (as `gen_skatepark.py`'s, one colour in every row) that writes `<map>_sky.png` beside the manifest: 64 x 32, 8-bit RGB, every pixel (20, 20, 30), the 3D view's clear colour, so the sky looks as it does today. The manifest gains:

```python
"skybox": {"equirect": "<map>_sky.png", "face_size": 64,
           "sun": {"azimuth_deg": ..., "elevation_deg": ..., "diameter_deg": 1.06,
                   "color": [0.80, 0.86, 1.0], "intensity": 0.6, "ambient": 0.65}},
```

Named constants at the top of each generator (`SKY_SIZE`, `SKY_COLOR`, `SKY_FACE_SIZE`, `MOON_*`). No `stars` key: stars stay on.

`cave`'s manifest gains a `skybox` object with only the `sun` of its row (no `equirect`).

### The scene script

The shot list becomes `rabbit_hole:top:60000 skatepark:side:12000 rolling_hills_1600x1600:side:12000 katabatic_t2:side:12000 drop:side:12000 arx_novena_ta:side:12000 raindance_t2:side:12000`; the header gains one line per new map saying what P-REN-112 says for it.

### Blast radius

No header, no target. Files: 11 hand-edited manifests (three to eight lines each), 4 generators with their regenerated manifests, 2 new PNGs, 1 script: 22 files in one data directory plus the script. This is over the dozen-file guide on purpose: every edit is a value from the table, there is no code, and splitting by map would cost more merges than it saves. About 60 coder turns.

### Derived data

- The 16 baked maps rebuild from their genrules.
- `rabbit_hole_gen_check_test` must pass on the regenerated files.
- Scene pictures on these maps change. Replays, kernel hash and snapshot version do not (the sky is not simulation state).
- STATUS.md and PLAYTEST.md: the orchestrator.

## Acceptance criteria

- Each manifest named in the table holds exactly its row's values (keys left at "(default)" are absent); `arx_novena_ta` has `"stars": 0.4`; no other key of any manifest differs from before, apart from the `skybox` objects new on `drop`, `slice_valley` and `cave`.
- `git diff --stat` for this plan lists no file outside `maps/` and `tools/scene_viewer/scenes/scene_light_a_maps.sh`.
- `python3 maps/rabbit_hole_source/gen_rabbit_hole.py --check` passes; running `gen_drop.py`, `gen_slice_valley.py` and `gen_cave.py` leaves `git status` clean.
- `drop_sky.png` and `slice_valley_sky.png` are 64 x 32 and one colour, (20, 20, 30).
- No manifest of `rolling_hills`, `carve_slope`, `cave_stress`, `pipe_park`, `testbed`, `tutorial` or `skatepark` changes.
- `bazel build //...` bakes every map; `tools/run_tests.sh` passes.

## Test contract

No public function changes. The tester adds nothing that pins a map's light values (tuning data).
Allowed, if the tester sees a gap: one case that every shipped public map with a `sun` satisfies `0.65 * ambient + 0.35 * intensity <= 1` (the relation, not the numbers), loaded as other shipped-map tests load maps.
Smoke: `tools/run_tests.sh`'s existing map bakes and `//:smoke`.

## Playtest steps

**P-REN-112 Each map's light fits its sky.**
Settings: 3D view, default graphics config, 1280x720. Load each map in turn and look at open ground, a slope and a structure.
- Correct:
  - `drydock_ta`, `katabatic_ta`, `rabbit_hole`: strong sun, as before this series of plans started changing them back; the bright side faces the disc.
  - `raindance_*`, `riverdance_t2`, `dangerous_crossing_t2`: flat, slightly duller than before, slopes still distinguishable.
  - `dangerous_crossing_t1`, `dangerous_crossing_ta`: soft relief, a little more contrast than the rain maps, no disc.
  - `katabatic_t2`, `drop`, `slice_valley`: a pale moon twice the sun's width with stars around it; ground about 0.56 of its day colour, bluish, lit from the moon's side; the sky of `drop` and `slice_valley` as dark as before.
  - `arx_novena_ta`: a small orange sun just above the horizon, long warm light on faces turned to it, dark blue-grey ground, stars visible.
  - `cave`: as dim as the moon maps, no disc.
  - `rolling_hills`, `tutorial`, `testbed`: unchanged.
- Wrong: a disc on a rain or haze map; no moon on `drop` or `slice_valley`; a visible seam or a lighter box in their sky; the moon below the terrain's horizon from the usual standing points; a sun map without its contrast.
- Over-corrected: a night map where structures cannot be told from terrain at 50 m (raise that map's `ambient`); `arx_novena_ta` so dark between the lit faces that the flag stands disappear (raise `ambient` toward 0.85); rain maps that read as night.

## Sequencing

Each step leaves `tools/run_tests.sh` green; steps 1 to 4 are independent of each other.

1. The three sun maps: `drydock_ta.json`, `katabatic_ta.json`; `gen_rabbit_hole.py` and its regenerated `rabbit_hole.json` (run with `--check` afterwards).
2. The seven grey maps' manifests.
3. `katabatic_t2.json`, `arx_novena_ta.json`.
4. For each of `gen_drop.py`, `gen_slice_valley.py`, `gen_cave.py`: run it untouched first; `git status` must stay clean, else stop and report (generator and checked-in files have drifted). Then the edits of "Night-sky image", regenerate, commit generator, manifest and PNG together.
5. `scene_light_a_maps.sh`.

If a test that compares a shipped manifest with its export fails after any step, stop and report: the export does not carry a key of `PLAN-sky-light-keys`, which is that plan's defect, not a value to change here.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`: no API in this plan.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (each lit / shadow pair from `0.65 * ambient + 0.35 * intensity`).
- [x] Every "Current state" claim is cited from files read for this plan.
- [x] Geometric premises carry a probe result: none run. The moons' positions are not checked against the terrain (see below).
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No dependency edge, no target.
- [x] Blast radius filled in; the size exception is stated.
- [x] Simulation invariants in GUIDELINES.md hold (no simulation data).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established by the planner: the look of any row (nothing rendered); that each moon and the dusk sun stand clear of the terrain from where players stand (`katabatic_t2` turns its sky by three quarter turns, `slice_valley` is a valley); that `gen_drop.py`, `gen_slice_valley.py` and `gen_cave.py` reproduce their checked-in files (step 4 checks first); that a 64-pixel face of one colour draws without a visible difference to the clear colour (the scene target is float, the faces 8-bit); whether a test compares shipped manifests with their export; that the scene viewer loads the stems `katabatic_t2`, `arx_novena_ta` and `raindance_t2`.
