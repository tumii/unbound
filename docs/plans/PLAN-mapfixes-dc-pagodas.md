# PLAN-mapfixes-dc-pagodas: Dangerous Crossing T1 and T2 pagodas clear of the terrain

Status: ready
Pair: low (two map sources, four pagodas, every number below; no code)
Backlog source: docs/backlog/map-fixes-continued.md (bullets 2 and 3). Part 2 of the map-fixes-continued series (part 1 PLAN-hud-stamp-map-line; then PLAN-mapfixes-arx-5, -arx-6 and a terrain-hole plan).
Concept sources: none (map content)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Draft, verbatim:
- "dangerous crossing t1 has burried bases of the pagodas, rais the pagodas so their floor is not burried (screenshot_20261127_163552, screenshot_20261127_163637)"
- "same for dangerous crossing t2 (screenshot_20261127_163919, screenshot_20261127_164023)"

## Goal

On `dangerous_crossing_t1` and `dangerous_crossing_t2`, every pagoda's floor (the top of its bevelled base) is above the terrain, so a player can stand under the roof. Today terrain rises up to 2.3 m through the floors.

## Scope

- In, for each of the four pagodas (T1 pagoda1, pagoda2; T2 pagodaA, pagodaB):
  - raise base and roof together by the pagoda's Δ (table below);
  - add one straight skirt box under the bevel, down into the terrain.
- In: the two README bullets in `maps/tools/README.md` (lines 203–204) gain "on a straight skirt set into the terrain".
- Out:
  - Bases, bridges, the TA variant (`dangerous_crossing_ta`, which already stands clear) and the classic `t1_`/`t2_` stems.
  - Pagoda shapes and sizes (only z changes, plus the skirt).
  - Raindance T1 pagoda 1 (also buried; not in the draft, see follow-ups).

## Current state

- Each pagoda is two boxes in the manifest (same centre x/y and `yaw_deg`):
  - a base slab with `top_inset_mm` = d on all sides (a 45° bevel of depth d);
  - a roof box above it.
- Frames: T1 `rotate_quarter_turns` 2, so world = manifest (-x, -y). T2 has 1, so world = manifest (-y, x).
- Today (manifest mm):

| pagoda | file line | centre (x, y), yaw | base box centre z, half | d | base top z_b | roof box centre z, half z | roof underside z_r |
|---|---|---|---|---|---|---|---|
| T1 pagoda1 | t1 json ~143 / ~122 | (204183, 239544), -43.543647 | 139080, [7666.665, 7666.665, 500] | 1000 | 139580 | 147580, 1000 | 146580 |
| T1 pagoda2 | t1 json ~268 / ~247 | (-23848, -240641), -4.583553 | 132625, same | 1000 | 133125 | 141125, 1000 | 140125 |
| T2 pagodaA | t2 json ~1044 / ~1023 | (343635.0801968008, -86395.00653851763), -179.909 | 141398, [11950, 11950, 500] | 1000 | 141898 | 150148, 2250 | 147898 |
| T2 pagodaB | t2 json ~1086 / ~1065 | (-387673.12701892224, 269153.56813566457), -60 | 154814, [12950, 12950, 1000] | 2000 | 155814 | 164064, 2250 | 161814 |

- Base top half extent: 6666.665 (T1) and 10950 (T2).
- Tests pin today's z values: `src/unbound/world/dangerous_crossing_t1_test.cc` `k_pagodas` (z_b, z_r) and `PagodaRoofFloatsOverAnOpenBevelledBase`; `dangerous_crossing_t2_test.cc` the same with d.
- Terrain under each base, probe `mapfixes-cont-1` (`generated/probe/mapfixes-cont-1/`, BASE 0cfb6cb). Values are `topSurfaceHeight` on a 250 mm grid over the base's bottom footprint (half 7666.665 / 11950 / 12950); sanity lines (today's solid/open at the base top) passed:

| pagoda | bot_min | bot_max | buried by (bot_max - z_b) | other structures in the column up to roof + 20 m |
|---|---|---|---|---|
| T1 pagoda1 | 139178 | 140796 | 1216 | none |
| T1 pagoda2 | 132734 | 135433 | 2308 | none |
| T2 pagodaA | 141385 | 142967 | 1069 | none |
| T2 pagodaB | 154334 | 156874 | 1060 | none |

## Design

Rule, fixed before the probe:
- new base top z_b' = ceil_10mm(bot_max + 300), so the floor clears the highest terrain under the whole footprint by at least 0.3 m;
- Δ = z_b' - z_b;
- the roof moves up by the same Δ, so the open height under the roof stays 7 m (T1) and 6 m (T2);
- the skirt is a box with the base's bottom half extent, from floor_10mm(bot_min - 1000) up to the bevel's foot (z_b' - d), so its foot is at least 1 m in the ground everywhere under the footprint.

| pagoda | Δ | base box centre z (half z unchanged) | z_b' | skirt box centre z, half z (z range) | roof box centre z | z_r' |
|---|---|---|---|---|---|---|
| T1 pagoda1 | 1520 | 140600 | 141100 | 139135, 965 (138170..140100) | 149100 | 148100 |
| T1 pagoda2 | 2615 | 135240 | 135740 | 133235, 1505 (131730..134740) | 143740 | 142740 |
| T2 pagodaA | 1372 | 142770 | 143270 | 141325, 945 (140380..142270) | 151520 | 149270 |
| T2 pagodaB | 1366 | 156180 | 157180 | 154255, 925 (153330..155180) | 165430 | 163180 |

- Edits per pagoda: change the two `center_mm` z values, and insert the skirt right after the base box. The skirt is `"kind": "box"` with the pagoda's centre x/y, `half_mm` [bottom half, bottom half, half z] (T1 7666.665309005367, T2 A 11950, T2 B 12950), the same `yaw_deg`, `"ground_relative": false`, and no `top_inset_mm`.
- Nothing else in either manifest changes. The probe found no other structure in any pagoda's column (up to 20 m above today's roof), so the raise touches nothing.
- Terrain outside the footprint may still rise above the new floor within 3 m of the base (ring max 136354 at T1 pagoda2). That ground is outside the floor and accepted.

