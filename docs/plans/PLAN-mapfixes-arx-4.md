# PLAN-mapfixes-arx-4: arx_novena_ta houses, mini bridges, ruins and puddles

Status: ready
Pair: normal (one map source edited by a throwaway script from a probe table: about 1500 deletions, 132 new pieces; judged partly by look, so the art critic runs)
Backlog source: docs/backlog/mapfixes-arx.md (puddles, houses, mini bridges, ruins). Parts 1–3 are PLAN-mapfixes-arx-1..3; the two towns beyond the corner bends get a plan of their own after this one.
Concept sources: none (map content)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Runs after PLAN-mapfixes-arx-3 has landed.

## Goal

The scattered pieces of the default `arx_novena_ta` lose their voxel shells. The draft, verbatim:
- "puddles are modelled as voxels; ... or if that is to complicated, just remove all those patches for now" (developer decision: remove them; no water slab).
- "houses shall be modelled simply as a block with a gable roof"
- "mini bridges shall be one flat deck and very flat/large radius arc segment forming the pillars left and right"
- "ruins around the map can be simplified; try to match fewer boxes while keeping the rough shape" and "simplify ruins, few boes, try to keep rough outline"

## Scope

- In, all in `maps/arx_novena_ta_source/arx_novena_ta.json`:
  - every classic-derived structure the deletion rule selects deleted;
  - 6 houses as a block plus a gable roof each;
  - 2 mini bridges as a deck plus one flat tube arch each;
  - 116 ruin pieces, one primitive per original ruin piece;
  - one README sentence.
- Out:
  - The towns beyond the corner bends (|x| ≤ 420 m and |y| ≤ 75 m outside the centre strip): their own plan.
  - Water surfaces (none is added).
  - Rocks.
  - Colours.
  - The terrain gap of screenshot 101755. It lies at the north aqueduct end, which part 2 rebuilt (end at x 40 m, carves trimmed); the playtest step below checks it.

## Current state

- After part 3 the source holds the classic-derived structures still kept, then the pieces of parts 1, 2 and 3.
- Part 2 merged as db9bea1 with 3475 structures and 372 regions.
  - Its fix round deleted unsupported classic outer-face strips on the N line (y 398520/421080) and the E line (x 339120). Their S twins (around y -398520/-421080) remain.
  - The terrain lookup that rule used was not verified independently, so an N/S asymmetry there is possible. This plan does not change those strips; the playtest step below checks them.
- Probe arx-8 (`generated/probe/arx-8/output.txt`, BASE eb186d68688dd6e71b2edbc38a143c076ec94e31; sanity passed: 6 houses, 6 roofs, the rows equal to round 1 arx-7) lists every original scatter instance outside the bases (60 m about each flag), the centre strip and the towns (|x| ≤ 420 and |y| ≤ 75 m) as one `ROW` line:
  - `ROW <class> <mesh> <instance> c <x> <y> yaw <deg> half_u <m> half_v <m> z <lo> <hi> tilt <deg>`, manifest frame, metres.
  - Classes: 6 `house` (`BE_Block_Bldg_02`), 6 `roof` (`LgRoof_01`), 162 `ruin` (walls, arches, columns, column bases and tops, buttresses, keystones, paving, stairs, blocks) and 66 `water` (`River_Rapid`, which the converter took for a building).
  - `yaw` is the local u axis's direction, `half_u`/`half_v` the local half extents. z is the world range. `tilt` is at most 19.25° (all houses, roofs and bridge pieces have tilt 0).
- The two mini bridges are 23 ruin rows each (5 `BlockPaving`/`BlockPaving02`, 8 `Buttress`, 6 `KeyStone`, 4 `TopofCollumn`), within 25 m of (126.5, 683.3) and of (-126.5, -683.3). For the + one:
  - paving centres run from (110.361, 694.261) to (142.731, 672.309), so the deck heads at -34.14°;
  - paving half extents 4.99/4.96, z 18.88..20.12;
  - buttress clusters at axis positions -20.73 and +17.08 m from the deck centre (half length 5.14), z 11.54..19.81, so the clear span is 27.53 m centred 1.83 m west of the deck centre;
  - keystones at the crown, bottom z 16.785.
  - The - bridge is the exact negative.
