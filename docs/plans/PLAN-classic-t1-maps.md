# PLAN-classic-t1-maps: the T1 pack from the original missions (Raindance, Dangerous Crossing, Rollercoaster, Stonehenge, Scarabrae)

Status: ready (after PLAN-classic-t1-converter has landed)
Pair: normal
Backlog source: docs/backlog/classic-maps-refit.md (T1 generation; part 3b of the draft)
Concept sources: none (no `guidance/` row covers classic maps).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The T1 pack has its maps at their real scale and height, with flags and bases where the original missions put them. Playtesters can then compare our movement against Tribes 1 on Raindance, Dangerous Crossing, Rollercoaster, Stonehenge and Scarabrae. Today `t1_raindance` and `t1_dangerous_crossing` carry the T2 Classic-mod port's flags on a T1 heightmap that is a different terrain (probe classic-t1-1: best correlation 0.12 and 0.43). Their flags sit buried in their pedestals (issue 26-11-15-01).

## Scope

- In:
  - Regenerate `t1_raindance` and `t1_dangerous_crossing`, and add `t1_rollercoaster`, `t1_stonehenge` and `t1_scarabrae`, with `maps/tools/t1_to_source.py` from the original T1 files. The defaults `raindance_t1` and `dangerous_crossing_t1` follow automatically: they are those sources baked with `--refine 8`.
  - `:classic_t1` holds the five stems.
  - `classic_maps_test`: the three new stems, the flag-distance floor at 350 m, a T1 flag-reach relation.
  - `gen_sky.py` entries; README conversion commands; issue links.
