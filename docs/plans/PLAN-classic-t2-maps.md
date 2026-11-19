# PLAN-classic-t2-maps: the T2 pack regenerated from the missions with real bases, plus Scarabrae

Status: ready (after PLAN-classic-t2-converter and PLAN-classic-t1-maps have landed)
Pair: normal
Backlog source: docs/backlog/classic-maps-refit.md (T2 generation; part 4b of the draft)
Concept sources: none (no `guidance/` row covers classic maps).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The T2 pack follows the same rule as T1: bases are the real interior boxes where the missions put them, and each flag stands on its base at the mission's height. Playtesters then meet T2 flags where they remember them, on the bunkers and towers, not 1 m above the ground beside them. The pack gains `t2_scarabrae`. The developer chose to regenerate all four existing T2 maps, replacing the hand-built cut towers, decks and ground flags.

## Scope

- In:
  - Regenerate `t2_katabatic`, `t2_dangerous_crossing`, `t2_raindance` and `t2_riverdance`, and add `t2_scarabrae`, with `maps/tools/t2_to_source.py`. The defaults `katabatic_t2`, `dangerous_crossing_t2` and `raindance_t2` follow through `--refine 8`.
  - `:classic_t2` holds five stems.
  - `classic_maps_test`: `t2_scarabrae` added; `DangerousCrossingT2BasesTest` removed; the spawn slack reduced to a 1 mm float tolerance; the flag-reach test extended to T2.
  - `gen_sky.py`, README, issue links.
- Out: a default (postfix) variant of `t2_scarabrae` (the default set stays Dangerous Crossing, Katabatic and Raindance per generation plus `arx_novena_ta`); `t2_rollercoaster`; sloped decks (issue 26-09-06-01 (a)); spawning on floating bases.

## Current state

- After PLAN-classic-packs (landed):
  - `maps/t2_{katabatic,dangerous_crossing,raindance,riverdance}_source/` at 8000 mm cells, no refine.
  - Defaults baked with `--refine 8`.
  - `:classic_t2` with four stems.
  - `# ISSUE 26-09-13-11` on the `t2_dangerous_crossing` genrule.
- PLAN-classic-t1-maps moves `# ISSUE 26-09-06-02` onto the `t2_dangerous_crossing` genrule and adds `T1FlagReachTest` to `classic_maps_test.cc` (the T1 stems and their two defaults).
- Hand-built content these sources carry today (`maps/tools/README.md` "Hand-edited content"), all replaced here:
  - `t2_dangerous_crossing`: two cut towers with a flag tunnel and two 10 m decks; `classic_maps_test.cc` `DangerousCrossingT2BasesTest` (`EachFlagstandIsOneCutTowerWithATunnelAtTheFlag`, `EachFlagstandTowerTapersToNineTenthsAtTheTop`, helpers `CutTower`, `cutTowerAt`, `towerContains`, `towerPoint`).
  - `t2_riverdance`: one flat deck at 119 m.
  - `t2_katabatic`, `t2_raindance`: ground-relative flags 1 m above the ground and hand-sized blocks.
  - Colours and `skybox.sun`/`stars` per map. These are kept through `--style-from`.
- `SpawnZonesSitBehindTheirFlag` carries `k_margin_slack_mm = 2000.0` for `dangerous_crossing_t2` (issue 26-09-06-03 (d)). Measured on today's sources (baked frame, rotation applied): every classic map's worst spawn vertex sits exactly 50 m behind its flag, except `t2_dangerous_crossing` at 1.04 m short. So a 1 mm tolerance passes every map that is not regenerated here.
- Mission facts (probe classic-t2-1, `generated/probe/classic-t2-1/`, BASE `af4bc1a05`):

