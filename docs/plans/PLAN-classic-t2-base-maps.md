# PLAN-classic-t2-base-maps: eight Tribes 2 base-game and two more Tribes 1 CTF missions in the classic packs

Status: ready
Pair: low (conversions by fixed commands, list edits, ten sky entries and two table entries in `t1_to_source.py`; no rule changes, no sim, wire or threading change)
Depends on: `PLAN-classic-slab-slices` merged (the T1/T2 route this plan converts with). Not parallel with `PLAN-ta-diagonal-fit` on `maps/tools/README.md` only.
Backlog source: none (developer request in the planning session of 26-12-15: "Plan to also extract the remaining T1, T2-base and TA maps (no community packs, no T2 classic maps), add these maps to the respective classic map packs"; decided in session: ship the maps that pass, a failing map gets an issue and a follow-up; series runway `docs/plans/PLAN-RUNWAY-classic-extract.md`, piece CX-7a)
Concept sources: none (map tooling and content; `guidance/` has no row on classic ports)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The T2 classic pack (`unbound-classic-t2.zip`) gains every Tribes 2 base-game CTF mission that converts cleanly today: Slapdash, Reversion, Quagmire, Firestorm, Desiccator, Death Birds Fly, Damnation and Sanctuary. That takes the pack from 5 to 13 maps. The T1 pack (`unbound-classic-t1.zip`) gains Ice Ridge and Snowblind, from 5 to 7. They need only a terrain colour style for the material list `Ice.dml`, which `t1_to_source.py` lacks. Each new map is a classic stem converted by `t1_to_source.py` or `t2_to_source.py` from the original files, with its spawn zones widened and its own sky. It passes the same checks as the shipped classic maps.

## Scope

- In:
  - Stage the T2 inputs from the local Tribes 2 install: `missions.vl2` (missions and terrains) and `interiors.vl2`.
  - Stage the T1 inputs: the classic GameData copy, plus IceRidge and Snowblind from the same GitHub server copy.
  - `t1_to_source.LAYER_STYLES` gains `"desert.dml"` and `"ice.dml"`. The desert style is added now because the Desert of Death follow-up needs it too.
  - Convert the eight T2 missions to `maps/t2_<stem>_source/` and the two T1 missions to `maps/t1_<stem>_source/`, then widen their spawn zones.
  - Add the stems to `//maps:classic_t2` or `//maps:classic_t1`, `//maps:classic_t12_manifests` and `//maps:widened_spawn_manifests`.
  - Add their skies to `maps/tools/gen_sky.py`.
  - Add the conversion commands and inputs to `maps/tools/README.md`.
  - The tester adds the stems to `classic_maps_test` and `classic_interior_maps_test`.
- Out (follow-ups; the orchestrator files one issue per group at merge, see "Follow-ups"):
  - The 10 T1 and T2 missions that still fail (list below).
  - The TA levels (CX-7b, planned after `probes/classic-all-2`).
  - T2 `Classic_maps_v1.vl2` missions, the bonus archive (all Team Rabbit 2 missions, not CTF), community packs, and non-CTF missions.
  - Hand-refined postfix variants of the new maps.

## Current state

- **T2 CTF missions in `missions.vl2` (17):** `t2_katabatic` and `t2_riverdance` are already in the pack. The other 15 were probed (`probes/classic-all-1`, BASE `824ee19`, about 16 min; sanity: re-converting `t1_scarabrae` and `t2_riverdance` from the same staging gives structures and objectives identical to the checked-in manifests, 1853 and 3994).

  | Stem | Mission | Result | Conversion s | Structures | Regions | `.map.ubd` bytes | gzip bytes |
  |---|---|---|---|---|---|---|---|
  | `t2_slapdash` | Slapdash | pass | 17.5 | 1400 | 0 | 7,343,761 | 593,238 |
  | `t2_reversion` | Reversion | pass | 37.3 | 2668 | 0 | 8,079,833 | 892,315 |
  | `t2_quagmire` | Quagmire | pass | 20.0 | 3309 | 0 | 7,695,847 | 595,227 |
  | `t2_firestorm` | Firestorm | pass | 24.6 | 1041 | 0 | 6,802,975 | 293,390 |
  | `t2_desiccator` | Desiccator | pass | 31.3 | 2188 | 0 | 7,426,073 | 549,078 |
  | `t2_death_birds_fly` | DeathBirdsFly | pass | 35.2 | 3338 | 37 | 8,052,285 | 817,387 |
  | `t2_damnation` | Damnation | pass | 29.1 | 3910 | 17 | 7,714,613 | 453,770 |
  | `t2_sanctuary` | Sanctuary | pass | 33.4 | 3352 | 0 | 7,865,249 | 718,990 |

  - Each passing map has 2 flags. `widen_spawn_zones.py` and `--check` exit 0, the map bakes, and every case of `classic_maps_test` and `classic_interior_maps_test` with the stem passes.
  - Source directories are 0.38-1.26 MB each.
  - The seven failing T2 missions are under "Follow-ups".
