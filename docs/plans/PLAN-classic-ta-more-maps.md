# PLAN-classic-ta-more-maps: five more Tribes: Ascend CTF levels in the TA classic pack

Status: ready
Pair: low (conversions by fixed commands, list edits, five sky entries; no rule changes, no sim, wire or threading change)
Depends on: `PLAN-ta-diagonal-fit` merged (`bfaad82`; the TA fit this plan converts with). The conversion step needs about 10 GB of free memory: do not run it in parallel with another coder's build or a probe.
Backlog source: none (developer request in the planning session of 26-12-15: "Plan to also extract the remaining T1, T2-base and TA maps (no community packs, no T2 classic maps), add these maps to the respective classic map packs"; decided in session: ship the maps that pass, a failing map gets an issue and a follow-up; TA scope is all 14 local CTF levels, BellaOmegaNS dropped if it duplicates BellaOmega; series runway `docs/plans/PLAN-RUNWAY-classic-extract.md`, piece CX-7b)
Concept sources: none (map tooling and content; `guidance/` has no row on classic ports)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The TA classic pack (`unbound-classic-ta.zip`) gains every Tribes: Ascend CTF level of the local install that converts cleanly today: Bella Omega, Permafrost, Stonehenge, Sun Star and Terminus. That takes the pack from 5 to 10 maps. Each is a classic stem converted by `ta_to_source.py` from the level bundle `ta_dump.ts` extracted, with its spawn zones widened and its own sky. It passes the same checks as the shipped TA classics.

## Scope

- In:
  - Convert five levels to `maps/ta_<stem>_source/`, widen their spawn zones, add their skies to `maps/tools/gen_sky.py`.
  - Add the stems to `//maps:classic_ta`, `//maps:classic_ta_manifests` and `//maps:widened_spawn_manifests`.
  - `maps/tools/README.md`: the pack table, the `ta_dump.ts` level list, the conversion loop, a memory note.
  - The tester adds the stems to `classic_maps_test`.
- Out (follow-ups; the orchestrator files one issue per group at merge, see "Follow-ups"):
  - The 8 TA levels that fail (list below).
  - BellaOmegaNS: a duplicate of BellaOmega (identical heights file, equal mesh, instance and entity counts, equal conversion: 3831 structures each in `probes/classic-all-2`). Not shipped, no issue.
  - A structure budget test for TA maps (`classic_interior_maps_test` covers T1/T2 only); hand-refined `_ta` default variants; the Drydock dGPU cost (ISSUE 26-12-15-20).

## Current state

- **TA CTF levels in the local install** (`/ai/unbound/generated/TA/CookedPC/Maps/*/TrCTF-*.fmap`): 19. Five are shipped (`ta_katabatic`, `ta_raindance`, `ta_dangerous_crossing`, `ta_arx_novena`, `ta_drydock`).
- **Extraction:** `probes/classic-all-2` (BASE `86c0c60`) dumped the other 12 with `ta_dump.ts` to `/ai/unbound/probes/classic-all-2/data/` (`TrCTF-<Level>.heights.f32`, `TrCTF-<Level>.ta.json`; Blueshift and CanyonCrusadeRev copied from `probes/ta-extract-5`). Sanity: a re-dump of Blueshift is byte-identical to the earlier one (sha256 `a28a46b8…` heights, `d57292c7…` json). The dump is deterministic and takes 1-8 s per level.
- **Conversion on today's tree:** `probes/classic-all-4` (BASE `b5cad92`, after `PLAN-ta-diagonal-fit`; about 2 h 15 min). Sanity: `PYTHON_CPU_COUNT=4` makes `os.cpu_count()` 4; a re-conversion of `ta_drydock` with 4 workers gives exactly the checked-in 8334 structures, 215 features, 5088 feature blocks.

  | Stem | Level | Conversion s (4 workers) | Lowest free memory MB | Structures | Features | Blocks | Regions | Source bytes | `.map.ubd` bytes | gzip bytes |
  |---|---|---|---|---|---|---|---|---|---|---|
  | `ta_bella_omega` | TrCTF-BellaOmega | 1212 | 1163 (from 7635) | 4025 | 179 | 3259 | 261 | 2,679,792 | 13,453,940 | 3,600,167 |
  | `ta_permafrost` | TrCTF-Permafrost | 208 | 9315 | 2959 | 281 | 4910 | 0 | 2,896,262 | 13,557,920 | 3,810,819 |
  | `ta_stonehenge` | TrCTF-Stonehenge2 | 213 | 10005 | 1245 | 2 | 12 | 0 | 457,754 | 11,874,845 | 1,526,214 |
  | `ta_sun_star` | TrCTF-SunStar | 699 | 5738 | 4687 | 25 | 240 | 86 | 1,414,540 | 12,822,460 | 1,798,759 |
  | `ta_terminus` | TrCTF-Terminus | 550 | 6767 | 6527 | 10 | 110 | 224 | 2,108,879 | 13,280,893 | 3,625,184 |

  Each has 2 flag stands; `widen_spawn_zones.py` and `--check` exit 0; the map bakes; `classic_maps_test` passes (468 tests) with the five stems in both lists, including the TA pitch check against `ta_katabatic`. Total: 9.6 MB of sources, 65.0 MB baked, 14.4 MB gzipped. Conversion takes 48 min in all.