| stem | mission (pack) | flags (team 1; team 2), mission m | flag to flag | flags above terrain | base box holding each flag |
|---|---|---|---|---|---|
| t2_katabatic | Katabatic (missions.vl2) | (323.4, -173.6, 96.6); (-578.3, 384.6, 90.2) | 1060 m | 13.9 / 10.6 | `sbunk2` 166 x 96 x 47 |
| t2_riverdance | RiverDance (missions.vl2) | (-412.0, -599.7, 201.5); (-300.0, 394.0, 116.2) | 1000 m | 28.8 / 29.0 | `bbase6` 73 x 52 x 66 |
| t2_dangerous_crossing | DangerousCrossing_nef (Classic_maps_v1) | (-213.9, 45.4, 104.7); (285.2, -285.1, 111.3) | 599 m | 22.3 / 21.7 | `dbunk_nefdcbunk` 40 x 32 x 55 |
| t2_raindance | Raindance_nef (Classic_maps_v1) | (-282.8, 224.8, 97.1); (59.5, -554.5, 92.9) | 852 m | 21.0 / 19.5 | `dtowr_classic1` x 0.75: 24 x 24 x 51 |
| t2_scarabrae | Scarabrae_nef (Classic_maps_v1) | (-881.2, 352.9, 242.6); (503.0, -169.6, 233.5) | 1480 m | 205.7 / 231.7 | `dbase_tokrz_scarabrae` 180 x 136 x 134, bottom 99-115 m above the terrain |

  `quarter_turns` from these flags gives Katabatic 3, RiverDance 0, DangerousCrossing_nef 1, Raindance_nef 2 and Scarabrae_nef 1. The first four equal today's `rotate_quarter_turns` (3, absent, 1, 2), so each map's copied `sun.azimuth_deg` keeps its meaning. Every flag-to-flag distance lies in [350, 2100] m.
- Inputs: a flat copy of every file these five missions need is in the main checkout at `/ai/unbound/generated/probe/classic-t2-1/src/`. Interiors are stored as `int_<name>.dif`.

## Design

1. Inputs: in the worktree, copy that folder into `maps/classic_import/t2/` (gitignored): `*.mis` to `missions/`, `*.ter` to `terrains/`, each `int_<name>.dif` as `interiors/<name>.dif`.
2. Convert, one command per map (these are also the README's commands; `--style-from` names the map's own manifest, read before it is overwritten):
   ```
   I=maps/classic_import/t2
   python3 maps/tools/t2_to_source.py --t2-data $I --mission Katabatic --name t2_katabatic \
       --out maps/t2_katabatic_source --skybox skybox/katabatic_sky.png \
       --style-from maps/t2_katabatic_source/t2_katabatic.json
   python3 maps/tools/t2_to_source.py --t2-data $I --mission DangerousCrossing_nef --name t2_dangerous_crossing \
       --out maps/t2_dangerous_crossing_source --skybox skybox/kloofendal_overcast_puresky.jpg \
       --style-from maps/t2_dangerous_crossing_source/t2_dangerous_crossing.json
   python3 maps/tools/t2_to_source.py --t2-data $I --mission Raindance_nef --name t2_raindance \
       --out maps/t2_raindance_source --skybox skybox/raindance_sky.png \
       --style-from maps/t2_raindance_source/t2_raindance.json
   python3 maps/tools/t2_to_source.py --t2-data $I --mission RiverDance --name t2_riverdance \
       --out maps/t2_riverdance_source --skybox skybox/t2_riverdance_sky.png \
       --style-from maps/t2_riverdance_source/t2_riverdance.json
   python3 maps/tools/t2_to_source.py --t2-data $I --mission Scarabrae_nef --name t2_scarabrae \
       --out maps/t2_scarabrae_source --skybox skybox/t2_scarabrae_sky.png
   ```
   Grid sizes become route A's fresh crop (for `t2_raindance` 156 x 164 against today's 155 x 163, measured by probe classic-t1-1); the defaults rebake through `--refine 8`.
3. Sky: `gen_sky.py` `SKIES` gains `t2_scarabrae`: gradient (90, 130, 190) to (190, 205, 225), the same clear-day seed as `t1_scarabrae`. Run `python3 maps/tools/gen_sky.py t2_scarabrae`.
4. `maps/BUILD.bazel`:
   - `t2_scarabrae` genrule and filegroup in the classic pattern; `:classic_t2` lists five stems; `:all` gains it.
   - Delete the `# ISSUE 26-09-06-02` line: this plan settles item (b). The baked orientation is the converter's team-1-south `rotate_quarter_turns`, applied on purpose; the README says so. Item (a) was settled by PLAN-classic-t1-maps, so the orchestrator deletes the issue.
   - Keep `# ISSUE 26-09-13-11`.