- Grammar: an arc's sweep runs from directly below its axis toward local +x then +z (180° is the top); `radius_mm` is the inside surface of a concave arc and the wall extends outward. A box's `top_inset_mm` is [neg_x, pos_x, neg_y, pos_y] and must leave a top face.

## Design

The coder writes a throwaway script (not committed) that reads the `ROW` lines of `/ai/unbound/generated/probe/arx-8/output.txt` and edits part 3's JSON. Units in the JSON are mm.

### 1. Deletions

A classic-derived structure (not a piece of parts 1–3; not an arc or bend) is deleted when its centre (x, y), taken in a row's local frame (u along `yaw`), lies within half_u + g and half_v + g of the row's centre. Then for `house`, `roof` and `ruin` rows its centre z must lie in [z_lo - 1.5, z_hi + 1.5], with g = 1.5 m. For `water` rows its top must be at most z_hi + 1.5 m, with g = 3 m.

The first row that matches decides.

Additionally, aqueduct debris: a classic-derived structure is deleted when its centre lies within 10560 mm across of one of part 2's straight aqueduct lines, within that line's along range, and its top lies below that line's rim at its centre (part 2's floor table plus 7500). The lines are C y 0, N y 409600.067, S y -409599.976, W x -327680.42, E x 327679.871. The orchestrator found debris left in a W/E bay after part 2; this rule clears whatever of that kind remains.

The first rule above takes precedence; the coder reports both counts. On the classic manifest this selects 1531 structures (house 65, roof 26, ruin 468, water 972); some were already deleted by parts 1–3, so fewer remain to delete here. The coder reports the number in the commit message.

### 2. New structures (132), appended in this order

All `"ground_relative": false`.

**a) Houses (12)**: per house a body, then its roof. Rows in this order: the house instances 3106, 3107, 3159, 3686, 3687, 3694 with their roofs 894, 1548, 3158, 2193, 1215, 3693.

| house | body centre (x, y) m | body yaw | body halves (u, v) | body z | roof centre (x, y) | roof yaw | roof halves (u, v) | roof z |
|---|---|---|---|---|---|---|---|---|
| 3106 | -345.600, 420.960 | -90 | 11.856, 11.817 | 47.480..69.240 | -345.600, 420.960 | -90 | 10.880, 10.656 | 69.240..73.030 |
| 3107 | -225.280, 430.240 | -90 | 11.856, 11.817 | 43.000..64.760 | -225.280, 430.080 | 90 | 10.880, 10.656 | 64.760..68.550 |
| 3159 | -209.920, 603.040 | -90 | 11.856, 11.817 | 43.640..59.960 | -209.920, 603.200 | 180 | 10.880, 11.248 | 59.960..63.750 |
| 3686 | 345.600, -420.960 | 90 | 11.856, 11.817 | 47.480..69.240 | 345.600, -420.960 | 90 | 10.880, 10.656 | 69.240..73.030 |
| 3687 | 225.280, -430.240 | 90 | 11.856, 11.817 | 43.000..64.760 | 225.280, -430.080 | -90 | 10.880, 10.656 | 64.760..68.550 |
| 3694 | 209.920, -603.040 | 90 | 11.856, 11.817 | 43.640..59.960 | 209.920, -603.200 | 0 | 10.880, 11.248 | 59.960..63.750 |

