# PLAN-mapfixes-arx-6: arx_novena_ta aqueduct end blocks, smooth flanks, jumps down to the floor

Status: ready
Pair: low (one map source edited by a throwaway script: one geometric deletion rule, two replaced end pieces, nine resized jump pieces; every number below)
Backlog source: docs/backlog/map-fixes-continued.md (Arx bullets for screenshots 093208, 093221, 093316). Part 4 of the map-fixes-continued series. Part 1 is PLAN-hud-stamp-map-line, part 2 PLAN-mapfixes-dc-pagodas, part 3 PLAN-mapfixes-arx-5 (base, plaza, houses, bend plates); the terrain-hole plan follows.
Concept sources: none (map content)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Runs after PLAN-mapfixes-arx-5 has landed: both edit `maps/arx_novena_ta_source/arx_novena_ta.json`.

Draft, verbatim:
- "screenshot_20261127_093208: start pipe has an ugly cut, put a block here instead of the last aqueduct segment"
- "screenshot_20261127_093221 aqueduct horizontal protruding staggered blocks shall be removed, the flanks can be smooth from top to bottom"
- "screenshot_20261127_093316 the ramps in the aqueducts shall go down to the bottom (no way below them); there are 3 of them, one in each base and one in the middle of the map, fix all."

Developer decision taken in planning: each ramp keeps the original slope (rise 4360 over 7630) and starts on the trough floor, so it grows longer. The flat top stays where it is, and the jump is solid down to the floor.

## Goal

The aqueduct reads as one clean structure:
- each open end of the N and S lines finishes in a solid block instead of a terrain cut through the pipe;
- the outer faces run smooth from ledge to ground, without the classic strips that stick out in staggered bands;
- the three jumps are solid ramps from the trough floor, with no space under them to get stuck in.

## Scope

- In, all in `maps/arx_novena_ta_source/arx_novena_ta.json`:
  - the two end trough arcs replaced by solid boxes;
  - every thin classic strip on an aqueduct line's outer face deleted;
  - the nine jump pieces (three per jump) resized to reach the floor.
  - Closes ISSUE 26-11-25-25 (outer-face strips differ between N and S, strip through house 3107): the strips go on every line.