- **Memory:** `mesh_fit` runs tiles in a pool of `min(os.cpu_count(), tiles)` workers (`maps/tools/mesh_fit.py` l.340). Python 3.14 (the system `python3`) caps `os.cpu_count()` with the environment variable `PYTHON_CPU_COUNT`. With the default 16 workers, or 6 workers on a loaded machine (`probes/classic-all-2`), conversions die; with 4, Bella Omega took free memory from 7.6 GB down to 1.2 GB.
- **`ta_to_source.py` CLI:** `--ta-data DIR --level TrCTF-<Level> --name <stem> --out maps/<stem>_source --skybox skybox/<stem>_sky.png [--style-from MANIFEST]` (l.1481-1488). It prints one summary line `ta_to_source: grid …, solids N (fitted F), features G (blocks L), …, carves H`. It exits 2 with `ta_to_source: <message>` on a rejected level. The manifest carries `rotate_quarter_turns` (l.1363).
- **Build:**
  - A `maps/<stem>_source/<stem>.json` without a hand-written genrule gets the genrule `<stem>` from `maps_sources()` (`maps/maps.bzl`) and joins `//maps:all`. A hand-written one with the same name stops the package from loading.
  - `//maps:classic_ta` (`maps/BUILD.bazel` l.783) lists the pack's `.map.ubd` labels by hand; `//dist:classic_ta_zip` ships exactly it; `//dist:classic_layout_test` derives its sets from the labels.
  - `//maps:classic_ta_manifests` (l.422; comment "The five converted Tribes: Ascend manifests") feeds only `//maps/tools:classic_ta_maps_test`, whose checks are Arx Novena's ride alone.
  - `//maps:widened_spawn_manifests` (l.314) lists the json and `_layer0.png` of every classic map.
- **Tests that list classic stems by hand:** `src/unbound/world/classic_maps_test.cc`, the `ClassicMapsTest` list (ends `"t2_damnation", "t2_sanctuary"),`) and the `ClassicFlagReachTest` list (ends `"t2_damnation",` / `"t2_sanctuary"),`); its `data` list in `src/unbound/world/BUILD.bazel` (the block holding `"//maps:t2_slapdash",`).
- **Skies:** `maps/tools/gen_sky.py` `SKIES` maps a stem to a pixel function (l.83 on), "a table-driven two-colour vertical gradient picked for the map's vibe". The TA bundle carries no sky data.
- **README** (`maps/tools/README.md`): the pack table row `:classic_ta` (l.98); the `ta_dump.ts` command with five levels (l.264); the TA conversion loop (l.193-200), which passes `--style-from` the map's own manifest.

## Design

### 1. Inputs (not committed)

```sh
A=/ai/unbound/probes/classic-all-2/data
```

The bundles there are the `ta_dump.ts` output for `TrCTF-BellaOmega TrCTF-Permafrost TrCTF-Stonehenge2 TrCTF-SunStar TrCTF-Terminus` (and the failing levels). Do not re-dump.

### 2. Convert, widen, sky

Run alone on the machine (no parallel build), from the repo root, about 50 minutes. For each `Level:stem` of `BellaOmega:ta_bella_omega Permafrost:ta_permafrost Stonehenge2:ta_stonehenge SunStar:ta_sun_star Terminus:ta_terminus`:

```sh
PYTHON_CPU_COUNT=4 python3 maps/tools/ta_to_source.py --ta-data "$A" --level TrCTF-${m%%:*} \
    --name ${m#*:} --out maps/${m#*:}_source --skybox skybox/${m#*:}_sky.png
```