5. `classic_maps_test.cc` and its BUILD data:
   - Add `t2_scarabrae` to `ClassicMapsTest`.
   - Delete `DangerousCrossingT2BasesTest`, both tests, and the helpers only they use.
   - `SpawnZonesSitBehindTheirFlag`: replace `k_margin_slack_mm` (2000) with a 1 mm float tolerance and a comment saying it is rounding, not calibration. That closes issue 26-09-06-03 (d); the issue stays open for (a)-(c).
   - Rename `T1FlagReachTest` to `ClassicFlagReachTest`, instantiated over every `t1_` and `t2_` stem and the defaults `raindance_t1`, `dangerous_crossing_t1`, `katabatic_t2`, `dangerous_crossing_t2`, `raindance_t2`, with the same contract.
6. `maps/tools/README.md`:
   - "Conversion commands": the T2 block becomes the five commands above.
   - "Hand-edited content": the T2 paragraphs (decks, cut towers, spawn zones, bases) go. Colours and sun live in the manifests and are carried by `--style-from`.
   - "Behaviour worth knowing": route A no longer converts shipped maps.
   - State that every T2 source reproduces from its command (issue 26-11-19-10 (b) for T2).

### Public API sketch

No production API. The tester pins, in `classic_maps_test.cc`:

```cpp
/// \brief On every t1_ and t2_ stem and the defaults raindance_t1, dangerous_crossing_t1,
///   katabatic_t2, dangerous_crossing_t2 and raindance_t2, each flag stands on a structure and has
///   headroom: some structure contains (x, y, z - 250 mm); no structure contains (x, y, z + h)
///   for h from 100 mm to 2500 mm in 100 mm steps; layer 0's terrain at (x, y), bilinear on the
///   baked grid, lies below z.
class ClassicFlagReachTest : public ::testing::TestWithParam<std::string> {};
```

`SpawnZonesSitBehindTheirFlag`: every vertex of a team's zone lies at least 50 m behind its own flag along y (team 1 south, team 2 north), within a 1 mm tolerance.

### Blast radius

Map sources (4 rewritten, 1 new), `maps/BUILD.bazel`, `maps/tools/gen_sky.py`, `maps/tools/README.md`, `src/unbound/world/classic_maps_test.cc`, `src/unbound/world/BUILD.bazel`. No header changes. About 10 paths, 2 modules, 45-65 coder turns.

### Derived data

- Shipped defaults `katabatic_t2`, `dangerous_crossing_t2` and `raindance_t2` change: new bases, flags on their bases (10-29 m above the ground), possibly a sample more per axis. Their `ClassicPairTest` rows keep holding.
- `tools/scene_viewer/scenes/scene_light_a_maps.sh` shoots `katabatic_t2` and `raindance_t2` (the latter from (-147512, 406480) mm). A base may now stand in the shot. Re-shooting that scene and re-picking the position is the orchestrator's (art-critic) follow-up, not a code change.
- The `:classic_t2` pack grows to five maps.
- No snapshot, kernel or wire change.
- Issues:
  - 26-09-06-02 closes.
  - 26-09-06-03 loses (d).
  - 26-11-19-10 (b) narrows to TA.
  - 26-09-06-01 (a) stays; its description becomes "RiverDance's span is 8 deck steps of up to 2.7 m".

## Acceptance criteria

1. `maps/t2_{katabatic,dangerous_crossing,raindance,riverdance,scarabrae}_source/` are exactly what the five commands write (re-running them leaves `git status` clean). `skybox/t2_scarabrae_sky.png` is what `gen_sky.py` writes.
2. `bazel build //maps:classic_t2` produces five stems; the three T2 defaults still bake with `--refine 8` from their T2 sources.
3. `classic_maps_test` passes:
   - every `ClassicMapsTest` case on all 24 stems;
   - `ClassicPairTest` on its 9 pairs;
   - `ClassicFlagReachTest` on its 15 maps;
   - `SpawnZonesSitBehindTheirFlag` with the 1 mm tolerance.
   `classic_maps_test.cc` contains no `DangerousCrossingT2BasesTest` and no `k_margin_slack_mm`.
