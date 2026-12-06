# PLAN-raindance-green: Irish-shore green terrain on the three default raindance maps

Status: ready
Pair: art-ultra
Backlog source: `docs/backlog/ZZZ-housekeeping.md`: "raindance maps: green not brown!"; the developer in the planning session: "color raindance maps in an irish-shore green rather than the dull tones atm."
Concept sources: none (map look).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The terrain of `raindance_t1`, `raindance_t2` and `raindance_ta` reads as wet, saturated coastal grass: green at every height, darker in the hollows, lighter on the crests. Today t2 and ta are brown and t1 is grey-green.

## Scope

- In: `layers[0]`'s `fill_color`, `grid_color` and `height_line_color` in
  - `maps/raindance_t1_source/raindance_t1.json`,
  - `maps/raindance_t2_source/raindance_t2.json`,
  - `maps/raindance_ta_source/raindance_ta.json`.
- Out:
  - the classic packs' `t1_raindance`, `t2_raindance`, `ta_raindance` (faithful conversions written by `maps/tools/*_to_source.py`; a regeneration would overwrite a hand edit);
  - structures (no raindance manifest sets `structure_fill_color`; they keep `StructureStyle{}`);
  - skyboxes and `skybox.sun`;
  - shaders and every other map.

## Current state

- Each of the three manifests has one layer and no paints or fades (`grep`). Colours today:

  | map | fill_color | grid_color | height_line_color |
  |---|---|---|---|
  | raindance_t1 | 0.42, 0.46, 0.40, 0.50 | 0.65, 0.78, 0.60, 0.25 | 0.20, 0.24, 0.20, 0.40 |
  | raindance_t2, raindance_ta | 0.58, 0.46, 0.30, 0.55 | 0.90, 0.78, 0.50, 0.25 | 0.32, 0.22, 0.12, 0.40 |

- `render/shaders/terrain.frag` `main`: `palette = (s, s, 0.9 s)` with `s = 40/255 + 180/255 · t` (t the normalised height); `base = palette · (1 − a) + fill.rgb · a`; then lit by the map's sun (`k_ambient` 0.65 × `ambient`, plus key light); grid and contour lines are blended over by their alpha. So at mid height today t2 is about (0.55, 0.48, 0.37), brown, and t1 (0.47, 0.49, 0.43), grey.
- A replay names its map by catalogue stem only (`replay/replay_format.hpp` `map_stem`), so old raindance replays play on the new colours.
- `.ubdmap` files are build products (`//maps`, none committed).

## Design

The same three colours on all three maps:

| key | value | as hex (rgb) |
|---|---|---|
| `fill_color` | `[0.26, 0.50, 0.24, 0.7]` | `#42803d` |
| `grid_color` | `[0.72, 0.90, 0.62, 0.25]` | |
| `height_line_color` | `[0.12, 0.28, 0.12, 0.4]` | |

Resulting base colour before light (from the shader rule above): low ground (0.23, 0.40, 0.21), mid (0.34, 0.50, 0.31), crests (0.44, 0.61, 0.40). Green dominates at every height, and the height palette still shows through at 30 %.

These are the starting values. The art pair may move them to meet the acceptance criteria, keeping the same three values on all three maps, the fill alpha in 0.6 to 0.8 and green the largest channel of `fill_color`; the final values go in the commit message.

### Blast radius

3 JSON manifests; Bazel rebuilds 3 map genrules and the targets that take `//maps:all_ubdmaps` as data (both binaries' runfiles); no C++ recompiles. About 15-30 coder turns, most of them shots and critic rounds.

### Derived data

- The three `.ubdmap` files (rebuilt by `bazel build //...`; `./play`'s copies refresh with `cp -f bazel-bin/maps/*.ubdmap maps/`).
- Advent 02's raindance clip (`PLAN-advent-02-raindance-clip.md`) records on `raindance_t1`: if this plan merges first, that capture shows the green. Recommended order: this plan first.
- Advent 02's `gameplay.mp4` quick kill Q2 plays on `raindance_ta` and was rendered brown. Re-rendering it is out of scope (see follow-ups).
- `scene_light_a_maps.sh`'s comment describes raindance_t2 as "flat and slightly duller than before"; that comment stays true of the light and is unchanged.

## Acceptance criteria

1. The three manifests carry identical `fill_color`, `grid_color` and `height_line_color`; `bazel build //maps:all_ubdmaps` succeeds and `tools/run_tests.sh` is green.
2. Shots, at 1280×720, into `generated/sv/raindance-green/`, for each of the three maps:
   ```sh
   bazel build //tools/scene_viewer
   for map in raindance_t1 raindance_t2 raindance_ta; do
     bazel-bin/tools/scene_viewer/scene_viewer --out generated/sv/raindance-green/$map-side --map $map \
         --suit medium --camera side --distance 12000 --size 1280x720 --at 300
     bazel-bin/tools/scene_viewer/scene_viewer --out generated/sv/raindance-green/$map-top --map $map \
         --suit medium --camera top --distance 60000 --size 1280x720 --at 300
   done
   ```
   and the same two shots of each map taken on the base commit into `generated/sv/raindance-green/before/`.
3. The art critic passes the shots:
   - the terrain reads green (grass, not olive, teal or neon) on all three maps, in the hollows and on the crests;
   - slopes and heights stay as distinguishable as in the "before" shots;
   - grid and height lines stay visible and do not dominate;
   - the suit, structures and flag stands stay readable against the ground.
4. The commit message lists the final three values.

## Test contract

No code, so no tests. No test pins map colours (`grep` of the map tool and world tests).

## Playtest steps

P-MAP-121 (raindance green): run `./play`, host `raindance_t1`, then `raindance_t2` and `raindance_ta`, at 1920×1080 with default settings; fly once across each map and look down from a high jet.
- Correct: the ground reads as green coastal grass everywhere; hills keep their light and dark sides; grid and contour lines visible but quiet; players and flags stand out.
- Wrong: brown or grey patches; green so bright it glows or so dark that slopes merge; a colour step where terrain meets a base.

## Sequencing

1. Edit the three manifests; build; take the before and after shots; critic rounds; commit.

## Out of scope / follow-ups

- The classic packs' raindance maps (keep the source game's look).
- Re-rendering advent 02's Q2 quick kill on the green `raindance_ta`, if the developer wants the video consistent.
- A per-map `structure_fill_color` for raindance, if the critic finds grey bases clash with the green.

## Open questions

None.

## Ready checklist (planner)

- [x] No API.
- [x] Current colours and the shader's blend rule read from the manifests and `terrain.frag`; base colours recomputed from the rule at t = 0, 0.5, 1.
- [x] No geometry; no probe needed (look judged by the critic from shots).
- [x] Derived data named (ubdmaps; advent 02 raindance captures).
- [x] P-MAP-121 is free; acceptance names files and the commit message.
- [x] Open questions are empty.