No `--style-from` on this first conversion: no manifest exists yet.

Then:
- `python3 maps/tools/widen_spawn_zones.py maps/<stem>_source/<stem>.json` for all five;
- `python3 maps/tools/gen_sky.py <the five stems>` after section 3.

The structure, feature and block counts should equal the table in "Current state" (the converter is deterministic, and the Drydock sanity reproduced exactly). Put each stem's summary line in the commit message.

A stem whose conversion dies with rc -9 or `BrokenProcessPool` is retried once with `PYTHON_CPU_COUNT=2`. A stem that still fails to convert, widen or bake is left out:
- remove its source dir and every entry of it;
- name it and its first error line in the commit message;
- the orchestrator files it with the follow-ups.

### 3. Skies (`gen_sky.py` `SKIES`)

The colour follows each level's setting:

| Stem | Setting | Entry |
|---|---|---|
| `ta_bella_omega` | dusty desert canyon | `gradient_pixel((150, 110, 80), (225, 190, 150))` |
| `ta_permafrost` | snow and ice | `gradient_pixel((150, 170, 200), (225, 232, 240))` |
| `ta_stonehenge` | overcast grass plain | `gradient_pixel((110, 120, 135), (170, 178, 190))` |
| `ta_sun_star` | sunlit desert | `gradient_pixel((70, 110, 180), (215, 200, 170))` |
| `ta_terminus` | clear day | `gradient_pixel((90, 130, 190), (190, 205, 225))` |

### 4. BUILD (`maps/BUILD.bazel`)

- `classic_ta`: add `":<stem>.map.ubd"` for the five stems, keeping the list sorted. No hand-written genrule.
- `classic_ta_manifests`: add `"<stem>_source/<stem>.json"` for the five, sorted; its comment says "The ten converted Tribes: Ascend manifests".
- `widened_spawn_manifests`: add `"<stem>_source/<stem>.json"` and `"<stem>_source/<stem>_layer0.png"` per stem, sorted as the list is.

### 5. README (`maps/tools/README.md`)

- Pack table: the `:classic_ta` row lists the ten stems.
- `ta_dump.ts` command (section "ta_to_source.py", "Inputs"): the level list adds `TrCTF-BellaOmega TrCTF-Permafrost TrCTF-Stonehenge2 TrCTF-SunStar TrCTF-Terminus`.
- Conversion loop: add `BellaOmega:ta_bella_omega Permafrost:ta_permafrost Stonehenge2:ta_stonehenge SunStar:ta_sun_star Terminus:ta_terminus`. The loop's `--style-from` now finds each map's committed manifest.
- One sentence under the loop: the TA fit runs a pool of `os.cpu_count()` workers; on a machine with under 16 GB free, prefix the command with `PYTHON_CPU_COUNT=4` (Bella Omega then needs about 6.5 GB).

### Public API sketch

No public function changes. The contract the tester pins is the data. Every stem of `//maps:classic_ta`:
- bakes;
- passes `ClassicMapsTest`: a TA stem has the cell pitch of `ta_katabatic`, extent over 600 m, more than 2 structures, black outlines;
- passes `ClassicFlagReachTest`: each of 2 flags on a structure, with headroom, above the terrain.

### Blast radius

- No C++ source change except the test lists in `classic_maps_test.cc` (1 dependent: `classic_maps_test`).
- `//maps:classic_ta` has 54 dependents (`bazel query 'rdeps(//..., //maps:classic_ta)'`), all through `//maps:all` as data: the two binaries, the dist targets, and the map-loading tests and tools. They bake 5 more maps (about 10-20 s each) and recompile nothing.
- `//maps:classic_ta_manifests` has 1 dependent (`classic_ta_maps_test`, Arx Novena only). `gen_sky.py` has 0 targets.
- **Files:**
  - coder: 5 generated source dirs (3 files each), `maps/BUILD.bazel`, `maps/tools/gen_sky.py`, `maps/tools/README.md`;
  - tester: `classic_maps_test.cc`, `src/unbound/world/BUILD.bazel`.

  That is one module subtree plus one test file, about 20-40 coder turns and one 50-minute conversion.

### Derived data