### Public API sketch

No code API change. The contract is the baked `maps/dangerous_crossing_t1.ubdmap` and `maps/dangerous_crossing_t2.ubdmap`, read through `loadMap`, `structureContainsPoint` and `topSurfaceHeight`, in each pagoda's local frame (u, v about its centre along its yaw; world as under Current state). For each pagoda, with z_b', z_r', d and the half extents from the tables:
- Open under the roof: no structure for |u|, |v| at most the top half minus 0.5 m, z in (z_b' + 0.25 m, z_r' - 0.25 m).
- Floor: solid at z_b' - 0.1 m for |u|, |v| at most the top half.
- Bevel: at a distance e in (0, d) outside the top square, solid below z_b' - e and open above it.
- Skirt: solid for |u|, |v| at most the bottom half, z from floor_10mm(bot_min - 1000) + 0.1 m up to z_b' - d.
- Roof: solid at (0, 0, z_r' + 0.5 m).
- Clear of the terrain: `topSurfaceHeight` < z_b' at every point of the bottom footprint.

### Blast radius

- No header changes. `//maps:dangerous_crossing_t1_ubdmap` has 4 reverse dependencies, `//maps:dangerous_crossing_t2_ubdmap` 6, all data.
- Files:
  - coder: two JSON sources and `maps/tools/README.md`;
  - tester: `dangerous_crossing_t1_test.cc` and `dangerous_crossing_t2_test.cc`.
- About 15 coder turns.

### Derived data

- The two baked maps (build products).
- The classic stems and `ClassicPairTest`: unaffected. These two defaults already differ from their classics in structures only, and terrain, objectives and spawns are untouched.
- `docs/status/maps.md`: the orchestrator adds "on a straight skirt, clear of the terrain" to both pagoda descriptions.

## Acceptance criteria

- In each manifest, each pagoda's base and roof `center_mm` z equal the table's, and a skirt box with the table's z, the base's bottom half extent and the pagoda's yaw follows its base box.
- No other structure, region, objective or spawn of either manifest differs from `HEAD` (diff shows only those lines).
- For each of the four pagodas, `topSurfaceHeight` over the bottom footprint stays below z_b' (the tester's test reads the baked map).
- `maps/tools/README.md` lines for both maps mention the skirt.
- `bazel build //...` and `tools/run_tests.sh` pass.

## Test contract

Per map, per pagoda (all four), from the API sketch:
- Floor clear of terrain: sample the bottom footprint (both edges and interior, at least a 0.5 m grid); every `topSurfaceHeight` < z_b'.
- Open volume under the roof (as today's test with z_b', z_r').
- Bevel profile at e = 0.25 m and d - 0.25 m outside the top square on all four sides: solid 0.1 m below z_b' - e, open 0.1 m above.
- Skirt: solid at the bottom footprint's corners (inset 0.1 m) between its bottom + 0.1 m and z_b' - d - 0.1 m. Open just outside the bottom footprint (0.1 m out) at mid skirt height.
- Roof solid above z_r'.
- Not to test: Δ itself, the 0.3 m margin, or terrain outside the footprint.

Smoke: the existing `classic_maps_test` and both map tests load the baked maps; no new smoke.

## Playtest steps

- P-MAP-106 Pagodas clear of the terrain:
  - Setup: `bazel build //...`, then `cp -f bazel-bin/maps/*.ubdmap maps/`, then `./play --host`.
  - Load each map: `/force map dangerous_crossing_t1`, then `dangerous_crossing_t2`.
  - Walk to both pagodas on each map (the spots of screenshots 163552/163637 and 163919/164023).
  - Correct: the floor under each roof is a clean flat square above the grass on all sides, with the bevel and a straight skirt going into the ground; you can walk and ski onto it; the roof floats over it as before.
  - Wrong: grass poking through the floor, or a gap under the skirt where the ground falls away.
  - Over-corrected: the base standing more than about 1 m proud of the ground at its highest side, or the roof looking pushed far above the surroundings.

## Sequencing

1. `dangerous_crossing_t1.json`: two pagodas (z edits, skirts). Builds alone (the test's old z values then fail; the tester updates them in the same run).
2. `dangerous_crossing_t2.json`: the same.
3. README lines.

The plan touches only these two map sources, so it runs in parallel with every other plan of the series.

## Out of scope / follow-ups

- `raindance_t1` pagoda 1 is still buried to its roof tip (`docs/status/maps.md`). The same rule would fix it; it is a backlog item for the developer.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no code API).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry a probe result (`generated/probe/mapfixes-cont-1/`, BASE 0cfb6cb, sanity passed); derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