- **T1 CTF missions (10):** five are shipped. Of the other five, only Ice Ridge and Snowblind pass once an `ice.dml` style exists (`probes/classic-all-3`, BASE `86c0c60`; the sanity re-conversion of `t1_scarabrae` gives an equal structure list, 1853):

  | Stem | Mission | Conversion s | Structures | Flags | `.map.ubd` bytes | gzip bytes |
  |---|---|---|---|---|---|---|
  | `t1_ice_ridge` | IceRidge | 17 | 204 | 2 | 6,620,097 | 228,133 |
  | `t1_snowblind` | Snowblind | 14 | 176 | 2 | 6,712,245 | 255,185 |

  Both widen, bake and pass `classic_maps_test` (including the T1 pitch check against `t1_raindance`) and `classic_interior_maps_test`. Desert of Death, Blastside and Broadside fail with a sealed flag (Follow-ups).
- **`t1_to_source.py`:** `LAYER_STYLES` (l.41) holds only `"lush.dml"` and `"mars.dml"`. The lookup at l.336 lowercases the mission's material list and raises `ValueError("No layer style for material list ...")` when it is missing.
- **T1 inputs:**
  - `/ai/unbound/probes/classic-t1-3/src` holds the flat GameData copy of the shipped five, including all world, DML and terrain zips.
  - The new missions' `.mis`, `.ted` and `.zip` files are at `https://raw.githubusercontent.com/shaykbake/Tribes-1.41-Server/HEAD/GameData/missions/` (`IceRidge.mis`, `IceRidge.ted`, `IceRidge.zip`, `Snowblind.mis`, `Snowblind.ted`, `Snowblind.zip`).
- **T2 inputs:** in the local install extraction `/ai/unbound/generated/t2/x/vl2/`:
  - `0058.vl2` is `missions.vl2`: 52 `missions/*.mis`, `terrains/*.ter`.
  - `0055.vl2` is `interiors.vl2`: 241 `interiors/*.dif`.
  - `t2_to_source._find_file` matches file names case-insensitively, so `Slapdash.ter` serves mission `Slapdash`.
- **Build:**
  - A `maps/<stem>_source/<stem>.json` without a hand-written genrule gets the genrule `<stem>` from `maps_sources()` (`maps/maps.bzl`, called at `maps/BUILD.bazel` l.654) and joins `//maps:all`.
  - `//maps:classic_t1` (l.719) and `//maps:classic_t2` (l.731) list the packs' `.map.ubd` labels by hand.
  - `//dist:classic_t1_zip` and `//dist:classic_t2_zip` ship exactly those filegroups, and `//dist:classic_layout_test` checks the zip against it with no pinned list.
- **Tests that list classic stems by hand:**
  - `src/unbound/world/classic_maps_test.cc`: the `ClassicMapsTest` list at l.231-238 and the `ClassicFlagReachTest` list at l.318-324. Its `data` list is in `src/unbound/world/BUILD.bazel` l.1041-1066.
  - `maps/tools/classic_interior_maps_test.py`: `BUDGET`, `SLAB_MAPS`, `WITH_HOLES` and `MAY_HAVE_HOLES`. It reads `//maps:classic_t12_manifests`.
- **Skies:** `maps/tools/gen_sky.py` `SKIES` writes `maps/<stem>_source/skybox/<stem>_sky.png`. The converter writes `skybox.equirect` = the `--skybox` argument.

## Design

### 1. Stage the inputs (not committed)