- In scope:
  - the five new source dirs (9.6 MB in git);
  - the `classic_ta` pack zip, which grows from 5 to 10 maps (+65.0 MB baked, +14.4 MB zipped by the probe's sizes).
- Not touched: existing sources (Drydock and the four other TA stems are not re-converted), kernel hash, snapshot version, `//maps:default` and the shipped client/server packages.

## Acceptance criteria

- `maps/<stem>_source/` exists for each of the five stems that converts.
  - Its manifest has 2 flag stands.
  - Its `skybox.equirect` is `skybox/<stem>_sky.png`, and that file exists.
  - The commit message carries each stem's converter summary line; a stem left out is named with its first error line.
- `//maps:classic_ta` lists every new stem, so the zip holds 10 maps (fewer by any stem left out).
- `python3 maps/tools/widen_spawn_zones.py --check` passes on every new manifest. The new manifests are in `//maps:widened_spawn_manifests` and `//maps:classic_ta_manifests`.
- `gen_sky.py` `SKIES` has the entries of section 3. `python3 maps/tools/gen_sky.py <stems>` rewrites the checked-in sky PNGs byte for byte.
- The README has the edits of section 5.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- **`src/unbound/world/classic_maps_test.cc`:** add each new stem to the `ClassicMapsTest` and `ClassicFlagReachTest` value lists, and `//maps:<stem>` to the test's `data`. No new case.
- **`dist:classic_layout_test`** and **`classic_ta_maps_test`:** stay as they are.
- **Not tested:** per-map structure counts, sky colours.

## Playtest steps

- P-MAP-132 New TA classics (`bazel build //maps:all //src/unbound/app:main && cp -f bazel-bin/maps/*.map.ubd maps/`, `./play --host`, chat `bots 0`, 3D, 1280x720, medium suit, then heavy). Do this for each of `ta_bella_omega`, `ta_permafrost`, `ta_stonehenge`, `ta_sun_star` and `ta_terminus` (`/force map <stem>`):
  - Fly once around both bases, then walk from outside to each flag with the heavy suit.
  - Correct: each base reads as its original (towers, generator rooms, flag stands, bridges); each flag is reachable from outside on foot or by jet; the terrain never pokes through a base floor; rocks are solid; the sky is plausible for the map.
  - Wrong: a sealed flag, a voxel heap, a base sunk into or floating over the terrain, terrain inside a room, a hollow rock.
  - Note the stem and what is wrong.
- Supersedes: none.
- For critic shots: a flag position read from the source manifest must be rotated by its `rotate_quarter_turns` before it is used as a camera target.

## Sequencing

1. **Convert:** with no other build running, convert the five levels (section 2), about 50 minutes, then widen their spawn zones. The new maps are auto-registered and bake in `//maps:all`; the tree stays green.
2. **Skies:** the five `SKIES` entries, then `gen_sky.py` for the five stems.
3. **Pack:** `maps/BUILD.bazel` gets the three filegroup edits. `bazel build //dist:classic_ta_zip` must succeed.
4. **README:** section 5.

## Follow-ups

The levels that fail on today's tree (`probes/classic-all-2`; the memory group re-run in `probes/classic-all-4`). Each group becomes one issue, filed by the orchestrator at merge, and later its own plan:

1. **TA level without creativity walls:** `ta_blueshift`, `ta_hellfire`, `ta_icecoaster`, `ta_perdition` exit 2 with `0 creativity walls, expected exactly 4` (`ta_to_source.py` l.1072): the converter takes its play bounds from the four `CreativityWall` meshes, which these levels lack. The bounds need another source (the terrain extent or a level volume the dump does not carry yet).
2. **TA flag without a floor:** `ta_crossfire` exits 2 with `Team 1 flag (320.00, 14.11, 33.63) has no floor within 1.5 m below to 0.5 m above it`.
3. **TA conversion out of memory:** `ta_canyon_crusade` (SIGKILL after 175 s), `ta_ruins_of_harabec` (`BrokenProcessPool` after 52 min) and `ta_tartarus` (SIGKILL after 203 s) die even with 2 workers; free memory fell from 8.4-8.7 GB to about 1.0 GB each time. The fit's per-tile memory needs a measurement (peak per worker, the tile or group that blows up) before a fix.

## Open questions

None.

## Ready checklist (planner)

- [x] No public function changes; the data contract is stated.
- [x] Every number has a source (`probes/classic-all-4`, BASE `b5cad92`, and `probes/classic-all-2`, BASE `86c0c60`; all sanity lines passed, no prober fix).
- [x] Every "Current state" claim is cited from files read for this plan.
- [x] Derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] The playtest ID is free; no issue ID is named before it exists; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and the test contract cover every "In" scope line.
- [x] Open questions empty.