4. `maps/BUILD.bazel` carries no `ISSUE 26-09-06-02` line.
5. `tools/run_tests.sh` and the merge-gate scripts pass. `check_docs_refs.py --orphans` names 26-09-06-02 only until the orchestrator deletes it.

## Test contract

- `ClassicMapsTest` gains `t2_scarabrae` (pitch: the T2 pack reference rule).
- `ClassicFlagReachTest`: as sketched. The headroom boundary is 2500 mm; the converter leaves 3000 mm.
- `SpawnZonesSitBehindTheirFlag`: tolerance 1 mm. A zone vertex 2 mm short fails; one exactly at 50 m passes.
- Do not test: structure counts or sizes, flag heights, a map's grid size, deck heights.
- Smoke: the parameterised tests on the baked products.

## Playtest steps

- P-MAP-68 T2 pack with real bases (`bazel build //maps:all //src/unbound/app:main`, `./play --host`, `bots 0`, 3D, 1280x720, medium suit). For each of `t2_katabatic`, `t2_dangerous_crossing`, `t2_raindance`, `t2_riverdance`, `t2_scarabrae`:
  - Fly from your spawn to your flag and on to the enemy flag.
  - Correct:
    - The flag stands on top of its bunker or tower (Katabatic on the long bunker roof, Raindance on the tower).
    - Base outlines and heights read like the T2 originals.
    - Dangerous Crossing's bridge is one level deck you can ski across.
    - RiverDance's bridge climbs in shallow steps you can walk up.
    - Scarabrae's bases tower over the valley.
  - Wrong:
    - a flag inside a block or floating;
    - a bridge deck missing or sunk into a hill;
    - a base rotated against its original (bunker long axis across the base axis);
    - RiverDance steps too tall to walk up;
    - Scarabrae's flags unreachable from the spawn with full energy (record the energy left; sends spawn-on-base to a follow-up).
  - Also on `katabatic_t2` and `raindance_t2` (defaults): the same bases on the smooth terrain.

## Sequencing

1. Inputs copied; regenerate the four existing T2 maps; build and run `classic_maps_test` (`DangerousCrossingT2BasesTest` deleted in the same commit, since the cut towers are gone).
2. `t2_scarabrae`: convert, sky, BUILD genrule, filegroup and pack, `ClassicMapsTest` entry and BUILD data.
3. Slack to 1 mm, `ClassicFlagReachTest`, issue-link removal.
4. README.

Runs after PLAN-classic-t2-converter and PLAN-classic-t1-maps (same `classic_maps_test.cc` and `maps/BUILD.bazel` regions).

## Out of scope / follow-ups

- Spawning on floating bases (Scarabrae, also T1 Rollercoaster/Scarabrae), if the playtests find them unreachable.
- Sloped decks (issue 26-09-06-01 (a)).
- TA refit (scale probe, flags and bases from screenshots, issue 26-09-06-03 (a)-(c), 26-11-19-10 (b) for TA).

## Open questions

None.

## Ready checklist (planner)

- [x] Test contracts written where the tester reads them.
- [x] Numbers sourced (probe classic-t2-1 table; quarter turns recomputed and matched to today's; spawn margins measured on today's sources).
- [x] Current state cited from the landed tree and the two predecessor plans.
- [x] Placement premises carry probe classic-t2-1 (BASE `af4bc1a05`, sanity passed).
- [x] P-MAP-68 free (65 latest, 66 and 67 taken by the download and T1 plans); issue IDs exist.
- [x] No dependency edge change.
- [x] Blast radius: about 10 paths, 2 modules.
- [x] No sim code.
- [x] Criteria and test contract cover every In line.
- [x] Open questions empty.