- Body: a box with `yaw_deg` and `half_mm` [half_u, half_v, (z_hi - z_lo)/2]; its top is the roof's bottom.
- Roof: a box with `yaw_deg`, `half_mm` [half_u, half_v, (z_hi - z_lo)/2] and `top_inset_mm` [0, 0, half_v - 125, half_v - 125]: a gable whose ridge runs along local u, 250 mm wide.
- Every body and roof is symmetric about both its axes.

**b) Mini bridges (4)**: the + bridge's deck and arch, then the - bridge's (all x and y negated, yaws +180°).

| piece | + bridge |
|---|---|
| deck | box, centre (126546, 683285, 19500), `yaw_deg` -34.14, `half_mm` [24530, 4960, 600] |
| arch | arc, centre (125031, 684312, -4210), `yaw_deg` -34.14, `length_mm` 9920, `radius_mm` 21000, `thickness_mm` 2110, `sweep_deg` 81.88, `sweep_start_deg` 139.06, `concave` true, `slope` 0 |

- The arch's inside surface springs at z 11.66 m at 13.76 m either side of its centre, where the buttresses stood, and crowns at z 16.79 m (the keystones' underside). So r = (13.76² + 5.13²)/(2 · 5.13) = 21.0 m, half angle asin(13.76/21.0) = 40.94°, centre z 16.79 - 21.0 = -4.21 m.
- Its ring reaches 2.11 m up to the deck's underside (18.90 m) at the crown.
- Its two ends run down into the banks as the pillars left and right (outer end at 15.14 m from the centre, z 13.24 m).

**c) Ruins (116)**: one primitive per `ruin` row that is not one of the 46 bridge rows, in file order:
- if max(half_u, half_v) ≤ 1.2 · min(half_u, half_v) and the mesh name contains `Column` or `Collumn`: a frustum (cylinder) at (c, (z_lo + z_hi)/2) with both radii min(half_u, half_v) and `half_height_mm` (z_hi - z_lo)/2;
- otherwise an unpitched box at (c, (z_lo + z_hi)/2), `yaw_deg` = yaw, `half_mm` [half_u, half_v, (z_hi - z_lo)/2].
- Tilt is dropped (the pieces stand upright inside their world z range).

### 3. README

The `arx_novena_ta` bullet gains: "Houses are a block with a gable roof, the two mini bridges a flat deck on one flat arch, every ruin piece one box or column, and the puddle patches are gone."

### Public API sketch

There is no code API change. The contract is the baked `maps/arx_novena_ta.fpsmap` with `structureContainsPoint`. World = manifest (-x, -y).

### Blast radius

- No header changes. `//maps:arx_novena_ta.fpsmap`: 35 reverse dependencies, 14 tests, all data.
- Files: the JSON and the README (coder), `arx_novena_ta_test.cc` (tester).
- About 50 coder turns.

### Derived data

The baked map only. `docs/status/maps.md`: the orchestrator records the scatter in `arx_novena_ta`'s entry.

## Acceptance criteria

- No classic-derived structure that either deletion rule (scatter rows, aqueduct debris) selects remains; the commit message gives both counts.
- The 132 new structures follow part 3's in the order and with the values above.
- The README sentence is present.
- `bazel build //maps:all` succeeds; `tools/run_tests.sh` passes, including parts 1–3's tests.
- `python3 scripts/check_docs_refs.py --check` passes.

## Test contract

Tester file: `src/unbound/world/arx_novena_ta_test.cc`. Points in the manifest frame, turned to world by (-x, -y). Bounds 100 mm inside and outside.

1. Houses, each of the six: (u, v) local to the body yaw.
   - Solid at the body centre at mid height.
   - Solid at (u, v) = (±(half_u - 0.1), 0) and (0, ±(half_v - 0.1)) at body z_lo + 1.
   - Open just outside, at ±(half + 0.1), at the same z.
   - Roof, in the roof's own frame:
     - at h ∈ {0.5, 3.0} above its bottom, solid at v = ±(half_v - (half_v - 0.125) · h / H - 0.1) and open at that + 0.2 (H = roof height);
     - solid at (u 0, v 0, roof top - 0.1) and open at roof top + 0.1;
     - open at (u 0, v ±(half_v - 0.5), roof top - 0.3).
