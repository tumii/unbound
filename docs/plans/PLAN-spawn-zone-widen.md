# PLAN-spawn-zone-widen: team spawn zones behind the flags at least 2/3 of the map wide and 2/3 deep

Status: ready
Pair: low
Backlog source: developer request in the planning session (no backlog file): "all default spawn zones behind the flags are to be at least two thirds of the map's width wide: max(current_width, map_width*2/3) and cover at least two thirds of the distance to the oob wall behind the base: max(current_depth, distance_spawn_zone_front_to_rear_oob_grid*2/3)"
Concept sources: none (map data rule from the developer).
Owner of the plan: planner + developer.

## Goal

Two-team maps spawn a team in a narrow box 50 m behind its flag, so every respawn comes out of the same small area and is easy to camp.
Widening each team's zone to 2/3 of the play area across and 2/3 of the room behind it spreads respawns over the back field while keeping the front edge (the distance to the flag) as it is.

## Scope

- In: a pure, reusable tool `maps/tools/widen_spawn_zones.py` that applies the rule to a manifest's team-1/2 spawn zones. Run it over the 23 in-scope manifests and commit their rewritten `spawn_zones`. Add a `//maps:widened_spawn_manifests` filegroup the tester's check test reads. Document the tool in `maps/tools/README.md`.
- In-scope maps (developer decision: the default set plus every classic port): every map source with a team-1 and a team-2 flag stand except `tutorial` and `slice_valley`, which are 24 sources:
  - eight own sources: `arx_novena_ta`, `dangerous_crossing_t1`, `dangerous_crossing_t2`, `dangerous_crossing_ta`, `katabatic_ta`, `raindance_t1`, `raindance_t2`, `raindance_ta`;
  - fifteen ports: `t1_dangerous_crossing`, `t1_raindance`, `t1_rollercoaster`, `t1_scarabrae`, `t1_stonehenge`, `t2_dangerous_crossing`, `t2_katabatic`, `t2_raindance`, `t2_riverdance`, `t2_scarabrae`, `ta_arx_novena`, `ta_dangerous_crossing`, `ta_drydock`, `ta_katabatic`, `ta_raindance`;
  - `skatepark`, which already satisfies the rule and stays byte-identical.
  - `katabatic_t2` has no source of its own (it bakes `t2_katabatic_source` with `--refine 8`), so it inherits the port's zones.
- Out:
  - `drop` and `rabbit_hole`: their only flag is a team-0 stand in the middle, so no zone is "behind a flag".
  - `tutorial`: internal course zones.
  - `slice_valley`: five slice-linked zones per team.
  - Dev maps: no flags.
  - Changing the converters' `spawn_boxes` (`maps/tools/ter_to_source.py`): they keep emitting the narrow box, and the README tells whoever reconverts to rerun this tool (follow-up below).
  - Spawn selection code, zone rendering, and the map editor.

## Current state