```sh
T=$(mktemp -d)
unzip -j -o -q /ai/unbound/generated/t2/x/vl2/0058.vl2 'missions/*.mis' 'terrains/*.ter' -d "$T"
unzip -j -o -q /ai/unbound/generated/t2/x/vl2/0055.vl2 'interiors/*.dif' -d "$T"
G=$(mktemp -d); cp /ai/unbound/probes/classic-t1-3/src/* "$G"/
for f in IceRidge.mis IceRidge.ted IceRidge.zip Snowblind.mis Snowblind.ted Snowblind.zip; do
  curl -sfL -o "$G/$f" https://raw.githubusercontent.com/shaykbake/Tribes-1.41-Server/HEAD/GameData/missions/$f
done
```

### 1a. T1 layer styles (`t1_to_source.py`)

Add to `LAYER_STYLES`, keys lower-case:

```python
    "desert.dml": {
        "fill_color": [0.6, 0.5, 0.36, 0.5],
        "grid_color": [0.82, 0.72, 0.55, 0.25],
        "height_line_color": [0.32, 0.25, 0.16, 0.4],
    },
    "ice.dml": {
        "fill_color": [0.72, 0.76, 0.8, 0.5],
        "grid_color": [0.88, 0.92, 0.96, 0.25],
        "height_line_color": [0.35, 0.4, 0.48, 0.4],
    },
```

### 2. Convert, widen, sky

T1, for `IceRidge:t1_ice_ridge Snowblind:t1_snowblind`:

```sh
python3 maps/tools/t1_to_source.py --game-data "$G" --mission ${m%%:*} --name ${m#*:} \
    --out maps/${m#*:}_source --skybox skybox/${m#*:}_sky.png
```

T2:

For each `Mission:stem` of `Slapdash:t2_slapdash Reversion:t2_reversion Quagmire:t2_quagmire Firestorm:t2_firestorm Desiccator:t2_desiccator DeathBirdsFly:t2_death_birds_fly Damnation:t2_damnation Sanctuary:t2_sanctuary`:

```sh
python3 maps/tools/t2_to_source.py --t2-data "$T" --mission ${m%%:*} --name ${m#*:} \
    --out maps/${m#*:}_source --skybox skybox/${m#*:}_sky.png
```

Then:
- `python3 maps/tools/widen_spawn_zones.py maps/<stem>_source/<stem>.json` for all ten.
- `python3 maps/tools/gen_sky.py <the ten stems>`.

The probe ran on the tree before `PLAN-classic-slab-slices`. After it, the structure counts fall (that plan's slices) and carves may rise (its through-box rule); both are expected.

A mission that now fails to convert, widen or bake is left out:
- remove its source dir and its entries everywhere;
- name it and its first error line in the commit message;
- the orchestrator files it with the follow-ups.

### 3. Skies (`gen_sky.py` `SKIES`)

The colour follows the mission's sky material (its `Sky` object's `materialList`):

| Stems | Sky material | Entry |
|---|---|---|
| `t2_slapdash`, `t2_quagmire`, `t2_damnation` | `Lush_l4.dml` | `gradient_pixel((90, 130, 190), (190, 205, 225))` |
| `t2_reversion`, `t2_sanctuary` | `lush_dark.dml` | `gradient_pixel((40, 50, 80), (110, 120, 140))` |
| `t2_firestorm` | `sky_lush_starrynight.dml` | `gradient_pixel((10, 12, 30), (50, 60, 90))` |
| `t2_desiccator` | `sky_desert_blue.dml` | `gradient_pixel((70, 110, 180), (215, 200, 170))` |
| `t2_death_birds_fly` | `sky_desert_brown.dml` | `gradient_pixel((120, 90, 60), (215, 180, 140))` |
| `t1_ice_ridge`, `t1_snowblind` | terrain `Ice.dml` | `gradient_pixel((150, 170, 200), (225, 232, 240))` |

### 4. BUILD (`maps/BUILD.bazel`)

- `classic_t2`: add `":<stem>.map.ubd"` for the eight T2 stems, and `classic_t1` the same for the two T1 stems, keeping each list sorted.
  - Do not add a hand-written genrule. `maps_sources()` registers each stem, and a hand-written one with the same name stops the package from loading (seen in `probes/classic-all-3`).
- `classic_t12_manifests`: add `"<stem>_source/<stem>.json"` for the ten stems, each after its game's entries. Update its comment if it counts the manifests.
- `widened_spawn_manifests`: add `"<stem>_source/<stem>.json"` and `"<stem>_source/<stem>_layer0.png"` per stem, sorted as the list is.