- In: the `arx_novena_ta` bullet in `maps/tools/README.md` gains one sentence (below).
- Out:
  - Bends, chord walls and plaza decks: PLAN-mapfixes-arx-5.
  - The house side protrusions (pieces at the corner houses' walls): PLAN-mapfixes-arx-5.
  - Terrain holes along the aqueduct: the terrain-hole plan.
  - Gates, piers, arches, decks, walls and base fills of the aqueduct: unchanged.
  - The trough carve regions: unchanged; the end blocks cover the carve at both ends.
  - Colours; converter; the classic `ta_arx_novena`.

## Current state

Probe `mapfixes-cont-1` (`generated/probe/mapfixes-cont-1/output.txt`, BASE 0cfb6cb, sanity passed) listed today's pieces. Indices below are today's; PLAN-mapfixes-arx-5 shifts them, so the coder finds every piece by the geometry given, never by index.

- Lines (manifest frame, world = manifest (-x, -y)). Across d = distance from the line axis.
  - C: y 54, x -307200..307200.
  - N: y 409600.067, x -307200..40000.
  - S: y -409599.976, x -40000..307200.
  - W: x -327680.42, y 20480..389120.
  - E: x 327679.871, y -389120..-20480.
  - Each line's shell reaches |d| = 10560 (the outer face). The trough is open inside radius 7500 below the rim.
- End trough arcs (`"kind": "arc"`, `radius_mm` 7500, `thickness_mm` 3060, `yaw_deg` -90, `slope` 0):
  - N end (today 1018): centre (35524.994, 409600.067, 72171.569), `length_mm` 8950.012, x 31049.988..40000. Rim 72171.569, floor 64671.569.
  - S end (today 1006): centre (-34974.966, -409599.976, 72147.79), `length_mm` 10050.068, x -40000..-29949.932. Rim 72147.79, floor 64647.79.
  - The ground closes the pipe beyond both ends. At the end, the half pipe shows the terrain cut through its open trough (093208).
- Thin outer-face strips: classic boxes, unyawed (no `yaw_deg` key), about 2 m tall. They are 1.04 m (inner faces) to 1.84 m (outer faces) deep across, at staggered heights (z 34–66 m), with their inner face exactly on a line's outer face |d| = 10560. Examples: N +side 211–214, 297–303, 325, 331, 333 (y 420160..422000); N -side 203–210, 302, 324, 330, 332 (y 398000..399040).
  - Probe count by the rule under Design: N 25, S 26, W 23, E 40, C 0; 114 in all.
  - N strip 213 (x -222..-164 m, z 48..50) runs through house 3107's body (issue 26-11-25-25).
- Jumps: per jump an up-wedge (`yaw_deg` 0, rising toward +x), a flat box and a down-wedge (`yaw_deg` 180), each `half_mm` y 7370, z 2180. The underside is at rim - 4690 and the top at rim - 330. Slope 4360/7630. Today:

| jump | line axis | rim | floor f = rim - 7500 | up-wedge x | flat x | down-wedge x | centre z |
|---|---|---|---|---|---|---|---|
| N | y 409600.067 | 56181.85 | 48681.85 | -276070..-268440 | -268440..-252520 | -252520..-244890 | 53671.85 |
| S | y -409599.976 | 56171.57 | 48671.57 | 244890..252520 | 252520..268440 | 268440..276070 | 53661.57 |
| C | y 0 | 57451.569 | 49951.569 | -15590..-7960 | -7960..7960 | 7960..15590 | 54941.569 |

  - Each jump lies on a level piece (N: arc 1016, x -307200..-224950; S: 1008, x 226050..307200; C: 1009, the whole C line), so the floor is constant along it.
- `src/unbound/world/arx_novena_ta_test.cc` pins the old shapes: `AqueductEndsRunIntoTheHill` (no solid at (±35660, ±409600, 69000)), `AqueductTroughIsClearAlongTheWholeRide`, `JumpRampsSlopeUpToTheFlatFromBothSides`, `JumpLeavesTheTroughOpenBelowIt`.

## Design

The coder writes a throwaway script (not committed) applying these steps to the manifest as PLAN-mapfixes-arx-5 left it.

### 1. End blocks

Replace each end trough arc by a box at the same index:
- N: `"kind": "box"`, `center_mm` [35524.994, 409600.067, 66116.569], `half_mm` [4475.006, 10560, 6055], `yaw_deg` 0, `"ground_relative": false`. So it spans x 31049.988..40000, the full shell width, z 60061.569 (the deck underside, floor - 4610) to 72171.569 (the rim).
- S: `center_mm` [-34974.966, -409599.976, 66092.79], `half_mm` [5025.034, 10560, 6055]. So x -40000..-29949.932, z 60037.79..72147.79.
- The deck, walls and base fill under each end piece stay. The pipe now ends in a flat vertical face at x ±31049.988 (N +, S -) from floor to rim, and the block's top is flush with the ledges.

### 2. Strip deletion

Delete every structure S that meets all of:
- `"kind": "box"` with no `yaw_deg`, or `yaw_deg` a multiple of 90;
- for some line L (C, N, S, W, E), S's plan extent along L overlaps L's range with positive length;
- across L, S's extent is [a, b] with a within 20 mm of 10560 and 0 < b - a ≤ 2000 (the +side), or the mirror [-b, -a] (the -side);
- S's top (centre z + half z) is at most 80000.

No authored piece matches: walls and decks end at |d| 10560 from inside, piers span the full width, chord walls are yawed. Probe count on BASE: 114 (N 25, S 26, W 23, E 40). Pieces PLAN-mapfixes-arx-5 already removed under the plaza (the strips east of team 1's plaza at x -226..-218 m and their team-2 twins) lower the count. The commit message gives the number deleted per line.

### 3. Jumps down to the floor

Every ramp keeps its slope and runs from the floor f up to the flat top t = rim - 330, so rise t - f = 7170 and run 7170 · 7630 / 4360 = 12547.5. The flat box reaches the floor too. New pieces (same order, kind, yaw and `half_mm` y 7370; half z 3585, centre z f + 3585):

| jump | up-wedge x (half x 6273.75) | flat x (half x 7960) | down-wedge x (half x 6273.75) | centre z |
|---|---|---|---|---|
| N | -280987.5..-268440 (centre -274713.75) | -268440..-252520 (centre -260480) | -252520..-239972.5 (centre -246246.25) | 52266.85 |
| S | 232342.5..252520 (centre 242431.25) | 252520..268440 (centre 260480) | 268440..280987.5 (centre 274713.75) | 52256.57 |
| C | -20507.5..-7960 (centre -14233.75) | -7960..7960 (centre 0) | 7960..20507.5 (centre 14233.75) | 53536.569 |

- Check: bottom = f, top = f + 7170 = rim - 330 (N 55851.85, S 55841.57, C 57121.569), unchanged from today.
- Every new piece lies on the same level arc as before: N within x -307200..-224950, S within 226050..307200, C within the C line.
- The pieces sit inside the trough (|d| ≤ 7370 < 7500). Below the half pipe's curve they lie inside the shell, so nothing shows outside the aqueduct.

### 4. README

The `arx_novena_ta` "Hand-edited content" bullet gains: "Both open ends of the aqueduct finish in a solid block, its outer faces run smooth to the ground, and the three jumps are solid ramps from the trough floor."

### Public API sketch

No code API change. The contract is the baked `maps/arx_novena_ta.ubdmap` with `structureContainsPoint`, in manifest mm (world = manifest (-x, -y)), lines and f as under Current state:
- End blocks: solid at (±35525, ±409600, z) for z from the rim - 7400 up to the rim - 100 (N with +, S with -). Open just above the rim (rim + 100).
- Pipe up to the block: at x = ±(31049.988 - 500), the trough is open at (axis, f + 3000).
- Flanks: for each line L and its range, open at |d| = 10560 + 500 for every height from the ground + 0.5 m up to the rim, except where a building, a gate, a plaza deck or a bridge meets the face (the tester samples away from those, e.g. N at x -100000 and -60000, S at x 60000 and 100000, W at y 100000 and 300000, E at y -100000 and -300000).
- Jumps, per jump with x0 = the up-wedge's low end and x1 = the down-wedge's low end:
  - at the centreline (d 0), the top surface is f + 0.571429 (x - x0) on the up ramp, t on the flat, and f + 0.571429 (x1 - x) on the down ramp;
  - solid from f + 100 up to the surface - 100 everywhere on [x0 + 500, x1 - 500];
  - open at the surface + 100.

### Blast radius

- No header changes. `//maps:arx_novena_ta_ubdmap`: 3 reverse dependencies, all data.
- Files: the JSON and `maps/tools/README.md` (coder), `arx_novena_ta_test.cc` (tester). The issue file `docs/issues/low-26-11-25-25-arx-aqueduct-face-strips-asymmetric.md` is deleted.
- About 30 coder turns.

### Derived data

- The baked `arx_novena_ta.ubdmap` only.
- `docs/status/maps.md`: the orchestrator updates `arx_novena_ta`'s entry (end blocks, smooth faces, jumps solid from the floor), drops ISSUE 26-11-25-25 from it, and takes the "trough open below" wording out.

## Acceptance criteria

- The two end trough arcs are boxes with the centres and halves of step 1; no arc with `radius_mm` 7500 has its along range beyond x 31049.988 (N) or below x -29949.932 (S).
- No structure matches step 2's rule after the edit, and the commit message states the number deleted per line.
- The nine jump pieces have the x ranges, half extents and centre z of step 3.
- `grep -rn "26-11-25-25" src docs maps` finds nothing; the issue file is deleted.
- README bullet extended.
- `bazel build //...` and `tools/run_tests.sh` pass.

## Test contract

From the API sketch (rewriting the four tests named under Current state):
- End blocks, both ends: solid through the block's height at its centre and 0.5 m inside each along face; open over the rim; the trough open 0.5 m before the block's face.
- Flanks: on each line at two along positions away from buildings, gates, the plaza and bridges, sample |d| 10560 + 100 and + 500 at 1 m steps from ground + 0.5 m to the rim: all open. Both sides of each line.
- Jumps, all three:
  - the surface rule at five along points per ramp and three on the flat;
  - solid down to f + 100 at d 0 and at d ±3000 (above the half pipe's surface there);
  - nothing open between the floor and the jump anywhere on [x0 + 500, x1 - 500] (this replaces `JumpLeavesTheTroughOpenBelowIt`);
  - open 0.5 m beyond each low end at f + 500 along the centreline (the ramp starts at the floor, not before).
- `AqueductTroughIsClearAlongTheWholeRide`: excludes the jump spans (now [x0, x1]) and the end blocks.
- Not to test: the 114 count, strip indices, or the slope as a literal beyond the rise/run relation the sketch states.

Smoke: `classic_maps_test` loads the baked map; no new smoke.

## Playtest steps

- P-MAP-107 Arx aqueduct ends, flanks and jumps:
  - Setup: `bazel build //...`, then `cp -f bazel-bin/maps/*.ubdmap maps/`, then `./play --host`, then `/force map arx_novena_ta`.
  - Walk to the N line's open end (team 1's side, screenshot 093208 spot) and look down the pipe: it ends in a flat block wall, flush with the ledges, with no terrain inside the pipe. The same at the S end.
  - Fly along the N, S, W and E outer faces (093221 spot): smooth walls with arches below, no horizontal bars sticking out.
  - Ski down each of the three jumps from both sides (both bases, centre): the ramp starts on the trough floor with no lip, and nothing is open under it.
  - Wrong: a step or gap at a ramp's foot; a hole under a jump; terrain in the pipe end; strips left on a face.
  - Over-corrected: an end block standing proud of the ledge, or a ramp that throws you noticeably higher than before (the top height is unchanged).

## Sequencing

1. End blocks (step 1).
2. Strip deletion (step 2).
3. Jumps (step 3).
4. README; delete the issue file.

Each step leaves a buildable map; the old tests fail until the tester's rewrite lands in the same run. Runs after PLAN-mapfixes-arx-5 (same JSON); parallel with PLAN-hud-stamp-map-line and PLAN-mapfixes-dc-pagodas.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no code API).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry a probe result (`generated/probe/mapfixes-cont-1/`, BASE 0cfb6cb); derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