- Out: spawning on the bases instead of behind the flag (the draft says spawns go behind their own flag); T2/TA maps; any new tool feature (the converter is PLAN-classic-t1-converter); default (postfix) variants of the three new maps (the developer's default set is Dangerous Crossing, Katabatic and Raindance per generation plus `arx_novena_ta`).

## Current state

- PLAN-classic-packs has landed: `maps/t1_raindance_source/`, `maps/t1_dangerous_crossing_source/` (8000 mm cells, no refine); genrules `t1_<x>_fpsmap_gen` and the defaults `raindance_t1_fpsmap_gen`/`dangerous_crossing_t1_fpsmap_gen` (`map_compile --refine 8` on the T1 source) in `maps/BUILD.bazel`; `:classic_t1` filegroup; `# ISSUE 26-09-06-02` on the `t1_raindance` genrule (maps/BUILD.bazel:103).
- PLAN-classic-t1-converter (lands first) gives `python3 maps/tools/t1_to_source.py --game-data DIR --mission NAME --name STEM --out DIR --skybox PATH`. It writes a complete manifest with structures, flags, pedestals, spawn zones, `rotate_quarter_turns`, layer colours and sun, plus the layer PNG.
- `src/unbound/world/classic_maps_test.cc`:
  - The first line is `// ISSUE 26-11-15-01 Decide: T1 flag stands are buried in their pedestals.`
  - `FlagsAreSouthAndNorth` expects 400-2100 m flag to flag (:123).
  - `ClassicMapsTest` is instantiated over 20 stems (:426); the classic pitch rule takes `t1_raindance` as the T1 pack reference (:233).
  - `ClassicPairTest` covers `raindance_t1`/`t1_raindance` and `dangerous_crossing_t1`/`t1_dangerous_crossing` with factor 8.
  - `world/BUILD.bazel` `classic_maps_test` data lists every classic `.fpsmap` label.
- `maps/tools/gen_sky.py` `SKIES` has `t1_raindance` (rain) and `t1_dangerous_crossing` (a gradient).
- Inputs: the Tribes 1.41 files per map (`missions/<Map>.mis`, `.ted`, `.zip`, `human1DML.zip`, `lushDML.zip`; Raindance's mission is `Raindance.MIS`). A flat copy is in the main checkout at `/ai/unbound/generated/probe/classic-t1-3/src/`. The canonical download is in the README section that PLAN-classic-t1-converter writes.
- Probe classic-t1-3 (`generated/probe/classic-t1-3/`, BASE `33fcc73a5`, sanity S1-S3 passed), mission frame:

| Map | flags (team 1; team 2), mission metres | flag to flag | MissionCenter x, y, w, h | terrain range | flag above terrain (t1 / t2) | Snowfall |
|---|---|---|---|---|---|---|
| Raindance | (-221.8, 21.8, 38.7); (-379.2, 640.8, 52.8) | 638.7 m | -700, -100, 850, 900 | 6.64..76.90 | 17.5 / 15.4 | yes |
| DangerousCrossing | (368.8, 87.7, 119.3); (146.2, -228.9, 124.1) | 387.0 m | -100, -425, 600, 700 | 15.73..299.98 | 16.5 / 13.9 | no |
| Rollercoaster | (430.7, 840.6, 77.3); (338.0, 124.7, 76.6) | 721.8 m | 2, -40, 900, 1000 | 2.75..102.82 | 69.4 / 46.5 | no |
| Stonehenge | (209.1, 267.9, 125.0); (551.6, 555.3, 141.9) | 447.2 m | 75, 125, 600, 600 | -5.49..165.00 | 19.6 / 16.8 | yes |
| Scarabrae | (-453.9, -685.0, 181.0); (-377.3, 280.9, 189.3) | 969.0 m | -1069, -917, 1200, 1500 | 13.86..245.97 | 141.4 / 145.4 | no |

  Recomputed from the table: `quarter_turns` gives Raindance 0, DangerousCrossing 2, Rollercoaster 2, Stonehenge 1, Scarabrae 0. In each case team 1 lands south and team 2 north of the crop centre, with |dy| >= |dx| after the turn. Every crop exceeds 600 m per side (smallest: 600 + 2·64 = 728 m). Every flag-to-flag distance x 0.25 exceeds 50 m (`spawn_boxes` precondition; smallest 96.8 m). Rollercoaster's and Scarabrae's bases float (`float1`/`float4`, floating pads, `awarehouse`): their flags stand 46-145 m above the terrain.

## Design

1. Inputs: copy the files of `/ai/unbound/generated/probe/classic-t1-3/src/` into the worktree's `maps/classic_import/t1/` (gitignored; nothing from Tribes is committed).
2. Convert, one command per map (also the README's commands):
   ```
   I=maps/classic_import/t1
   python3 maps/tools/t1_to_source.py --game-data $I --mission Raindance --name t1_raindance \
       --out maps/t1_raindance_source --skybox skybox/t1_raindance_sky.png
   python3 maps/tools/t1_to_source.py --game-data $I --mission DangerousCrossing --name t1_dangerous_crossing \
       --out maps/t1_dangerous_crossing_source --skybox skybox/t1_dangerous_crossing_sky.png
   python3 maps/tools/t1_to_source.py --game-data $I --mission Rollercoaster --name t1_rollercoaster \
       --out maps/t1_rollercoaster_source --skybox skybox/t1_rollercoaster_sky.png
   python3 maps/tools/t1_to_source.py --game-data $I --mission Stonehenge --name t1_stonehenge \
       --out maps/t1_stonehenge_source --skybox skybox/t1_stonehenge_sky.png
   python3 maps/tools/t1_to_source.py --game-data $I --mission Scarabrae --name t1_scarabrae \
       --out maps/t1_scarabrae_source --skybox skybox/t1_scarabrae_sky.png
   ```
   The two regenerated manifests are written from scratch: nothing hand-edited is kept. Their old colours and sun equal the converter's lush seed and rain sun, and `rotate_quarter_turns` is re-derived.
3. Skies: `gen_sky.py` `SKIES` gains `t1_rollercoaster` (gradient (150, 90, 60) to (215, 170, 130), a dusty red sky), `t1_stonehenge` (gradient (110, 120, 135) to (170, 178, 190), overcast like the rain maps) and `t1_scarabrae` (gradient (90, 130, 190) to (190, 205, 225), clear day). Run `python3 maps/tools/gen_sky.py t1_rollercoaster t1_stonehenge t1_scarabrae`. The colours are engineering seeds; the playtest judges them.
4. `maps/BUILD.bazel`:
   - Genrules and filegroups for the three new stems in the existing classic pattern; `:classic_t1` lists all five; `:all` gains the three.
   - Move `# ISSUE 26-09-06-02` from the `t1_raindance` genrule to the `t2_dangerous_crossing` genrule: its item (a) on T1 orientation is settled by this plan, item (b) on `dangerous_crossing_t2` stays open.
   - Update the T1 comment block above the genrules: converted from the original T1 mission and terrain with `t1_to_source.py`.
5. `classic_maps_test`:
   - Add the three stems to `ClassicMapsTest`, with their `_fpsmap` labels in the test's BUILD data.
   - `FlagsAreSouthAndNorth`: floor 350 m, ceiling 2100 m. The comment names T1 Dangerous Crossing (387 m) as the shortest real map, a decision recorded here.
   - Remove the `// ISSUE 26-11-15-01` line: this plan closes the issue, and the orchestrator deletes the file.
   - New `T1FlagReachTest` (contract below).
6. `maps/tools/README.md`: in "Conversion commands" the T1 block becomes the five commands above (route C is no longer used for shipped maps; keep its description). In "Hand-edited content" the T1 maps have none. In "Source data" the T1 files come from the 1.41 repository.

### Public API sketch

No production API. The tester pins these contracts, which live in `classic_maps_test.cc`:

```cpp
/// \brief On every T1 stem (t1_raindance, t1_dangerous_crossing, t1_rollercoaster, t1_stonehenge,
///   t1_scarabrae) and the two T1 defaults (raindance_t1, dangerous_crossing_t1), each flag stands on
///   a structure and has headroom: some structure contains (x, y, z - 250 mm); no structure
///   contains (x, y, z + h) for h from 100 mm to 2500 mm in 100 mm steps; and layer 0's terrain at
///   (x, y), bilinear on the baked grid, lies below z.
class T1FlagReachTest : public ::testing::TestWithParam<std::string> {};
```

`FlagsAreSouthAndNorth`: flag-to-flag distance in [350 m, 2100 m] on every classic stem.

### Blast radius

Map sources (2 rewritten, 3 new folders), `maps/BUILD.bazel`, `maps/tools/gen_sky.py`, `maps/tools/README.md`, `src/unbound/world/classic_maps_test.cc`, `src/unbound/world/BUILD.bazel` (test data). No header changes; the `.fpsmap` rdeps are the classic tests, `structure_mesh_test` (iterates every map), the scene viewer smoke test and the dist download zip `:classic_t1`. About 10 changed paths, 2 modules (maps, world tests), 50-70 coder turns.

### Derived data

- `raindance_t1.fpsmap`, `dangerous_crossing_t1.fpsmap` (default set, shipped) change completely: new terrain (Raindance relief 70.3 m instead of 96 m), new flags, new bases. Their `ClassicPairTest` rows keep holding because the bake derives them.
- The `:classic_t1` pack grows from 2 to 5 maps (and the `unbound-classic-t1.zip` of PLAN-classic-packs-download, if landed).
- No snapshot, kernel or wire change. Scene scripts name no T1 map.
- Issues:
  - 26-11-15-01 closes.
  - 26-09-06-02 loses item (a); the orchestrator edits the file.
  - 26-09-06-03 (a) is about `katabatic_ta` versus the old 400 m floor; it stays for the TA plan, and the floor is now 350 m.

## Acceptance criteria

1. `maps/t1_{raindance,dangerous_crossing,rollercoaster,stonehenge,scarabrae}_source/` each hold `<stem>.json`, `<stem>_layer0.png` and `skybox/<stem>_sky.png`. Re-running the five README commands and `gen_sky.py` over them leaves `git status` clean.
2. `bazel build //maps:classic_t1` produces the five T1 stems; `raindance_t1` and `dangerous_crossing_t1` are still built with `--refine 8` from their T1 sources.
3. `classic_maps_test` passes:
   - every `ClassicMapsTest` case on all 23 stems;
   - `ClassicPairTest` on its 9 pairs;
   - `T1FlagReachTest` on its 7 maps;
   - `FlagsAreSouthAndNorth` with the [350, 2100] m band.
4. No `# ISSUE 26-09-06-02` link remains on a T1 genrule; one sits on `t2_dangerous_crossing`'s. `classic_maps_test.cc` has no `ISSUE 26-11-15-01` line.
5. `tools/run_tests.sh` and the merge-gate scripts pass; `check_docs_refs.py --orphans` lists 26-11-15-01 only if the orchestrator has not yet deleted it.

## Test contract

- `ClassicMapsTest` instantiation gains `t1_rollercoaster`, `t1_stonehenge`, `t1_scarabrae`. Their pitch follows the existing pack-reference rule (equal to `t1_raindance`'s).
- `FlagsAreSouthAndNorth` band: 350 000 mm and 2 100 000 mm. Do not add a case per map; the parameterised test covers them.
- `T1FlagReachTest` as sketched. Boundary: headroom checked up to 2500 mm. The converter keeps 3000 mm, so a box clipped to exactly F.z + 3000 passes. A box 1 mm into the 2500 mm column fails.
- Do not test: terrain heights or ranges of a particular map, structure counts, interior names, sky colours, sun angles.
- Smoke: the parameterised tests on the baked `.fpsmap` products (manifest from the converter, `map_compile`, `loadMap`).

## Playtest steps

- P-MAP-67 T1 pack from the originals (`bazel build //maps:all //src/unbound/app:main`, `./play --host`, `bots 0`, 3D, 1280x720, medium suit). For each of `t1_raindance`, `t1_dangerous_crossing`, `t1_rollercoaster`, `t1_stonehenge`, `t1_scarabrae` (`/force map <stem>`):
  - From the team-1 flag look toward the enemy flag. Distances and hill heights read like Tribes 1: Raindance gentle rolling hills around a tower base; Dangerous Crossing a deep valley crossed by the long flat bridge; Rollercoaster floating bases over red rolling ground; Stonehenge large tank-shaped bases on rising ground; Scarabrae platforms high above a valley.
  - Each flag stands on its base (Raindance on the tower top), not buried and not hovering.
  - The sun's shadow side matches T1 screenshots.
  - From the spawn area, reach your own flag on Rollercoaster and Scarabrae by jetting (bases 46-145 m above the ground).
  - Wrong: a base at the wrong spot or sunk into a hill; a flag inside a block; the map mirrored against the original (bridge or base on the wrong side). Also wrong: a floating base you cannot reach from the spawn with full energy (record the energy left); that sends spawning on the base to a follow-up. Over-corrected: none.

## Sequencing

1. Inputs copied (step 1 of Design); convert `t1_raindance` and `t1_dangerous_crossing`; build and run `classic_maps_test` (the two existing stems, defaults and pairs).
2. Convert the three new maps, add the sky entries and run `gen_sky.py`; add BUILD genrules, filegroups and `:classic_t1`; add the stems to `classic_maps_test` and its BUILD data.
3. Floor 350 m, `T1FlagReachTest`, issue-link moves.
4. README.

Each step builds green. It conflicts with any plan editing `maps/BUILD.bazel` or `classic_maps_test.cc` (the T2/TA refits, PLAN-classic-packs-download's BUILD is in `dist/`, so no conflict there).

## Out of scope / follow-ups

- Spawning on floating bases (Rollercoaster, Scarabrae), only if P-MAP-67 finds them unreachable.
- T2 refit (`t2_scarabrae` from `Scarabrae_nef`, issue 26-09-06-02 (b), 26-09-06-03 (d)) and TA refit: their own plans.
- More T1 maps (Broadside, Snowblind, Valhalla, ...): one converter command each, once wanted.

## Open questions

None.

## Ready checklist (planner)

- [x] The test contracts are written where the tester reads them.
- [x] Numbers sourced: probe classic-t1-3 table, converter rules, the developer's 350 m floor; quarter turns, crop sizes and spawn preconditions recomputed per map.
- [x] Current-state claims cited from the landed tree (`maps/BUILD.bazel`, `classic_maps_test.cc`, `gen_sky.py`).
- [x] Frame and placement premises carry probe classic-t1-3 (BASE `33fcc73a5`, sanity passed).
- [x] P-MAP-67 free (P-MAP-65 is the latest in PLAYTEST.md, and P-MAP-66 is taken by PLAN-classic-packs-download); issue IDs exist.
- [x] No dependency edge change.
- [x] Blast radius: about 10 paths, 2 modules.
- [x] No sim code.
- [x] Criteria and test contract cover every In line.
- [x] Open questions empty.