### 5. README (`maps/tools/README.md`, "Conversion commands" and "Inputs")

- **Inputs:** T2 base-game missions are staged from a Tribes 2 install's `missions.vl2` (`missions/`, `terrains/`) and `interiors.vl2` (`interiors/`), flattened into one folder (the `unzip -j` lines above).
- **T1 inputs:** the T1 missions also include IceRidge and Snowblind.
- **Commands:** add the T1 and T2 loops of section 2 for the ten stems.

### Public API sketch

No public function changes. `t1_to_source.LAYER_STYLES` is module data: every key is a lower-case material list file name, and each value has `fill_color`, `grid_color` and `height_line_color`, each four floats in [0, 1].

The contract the tester pins is the data:
- every stem of `//maps:classic_t1` and `//maps:classic_t2` bakes;
- it passes `ClassicMapsTest` (T2 cell pitch 8 or 9 m, T1 the pitch of `t1_raindance`, extent over 600 m, more than 2 structures, black outlines);
- it passes `ClassicFlagReachTest` (each of 2 flags on a structure, with headroom, above the terrain);
- it passes every `classic_interior_maps_test` check over `BUDGET` maps.

### Blast radius

- No C++ source change except the test list in `classic_maps_test.cc` (1 dependent: `classic_maps_test`).
- `//maps:classic_t1` and `//maps:classic_t2` have 54 dependents each (`bazel query 'rdeps(//..., //maps:classic_t2)'`). All reach them through `//maps:all` as data: the two binaries, the dist targets, and the map-loading tests and tools. They bake 10 more maps (about 10-30 s each) and recompile nothing.
- `//maps:classic_t12_manifests` has 2 dependents. `gen_sky.py` has 0 targets.
- `t1_to_source.py` has 3 dependents (`//:smoke`, `t1_to_source_test`, `ta_to_source_test`); this plan only adds two dict entries.
- **Files:**
  - coder: 10 generated source dirs (3 files each), `maps/tools/t1_to_source.py`, `maps/BUILD.bazel`, `maps/tools/gen_sky.py`, `maps/tools/README.md`;
  - tester: `classic_maps_test.cc`, `src/unbound/world/BUILD.bazel`, `classic_interior_maps_test.py`.

  That is one module subtree plus one test file. The generated dirs are data, so the plan stays within the size limit (about 30-50 coder turns).

### Derived data