- Spawn zones are authored in each manifest's `"spawn_zones"`: `{"shape": "polygon", "points_mm": [[x,y]...], "team": t}`. They are baked into `SpawnZone` (`src/unbound/world/spawn_zone.hpp`). The bake requires only each zone's anchor (`planShapeAnchorMm`, a polygon's vertex average) to lie inside the play bounds (`map_compile_lib.hpp` bakeMap doc: "bake: spawn_zone N has its anchor outside the play bounds").
- The classic zones come from `spawn_boxes` in `maps/tools/ter_to_source.py:756`. That is an axis-aligned rectangle per team: axis = x when |dx| ≥ |dy| of the flag-to-flag vector, else y. The front edge sits `SPAWN_BOX_MIN_BEHIND_M` = 50 m behind the own flag, the rear edge `0.25 L` behind it, and the zone is `±0.25 L` across, clipped to the map extent. `--rezone` (`rezone_manifest`) rewrites a manifest's zones with it and writes JSON with indent 2 and a trailing newline.
- Play area = `play_bounds` (rectangle `{"x_mm": [lo, hi], "y_mm": [lo, hi]}`, optional `"shape": "rectangle"`) when present, else the map extent `(cols-1)*cell_size_mm` by `(rows-1)*cell_size_mm` centred on the origin. `cols` and `rows` come from layer 0's PNG IHDR, the same rule as `rezone_manifest` and `effectivePlayBounds`.
- `skatepark` zones come from `maps/skatepark_source/gen_skatepark.py` `spawn_zone()`: two rounded 40-point corner polygons per team.
- Tests that read these zones: `src/unbound/world/classic_maps_test.cc` (`HasTwoSpawnZonesInsideTheMapAndOverTerrain`: zone vertices inside the map extent; a test using `vertexSitsBehindFlag`: every zone vertex behind its own flag along y; `ClassicPairTest`: a default and its classic have equal zones, point by point). `src/unbound/render/spawn_zone_mesh_test.cc` checks fill meshes on the spawn surface.

### Probe result (spawn-widen-1, `generated/probe/spawn-widen-1/`, BASE 9fd3a5f)

Read-only pass over every manifest; sanity passed (skatepark: cross 536.0 m, width 536.0, depth 132.8 = front-to-rear 132.8, as `gen_skatepark.py`'s constants give).
- Every in-scope team except skatepark has exactly one zone, a 4-point axis-aligned rectangle with no `zone`/`z_span_mm` keys, and its front edge exactly 50.0 m behind its flag. None has circle play bounds.
- The 8 own sources show the same numbers as their ports (e.g. `raindance_ta` = `ta_raindance`), so the rule keeps `ClassicPairTest` equal.
- Per map, metres, team 1 / team 2 where they differ (cross = play extent across the base axis; dist = front edge to the rear OOB edge):

| map (= port) | axis | cross | width → new | depth → new (dist) |
|---|---|---|---|---|
| arx_novena_ta | y | 1310.7 | 354.0 → 873.8 | 127.0 → 305.4 / 305.5 (458.1 / 458.2) |
| dangerous_crossing_t1 | y | 736.0 | 193.4 → 490.7 | 46.7 → 137.6 / 144.8 (206.3 / 217.2) |
| dangerous_crossing_t2 | x | 1128.0 | 299.3 → 752.0 | 99.7 → 117.4 / 160.6 (176.1 / 240.8) |
| dangerous_crossing_ta | x | 1779.5 | 348.2 → 1186.3 | 124.1 → 327.7 (491.6) |
| katabatic_ta | y | 1474.6 | 449.4 → 983.0 | 174.7 → 276.1 / 359.2 (414.1 / 538.8) |
| raindance_t1 | y | 984.0 | 319.7 → 656.0 | 109.9 → 109.9 / 114.9 (139.8 / 172.4) |
| raindance_t2 | y | 1240.0 | 425.6 → 826.7 | 162.8 → 168.8 / 162.8 (253.2 / 171.5) |
| raindance_ta | y | 2089.0 | 552.8 → 1392.6 | 226.4 → 322.1 (483.1) |
| t1_rollercoaster | y | 1032.0 | 360.9 → 688.0 | 130.5 → 130.5 (133.4 / 178.7) |
| t1_scarabrae | y | 1336.0 | 484.1 → 890.7 | 192.0 → 192.0 / 212.0 (249.0 / 317.9) |
| t1_stonehenge | x | 736.0 | 223.6 → 490.7 | 61.8 → 100.8 / 94.9 (151.1 / 142.4) |
| t2_katabatic | x | 1512.0 | 530.2 → 1008.0 | 215.1 → 215.1 / 215.7 (298.6 / 323.6) |
| t2_riverdance | y | 840.0 | 500.0 → 560.0 | 190.3 / 132.1 → unchanged (= dist) |
| t2_scarabrae | x | 1557.0 | 739.8 → 1038.0 | 319.9 → 319.9 (337.8 / 365.0) |
| ta_drydock | y | 1310.7 | 332.8 → 873.8 | 116.4 → 181.7 (272.5 / 272.6) |
| skatepark | y | 536.0 | 536.0 → 536.0 | 132.8 → 132.8 (132.8) |

Every in-scope team gets wider. Depth grows on most maps and never shrinks.
A zone centred on its old centre can overhang the play area across: `katabatic_ta` t1 at centre 312.3 m with width 983.0 m spans [-179.2, 803.8] against play [-696.3, 778.2], so the shift rule below is needed.

## Design

All in `maps/tools/` (stdlib Python, not in the game graph) plus manifest data. No C++ changes and no new dependency edge.

Rule per team t (own flag f, enemy flag e), in the base frame:
1. Axis: x when |e.x − f.x| ≥ |e.y − f.y| of the team-1→team-2 flag vector, else y (the `spawn_boxes` rule; both teams share the axis). s = +1 when the enemy flag lies at a larger axis coordinate than the own flag, else −1.
2. B = the axis-aligned bounding box of all of team t's zones; play = the play rectangle above. In the base frame: `a0, a1` are B's axis extent, `c0, c1` its cross extent; `p_a0, p_a1, p_c0, p_c1` are play's.
3. front = `a1` if s > 0 else `a0`; rear_oob = `p_a0` if s > 0 else `p_a1`; dist = |front − rear_oob|.
4. new_width = max(c1 − c0, (p_c1 − p_c0) · 2/3); new_depth = max(a1 − a0, dist · 2/3).
5. Already satisfied (new_width − width ≤ 1 mm and new_depth − depth ≤ 1 mm): team t's zones are left exactly as they are (skatepark).
6. Otherwise team t must have exactly one zone and it must be a 4-point axis-aligned rectangle (else the tool exits 2 naming map and team). The new rectangle:
   - Axis: the front edge stays at `front`, and the rear edge moves to front − s · new_depth.
   - Across: centred on (c0 + c1)/2 with width new_width, then shifted by the smallest amount that puts [lo, hi] inside [p_c0, p_c1]. new_width ≤ p_c1 − p_c0 always holds, so the shift always fits.
   - It is written as `{"shape": "polygon", "points_mm": [[x0,y0],[x1,y0],[x1,y1],[x0,y1]], "team": t}` with x0 < x1, y0 < y1, replacing the old zone at the same list index. Coordinates are unrounded floats, and every other key and zone is untouched.
   - Since dist · 2/3 < dist, the rear edge stays inside the play area.
7. "Map width" is the play-area extent across the base axis, i.e. the distance between the OOB walls the player sees. It is not the heightmap extent when play bounds are set.

Output: `json.dump(manifest, f, indent=2)` + `"\n"`, as `--rezone` writes.
A manifest whose existing formatting differs is reformatted in full; that is accepted (pure whitespace).

### Public API sketch

`maps/tools/widen_spawn_zones.py` (module docstring states the rule above verbatim, numbered 1–7):

```python
def play_rect(manifest, manifest_dir):
    """The play rectangle (x0, x1, y0, y1) in mm: manifest["play_bounds"] x_mm/y_mm when present
    (shape absent or "rectangle"), else the extent centred on the origin, (cols - 1) *
    cell_size_mm by (rows - 1) * cell_size_mm, cols/rows from layer 0's PNG IHDR (path relative
    to manifest_dir).
    \\throws ValueError when play_bounds has another shape ("circle play bounds are not
    supported"), or when the PNG is not a PNG."""

def widen_team_zones(zones, own_flag_xy, enemy_flag_xy, play):
    """Team zones after rule steps 1-6 (module docstring): a new list, same length and order.
    \\pre zones non-empty; own_flag_xy != enemy_flag_xy; play = (x0, x1, y0, y1), x0 < x1, y0 < y1.
    \\detail Returns `zones` unchanged (equal list, each zone dict equal) when the bounding box
    already meets both minimums within 1 mm. Otherwise requires one zone that is a 4-point
    axis-aligned polygon, else ValueError("team zones are not one axis-aligned rectangle").
    The widened rectangle keeps the front edge (the edge facing the enemy flag along the axis),
    has width max(old, 2/3 * play extent across) and depth max(old, 2/3 * distance from the
    front edge to the play edge behind it), lies inside `play`, and is centred across on the old
    centre unless that would leave `play`, in which case it is shifted the least amount
    inward."""

def widen_manifest(manifest, manifest_dir):
    """A deep copy of `manifest` with the team-1 and team-2 spawn zones widened by
    widen_team_zones (each team against the other's flag), every other key and zone unchanged.
    \\pre exactly one flag_stand objective each for teams 1 and 2, and at least one spawn zone per
    team; else ValueError naming what is missing. Pure apart from reading the PNG header."""

def main(argv):
    """CLI: `widen_spawn_zones.py [--check] <manifest.json>...`.
    Without --check: rewrites each manifest whose widen_manifest result differs (indent 2,
    trailing newline) and prints `<path>: widened` or `<path>: unchanged`; exit 0.
    --check: writes nothing, prints `<path>: needs widening` for each manifest that would
    change, exit 1 if any would, else 0. Any ValueError or unreadable file: one line on stderr
    `<path>: <message>`, exit 2 (no file written after the first error in apply mode)."""
```

### Blast radius

- Only Python and JSON: no C++ header changes. Baked maps for the 23 changed sources (plus `katabatic_t2`) rebake; tests reading `//maps:all` re-run.
- Files: `maps/tools/widen_spawn_zones.py` (new), `maps/tools/BUILD.bazel` (a `py_binary` for the tool), `maps/BUILD.bazel` (filegroup), `maps/tools/README.md`, 23 manifests (generated by the tool, not hand-edited). One module (`maps`). About 25 coder turns.

### Derived data

- Baked `.fpsmap`s of the 23 sources and `katabatic_t2`: rebuilt by Bazel. Developer copies in `maps/` need `cp -f bazel-bin/maps/*.fpsmap maps/` (playtest step).
- `ClassicPairTest` zone equality holds: identical inputs give identical outputs (probe).
- `vertexSitsBehindFlag` holds: the front edge is kept 50 m behind the flag, and the zone grows only rearward along the axis.
- `HasTwoSpawnZonesInsideTheMapAndOverTerrain`: the new zones stay inside the play rectangle, which is inside the extent. The "over terrain" part of that test is a relation to re-run, not a number to trust; a failure means a zone now covers a hole. Report it; do not shrink the zone.
- No snapshot, wire or kernel change.

## Acceptance criteria

- `python3 maps/tools/widen_spawn_zones.py --check` over the 24 in-scope manifests exits 0 on the branch, and the same command on `main` before the change exits 1.
- `maps/skatepark_source/skatepark.json` is unchanged in the diff.
- For each of the other 23 manifests, the diff touches only `spawn_zones` entries of teams 1 and 2, apart from whitespace if the file's formatting differed.
- For every widened team, the front-edge coordinate along its axis equals the old one, to the last digit written.
- `//maps:widened_spawn_manifests` lists the 24 manifests and the layer-0 PNG of each, and is visible to `//maps/tools:__pkg__`.
- `bazel test //...` is green, including `classic_maps_test`.
- `maps/tools/README.md` has a "Widen spawn zones" entry giving the rule and the instruction to rerun the tool after `--rezone` or a reconversion.

## Test contract

Tester, `maps/tools/widen_spawn_zones_test.py` (py_test, linux-only like the other converter tests):
- `widen_team_zones`, one synthetic rectangle play (−1000..1000 × −500..500 mm) and flags on y (own at y = −300, enemy at y = +300):
  - narrow and shallow zone: widened to width 2/3 × 2000 and depth 2/3 × (front − (−500)); front unchanged;
  - zone already wide (width ≥ 2/3 × 2000) but shallow: width unchanged, depth grown;
  - zone already meeting both: the returned list equals the input;
  - zone near one side (centre at x = 900): widened rectangle lies inside play and touches x = 1000;
  - mirror case: team with the enemy at smaller y (s = −1): rear edge moves toward +y;
  - axis x case (flags on x): width is measured along y;
  - boundary: a zone whose width is 1 mm short of 2/3 × cross is widened, while one 1 mm inside the tolerance is left unchanged;
  - two zones or a non-rectangular polygon that do not meet the rule: ValueError.
- `play_rect`: with play_bounds → its rectangle; without → the PNG-derived extent; a circle → ValueError.
- `widen_manifest`: a missing team-2 flag → ValueError; zones of team 0 and other keys come back equal.
- `main`: `--check` exit 1 on a narrow temp manifest, 0 after an apply run; exit 2 with one stderr line on a malformed manifest.
- Check test (the smoke): over `//maps:widened_spawn_manifests`, for every manifest and team, the zone bounding box meets both minimums within 1 mm. This means running `--check` on all 24 and expecting exit 0. (Do not assert that the front edge lies behind the flag: skatepark's zones reach about 99 m in front of its flags by design.)
- Do not test: the per-map widths or depths of the table above, exact coordinates in the manifests, or JSON formatting.

## Playtest steps

`P-MAP-104` Wider base spawn zones (`bazel build //...` and `cp -f bazel-bin/maps/*.fpsmap maps/` first): `./play --host`, `/force mode ctf`, then for each of `raindance_ta`, `katabatic_ta`, `dangerous_crossing_t1`, `raindance_t2`: `/force map <name>`. In 3D at 1280x720, open the spawn screen for each team, and die and respawn about 10 times on each.
- Correct: the zone fills a wide band behind the base, the near edge as before, and respawns scatter across it.
- Wrong: a zone in front of the flag, a zone off the map, or spawns inside base walls.
- Over-corrected: spawns so far back that reaching the flag takes much longer than before; note how long the run to your own flag takes from the rear edge.

## Sequencing

1. `maps/tools/widen_spawn_zones.py` and its `py_binary` in `maps/tools/BUILD.bazel`; `//maps:widened_spawn_manifests` filegroup in `maps/BUILD.bazel`. Builds on its own.
2. Run `python3 maps/tools/widen_spawn_zones.py maps/<each of the 24 sources>_source/<name>.json` once, then commit the rewritten manifests. Run `bazel test //src/unbound/world/... //src/unbound/render/... //maps/...`.
3. README entry.

This plan touches `maps/BUILD.bazel` and the classic manifests. Run it before `PLAN-map-rename-ubd` or after that plan lands, not in parallel with it. It must land before `PLAN-map-flag-modes`, which adds a key to the same manifests.

## Out of scope / follow-ups

- Make `spawn_boxes` in `ter_to_source.py` apply the same rule, so a reconversion does not need the extra run.
- Expose the rule in the browser map editor.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`-equivalent docstrings with preconditions.
- [x] Every number has a source (developer rule; probe table) and the criteria follow from the rule.
- [x] Current-state claims cited from `ter_to_source.py`, `gen_skatepark.py`, `map_compile_lib.hpp`, `classic_maps_test.cc`.
- [x] Geometry premise carries a probe (spawn-widen-1, BASE 9fd3a5f, sanity passed).
- [x] P-MAP-104 is free; no scene shots.
- [x] No new dependency edge.
- [x] Blast radius filled; fits the size limit.
- [x] No simulation change.
- [x] Criteria and test contract cover every "In" line.
- [x] Open questions empty.