2. Mini bridges, each (in the bridge frame u along -34.14°, v across; the - bridge negated):
   - Deck solid at u ∈ {-24.0, -10, 0, 10, 24.0} (from the deck centre), v ∈ {0, ±4.8}, z 19.5. Open at z 20.2.
   - Arch, with s measured along u from the arch centre (1.83 m west of the deck centre):
     - open under the arch at s ∈ {-12, -6, 0, 6, 12}, v 0, z from 12.0 up to the inside surface -4.21 + sqrt(21.0² - s²) - 0.1, in 0.5 m steps (terrain may cover the low points; only structures are checked);
     - solid in the ring at s 0, z 17.5 and at s ±12, z (-4.21 + sqrt(21.0² - 144)) + 1.0.
3. Ruins: for each of the 116 ruin pieces, solid at its centre (c, (z_lo + z_hi)/2).
4. Puddles gone: open at (c, z_hi + 0.5) for each `water` row whose centre lies more than 15 m from every aqueduct axis (y 0, y ±409.6, x ±327.68) and more than 60 m from both flags, so that no authored piece stands there.
5. Smoke: parts 1–3's tests, `ClassicFlagReachTest/arx_novena_ta` and both `ArxSideTunnels*/arx_novena_ta` walks pass.

The tester reads the rows from the same probe file or copies the values into the test. Do not test the deletion count or colours.

## Playtest steps

P-MAP-103 Arx Novena TA scatter.
- Setup: `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, `./play --host`, `/force map arx_novena_ta`, `bots 0`, 3D at 1280x720.

1. The puddle spots of screenshots 101805–102024: no grey patches left.
2. The houses (101843, 102037, 102042, 111645): a block with a gable roof, symmetric.
3. The mini bridge (101920): one flat deck on one flat arch whose ends run into the banks. Walk across and ski under.
4. Ruins (102015, 112708, 112709): far fewer pieces, the rough outline kept (walls, arches, columns).
5. Compare the N and S aqueduct outer faces near the bases. Where the S face still shows thin classic strips that the N face no longer has (or the reverse), note it as an issue.
6. The spot of screenshot 101755 (the north aqueduct end, team 1's side, and its image): no gap between terrain and structure. If one remains, it becomes an issue file.

## Sequencing

1. Script: deletions, then the 132 pieces; `bazel build //maps:all`; parts 1–3's tests pass.
2. README sentence.
3. Tester: the part 4 tests.

Shares the JSON, the README and `arx_novena_ta_test.cc` with the other Arx parts; runs after part 3.

## Out of scope / follow-ups

- The two towns beyond the corner bends (|x| 307–420 m, |y| ≤ 75 m): one block per building with its roof, the terraces as merged slabs, the props dropped. A plan of its own.

## Open questions

None.

## Ready checklist (planner)

- [x] No code API; the map contract is stated.
- [x] Every number has a source:
  - probe arx-8 (round 2 of arx-7; `generated/probe/arx-8/`, BASE eb186d68688dd6e71b2edbc38a143c076ec94e31; sanity passed; no fixes). arx-7's own sanity failed only on my house/roof count, which included the strip and towns; its rows are identical to arx-8's.
  - arx-1 for the cross-checks.
  - Recomputed: the bridge axis, deck extent and arch radius, angles and centre from the rows; the house bodies' tops from the roof bottoms; the gable insets.
- [x] Current-state claims are cited from the probe and the grammar headers.
- [x] Geometric premises carry probe arx-8.
- [x] P-MAP-103 is free (99–102 are taken by parts 1–3 and the outline plan). No "with tests" in coder steps.
- [x] No new dependency edge; no header change; fits the size limits.
- [x] Simulation invariants untouched.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