- In scope:
  - the ten new source dirs;
  - the `classic_t2` pack zip, which grows from 5 to 13 maps (about +61 MB baked, about +4.9 MB zipped by the probe's sizes);
  - the `classic_t1` pack zip, which grows from 5 to 7 maps (about +13 MB baked, about +0.5 MB zipped).
- Not touched: existing sources, kernel hash, snapshot version, `//maps:default` and the shipped client/server packages.

## Acceptance criteria

- `t1_to_source.LAYER_STYLES` has the `"desert.dml"` and `"ice.dml"` entries of section 1a.
- `maps/<stem>_source/` exists for each of the ten stems that passes after `PLAN-classic-slab-slices`.
  - Its manifest has 2 flag stands.
  - Its `skybox.equirect` is `skybox/<stem>_sky.png`, and that file exists.
  - A stem left out is named with its first error line in the commit message.
- `//maps:classic_t2` and `//maps:classic_t1` list every new stem of their game, so the zips hold 13 and 7 maps.
- `python3 maps/tools/widen_spawn_zones.py --check` passes on every new manifest. The new manifests are in `//maps:widened_spawn_manifests`.
- `gen_sky.py` `SKIES` has an entry per new stem. `python3 maps/tools/gen_sky.py <stems>` rewrites the checked-in sky PNGs byte for byte.
- The README lists the T2 base-game inputs and the commands.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- **`src/unbound/world/classic_maps_test.cc`:** add each new stem to the `ClassicMapsTest` and `ClassicFlagReachTest` value lists, and `//maps:<stem>` to the test's `data`. No new case.
- **`maps/tools/classic_interior_maps_test.py`:**
  - `BUDGET[<stem>]` = the regenerated structure count × 1.05, rounded down (the file's rule).
  - Each new stem joins `SLAB_MAPS`, because it is converted with the facet slab pool.
  - It joins `WITH_HOLES` when its manifest has a `regions` key, and none of the hole lists otherwise. In the probe that was `t2_death_birds_fly` and `t2_damnation`.
  - Not in `BEFORE_FIT`: there is no count from before the fit.
- **`maps/tools/t1_to_source_test.py`:**
  - Every `LAYER_STYLES` key is lower-case and ends in `.dml`.
  - Every value has the three colour keys, each four floats in [0, 1].
  - `"ice.dml"` and `"desert.dml"` are present.
  - Do not pin the colour values.
  - Update the module docstring's manifest count.
- **`dist:classic_layout_test`:** stays as it is; it derives its sets from the labels.
- **Not tested:** per-map structure counts beyond the budget, sky colours.

## Playtest steps

- P-MAP-131 New T1 and T2 classics (`bazel build //maps:all //src/unbound/app:main && cp -f bazel-bin/maps/*.map.ubd maps/`, `./play --host`, chat `bots 0`, 3D, 1280x720, medium suit, then heavy). Do this for each of `t1_ice_ridge`, `t1_snowblind`, `t2_slapdash`, `t2_reversion`, `t2_quagmire`, `t2_firestorm`, `t2_desiccator`, `t2_death_birds_fly`, `t2_damnation` and `t2_sanctuary` (`/force map <stem>`):
  - Fly once around both bases, then walk from outside to each flag with the heavy suit.
  - Correct: each base reads as its original (towers, bunkers, bridges); each flag is reachable from outside on foot or by jet; the terrain never pokes through a base floor; the sky is plausible for the map.
  - Wrong: a sealed flag, a voxel heap, a base sunk into or floating over the terrain, terrain inside a room.
  - Note the stem and what is wrong.
- Supersedes: none.

## Sequencing

1. **T1 layer styles:** add the two `LAYER_STYLES` entries (section 1a). The tree stays green.
2. **Stage and convert:** stage the inputs, then convert the ten missions (section 2), about 5 minutes. Widen the spawn zones and run `gen_sky.py` for the ten stems.
   - From here `classic_interior_maps_test` does not change: it reads only the listed manifests.
   - The new maps are auto-registered and bake in `//maps:all`.
3. **Pack:** `maps/BUILD.bazel` gets the four filegroup edits. `bazel build //dist:classic_t1_zip //dist:classic_t2_zip` must succeed.
4. **README:** the inputs and the commands.

## Follow-ups

The missions that fail on today's tree (`probes/classic-all-1`, and `probes/classic-all-3` for Desert of Death with the desert style added). Each group becomes one issue, filed by the orchestrator at merge, and later its own plan:

1. **T1 flag sealed inside an interior:**
   - `t1_blastside` and `t1_broadside`: `Team 1 flag (-188.26, -208.41, 191.08) is sealed inside interior acommand-00.dig`.
   - `t1_desert_of_death`: `Team 1 flag (43.12, -394.06, 51.69) is sealed inside interior etruin1-00.dig`.
2. **T2 flag under the terrain:**
   - `t2_tombstone` 10.35 m;
   - `t2_thin_ice` 13.39 m;
   - `t2_recalescence` 45.08 m;
   - `t2_minotaur` 1.46 m.

   These are probably bases set into the terrain whose holes or carves the converter does not make.
3. **T2 flag without a floor within 1.5 m below to 0.5 m above:** `t2_beggars_run` and `t2_archipelago`. The flag probably stands on a non-interior object.
4. **T2 boxes rolled by 180°:** `t2_dust_to_dust` converts, but two boxes come out with `yaw_deg 180, roll_deg 180` (an upside-down interior placement), which `test_local_z_is_vertical_but_for_the_riverdance_bridge` rejects. The converter should write such a box upright (roll 180 about local x equals yaw and z flipped).

## Open questions

None.

## Ready checklist (planner)

- [x] No public function changes; the data contract is stated.
- [x] Every number has a source (`probes/classic-all-1`, BASE `824ee19`, and `probes/classic-all-3`, BASE `86c0c60`; both sanity lines passed).
- [x] Every "Current state" claim is cited from files read for this plan.
- [x] Derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] The playtest ID is free; no issue ID is named before it exists; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and the test contract cover every "In" scope line.
- [x] Open questions empty.
