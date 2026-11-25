# PLAN-mapfixes-katabatic-ta-2: katabatic_ta part 2 (sniper towers and centre towers)

Status: ready
Pair: low (edits the source PLAN-mapfixes-katabatic-ta-1 creates; four deletion boxes and 10 new structures given verbatim; no C++, no sim, wire or threading change)
Backlog source: docs/backlog/mapfixes-kata_ta.md (sniper towers, centre towers)
Concept sources: none (map content)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The towers of `katabatic_ta` lose their voxel shells.

Draft, verbatim:
- "base sniper towers can be immensely simplified: again, one frustum shape with pyramid on top, room in the middle made by cutting two orthogonal blocks out."
- "the center towers are the same but larger, but this time with a hollow inside, 4 ways in at the bottom; (screenshot_20261125_101227 shows a defect where the ground shows through, fix); the top floor has a whole where you can drop down (or fly up through)"

## Scope

- In: the edits below to `maps/katabatic_ta_source/katabatic_ta.json`, an extended README bullet, and the tests.
- Out:
  - The heaps (part 3) and everything PLAN-mapfixes-katabatic-ta-1 authored.
  - The box at manifest (440, 400) m south of sniper tower 1 is kept.
  - Colours. The classic `ta_katabatic` is not touched.

## Current state

- After PLAN-mapfixes-katabatic-ta-1, `maps/katabatic_ta_source/katabatic_ta.json` held 1565 structures:
  - 1535 kept classic structures in classic order;
  - then 30 new base pieces.
  - The side-tower rework (merged at 9fb4fed) changed only base pieces #7 and #8 of both teams and kept the count. Call the count the coder finds N; it is 1565 at 9fb4fed. None of the base pieces lies in a deletion box below; they stand within manifest x 247..342 m and y 515..637 m (team 1, plate with bevel and pad), and x -255..-160 m and y -275..-142 m (team 2).
  - `rotate_quarter_turns` 2: world = manifest (-x, -y).
- All coordinates below are in the manifest frame. Measured for this plan from slices, top-height maps and index runs of the classic manifest:
  - Sniper tower 1, axis (455950, 478300):
    - a hollow voxel shell, half about 19 m at z 45 m narrowing to about 12 m at 85 m, down to about 40 m on the downhill side;
    - an open room band from 86 to 93 m between corner stubs;
    - a pyramid from about 94 to 112 m;
    - 218 structures.
  - Sniper tower 2, axis (-281000, -102750):
    - a shell, half about 17 m at 33 m and 10.5 m at 57 m;
    - a room band from 58 to 64 m;
    - a pyramid from 65 to about 86 m;
    - 160 structures.
  - Centre tower A, axis (199550, -23150):
    - a hollow shell from 135 to 153 m on a base slab (124–128 m, half 22.5 m), no floor;
    - a solid middle from 155 to 179 m;
    - a room band from 180 to 187 m;
    - a pyramid from 187 to about 208 m;
    - 412 structures.
  - Centre tower B, axis (-81900, 289400): the same, with a 6 m shaft through the middle (153–178 m) from the room down into the hollow, and a pyramid to 206 m; 258 structures.
  - The defect in screenshot 101227 is the terrain showing inside a centre tower's hollow, which has no floor.
- Probe kata-ta-1 (`generated/probe/kata-ta-1/`, BASE 26bdf2d54f733f8e8bd8ca1c6249f1e6a587d00a, sanity passed, no fixes), terrain:
  - sniper 1 on a crest falling from about 58 m at the axis to 36–43 m about 20 m out;
  - sniper 2 from about 32 m to 24–28 m;
  - centre tower A on a flat top at 125.6–126.3 m (maximum within 22 m of the axis 126281);
  - centre tower B at 124.2–125.6 m (maximum 125625).
- Grammar (`world/map_compile_lib.hpp` `expandBoxCuts`): cuts apply in order. Each cut plane is checked in every z band of the host, whether or not the cut reaches that band (`map_compile_lib.cpp` `bandPlanes`, seen in the coder's failed bake): it must lie strictly inside a sloped host side at both ends of the band, or on or beyond it at both. A plane on or beyond the host's extent is unused.
- The geometry test `src/unbound/world/katabatic_ta_test.cc` and the README bullet come from PLAN-mapfixes-katabatic-ta-1.

## Design

### Deleted (1048 structures)

Delete every structure whose `center_mm` (x, y) lies strictly inside one of these boxes (mm):

| tower | x | y | count |
|---|---|---|---|
| sniper 1 | (430000, 480000) | (450000, 505000) | 218 |
| sniper 2 | (-305000, -255000) | (-125000, -80000) | 160 |
| centre A | (170000, 230000) | (-50000, 5000) | 412 |
| centre B | (-110000, -55000) | (260000, 320000) | 258 |

- In the classic array these are the 0-based indices 493, 507, 1719–1934 (sniper 1); 13, 546–704 (sniper 2); 1122–1533 (centre A); 843–906, 928–1121 (centre B).
- Checked by script: the boxes catch exactly these and nothing else, and none of PLAN-mapfixes-katabatic-ta-1's pieces.
- The remaining N - 1048 structures keep their order; the 10 new ones follow them in the listed order.

### New structures

Every one is a box with `"ground_relative": false` and `yaw_deg` 0.

| # | piece | center_mm | half_mm | top_inset_mm (all four) | cuts (host-local center_mm / half_mm) |
|---|---|---|---|---|---|
| 1 | sniper 1 | [455950, 478300, 66500] | [20700, 20700, 26500] | 10600 | [0, 0, 23000] / [6000, 30000, 3500]; [0, 0, 23000] / [30000, 6000, 3500] |
| 2 | sniper 1 pyramid | [455950, 478300, 103000] | [10100, 10100, 10000] | 9850 | — |
| 3 | sniper 2 | [-281000, -102750, 46500] | [17500, 17500, 18500] | 7400 | [0, 0, 15000] / [6000, 30000, 3500]; [0, 0, 15000] / [30000, 6000, 3500] |
| 4 | sniper 2 pyramid | [-281000, -102750, 75000] | [10100, 10100, 10000] | 9850 | — |
| 5 | centre A lower | [199550, -23150, 139000] | [22600, 22600, 14000] | 6160 | hollow [0, 0, 750] / [13000, 13000, 13250]; doors [0, 0, -9500] / [3000, 30000, 3000] and [0, 0, -9500] / [30000, 3000, 3000] |
| 6 | centre A upper | [199550, -23150, 170000] | [16440, 16440, 17000] | 7480 | shaft [0, 0, -3500] / [3000, 3000, 13500]; room [0, 0, 13500] / [5500, 30000, 3500] and [0, 0, 13500] / [30000, 5500, 3500] |
| 7 | centre A pyramid | [199550, -23150, 197000] | [8960, 8960, 10000] | 8710 | — |
| 8 | centre B lower | [-81900, 289400, 138500] | [22820, 22820, 14500] | 6380 | hollow [0, 0, 950] / [13000, 13000, 13550]; doors [0, 0, -9600] / [3000, 30000, 3000] and [0, 0, -9600] / [30000, 3000, 3000] |
| 9 | centre B upper | [-81900, 289400, 170000] | [16440, 16440, 17000] | 7480 | shaft [0, 0, -3500] / [3000, 3000, 13500]; room [0, 0, 13500] / [5500, 30000, 3500] and [0, 0, 13500] / [30000, 5500, 3500] |
| 10 | centre B pyramid | [-81900, 289400, 197000] | [8960, 8960, 10000] | 8710 | — |

Cuts are written in the order listed: on a lower host, hollow, door along y, door along x; on an upper host, shaft, room along y, room along x.

- Each centre tower is two stacked tapered boxes split at z 153000, the hollow's ceiling. The lower host runs from z_b to 153000, the upper from 153000 to 187000. Together they are one frustum: the halves are H_c at both ends of each, and the faces are continuous.
- Why two hosts: `expandBoxCuts` (`map_compile_lib.cpp`, `bandPlanes`) checks every cut plane in every z band of its host, including bands the cut does not reach. In a single host the hollow's ±13000 planes cross the sloped side above the hollow, at z ≈ 168636 where H_c = 13000, and the bake fails ("plane x = -13000 mm crosses the host's sloped side"). Split at 153000:
  - In the lower host, the hollow planes ±13000 lie inside the half at both ends of both bands: 22600 or 22820 at the bottom, 16440 at the top.
  - The upper host carries only the ±3000 and ±5500 planes, inside H_c ≥ 8960 in every band.
  - The hollow's top and the shaft's bottom lie on the host faces at 153000, so those planes are unused.

Structure count: N - 1048 + 10 (527 when N = 1565).

### Geometry (mm, tower-local u = x - axis x, v = y - axis y, z absolute)

- Sniper towers, one profile.
  - Room floor z_r: 86000 (sniper 1) and 58000 (sniper 2), today's room bands.
  - Half H_s(z) = 11500 + 0.2 (z_r - z) from the bottom z_b to the top z_r + 7000 (H_s = 10100 there). The half at the room floor, 11500, and the slope 0.2 lie between today's two towers (12 m and 10.5 m; 0.17 and 0.27).
  - Room: the two cuts remove |u| ≤ 6000 and |v| ≤ 6000 from z_r to the top. They leave four corner pillars 4.1 to 5.5 m wide, open on all four sides.
    - Cut check: the planes ±6000 lie inside H_s ≥ 10100; the planes ±30000 and the top plane are unused.
  - Pyramid: from z_r + 7000 to z_r + 27000, half q_s(z) = 10100 - 0.4925 (z - z_r - 7000), top 250 square.
    - Sniper 1: 93–113 m (today about 94–112 m).
    - Sniper 2: 65–85 m (today 65 to about 86 m).
  - Bottom z_b: the largest whole metre with terrain ≥ z_b + 1000 along the bottom square of half H_s(z_b) (probe kata-ta-1):
    - sniper 1: 40000 (half 20700, margin 346);
    - sniper 2: 28000 (half 17500, margin 141).
    - Both stand on a crest, so the downhill side shows more of the frustum, as today.
- Centre towers, the same idea larger.
  - Half H_c(z) = 10500 + 0.22 (180000 - z) from z_b to the top 187000 (H_c = 8960). H_c is 22300 at the floor (today's base slab 22.5 m) and 16440 at 153000.
  - Hollow: |u|, |v| ≤ 13000 from the floor z_f to 153000 (today's hollow ceiling). The walls are 3.4 m thick at the top and about 9.3 m at the floor.
  - Floor z_f: the host is solid from z_b to z_f, so the terrain cannot show inside (the screenshot 101227 defect). z_f is the terrain maximum within 22 m of the axis, plus a margin:
    - centre A: 126500 (margin 219);
    - centre B: 125900 (margin 275).
    - The sill stands 0.2–0.3 m (A) and 0.3–0.6 m (B) above the terrain at the door mouths.
  - Four ways in: the door cuts remove |u| ≤ 3000 and |v| ≤ 3000 from z_f to z_f + 6000 through the whole tower. That gives 6 m × 6 m doors on all four faces, joined in the hollow.
  - Shaft (the hole in the top floor): |u|, |v| ≤ 3000 from 153000 to 180000, from the hollow's ceiling through the solid middle to the room floor. You can drop down it or fly up it.
  - Room: as for the sniper towers, |u| ≤ 5500 and |v| ≤ 5500 from 180000 to 187000. The pillars are 3.5 to 5 m wide.
  - Pyramid: 187000–207000, half q_c(z) = 8960 - 0.4355 (z - 187000), top 250 square (today's tip about 206–208 m).
  - Bottom z_b by the sniper rule:
    - centre A: 125000 (half 22600, margin 262);
    - centre B: 124000 (half 22820, margin 437).
  - Cut check: every plane is checked in every band of its host (two hosts, above). The ±30000 planes and the planes on a host's top or bottom face are unused.

### Files

- `maps/katabatic_ta_source/katabatic_ta.json`: the structure edits above.
- `maps/tools/README.md`: the `katabatic_ta` bullet gains, before "A re-conversion": "The sniper towers are one tapered box each with a room cut out of its top band and a pyramid on top; the centre towers are the same, larger, with a hollow behind four doors at the bottom and a shaft from the hollow up to the room."

### Public API sketch

There is no code API change. The contract is the baked `maps/katabatic_ta.fpsmap` with `structureContainsPoint`. World = manifest (-x, -y). Tower-local (u, v) = manifest (x, y) minus the axis.

- Sniper tower (z_r, z_b) = (86000, 40000) at (455950, 478300) and (58000, 28000) at (-281000, -102750):
  - |u|, |v| ≤ H_s(z) for z_b ≤ z ≤ z_r + 7000;
  - except |u| ≤ 6000 or |v| ≤ 6000 for z_r < z ≤ z_r + 7000;
  - pyramid |u|, |v| ≤ q_s(z) for z_r + 7000 ≤ z ≤ z_r + 27000.
- Centre tower (z_f, z_b) = (126500, 125000) at (199550, -23150) and (125900, 124000) at (-81900, 289400):
  - |u|, |v| ≤ H_c(z) for z_b ≤ z ≤ 187000, except:
    - |u|, |v| ≤ 13000 for z_f < z < 153000;
    - |u| ≤ 3000 or |v| ≤ 3000 for z_f < z < z_f + 6000;
    - |u|, |v| ≤ 3000 for 153000 ≤ z < 180000;
    - |u| ≤ 5500 or |v| ≤ 5500 for 180000 < z ≤ 187000;
  - pyramid |u|, |v| ≤ q_c(z) for 187000 ≤ z ≤ 207000.

### Blast radius

- No header changes.
- The same map target as PLAN-mapfixes-katabatic-ta-1 (35 reverse dependencies, 14 tests, all data).
- Files: the JSON and the README (coder), `katabatic_ta_test.cc` (tester).
- About 25 coder turns.

### Derived data

Only the baked `katabatic_ta.fpsmap`. `ClassicPairTest` already skips its structures.

## Acceptance criteria

- The manifest has N - 1048 + 10 structures: the N - 1048 kept ones, byte-equal and in order, then the 10 new ones exactly as in the table, cuts in the listed order.
- No structure with its centre inside the four deletion boxes remains, except the new ones.
- The README bullet carries the tower sentence.
- `bazel build //maps:all` succeeds; the bake prints no cut error.
- `tools/run_tests.sh` passes, including `katabatic_ta_test` with the cases below and `ClassicFlagReachTest/katabatic_ta`.
- `python3 scripts/check_docs_refs.py --check` passes.

## Test contract

The tester extends `src/unbound/world/katabatic_ta_test.cc`. Points are tower-local metres, turned to world (manifest = axis + (u, v), world = manifest negated), for each tower of the kind. H_s, q_s, H_c and q_c are as in the API sketch, in metres.

1. Sniper towers:
   - Faces: solid at (±(H_s(z) - 0.1), 8, z) and open at (±(H_s(z) + 0.1), 8, z); solid at (8, ±(H_s(z) - 0.1), z) and open at (8, ±(H_s(z) + 0.1), z). Both for z from z_b + 0.5 to z_r + 6.5 in 1 m steps.
   - Room: open at (s, 0, z) and (0, s, z) for s from -12 to 12 in 1 m steps and z ∈ {z_r + 0.5, z_r + 3.5, z_r + 6.5}. Solid at (s, 0, z_r - 0.1) for s from -10 to 10. Solid at (±8, ±8, z_r + 3.5) (pillars).
   - Pyramid: solid at (q_s(z) - 0.1, 0, z) and open at (q_s(z) + 0.1, 0, z) for z from z_r + 7.5 to z_r + 26.5 in 1 m steps. Open at (0, 0, z_r + 27.1).
2. Centre towers:
   - Faces: solid at (±(H_c(z) - 0.1), 8, z) and open at (±(H_c(z) + 0.1), 8, z), and the same with u and v swapped, for z from z_b + 0.5 to 186.5 in 1 m steps.
   - Floor and hollow: for u, v ∈ {-12, -6, 0, 6, 12}, solid at z_f - 0.1 and open at z_f + 0.1. Open from z_f + 0.5 to 152.5 in 2 m steps.
   - Ceiling: solid at (u, v, 153.1) for u, v ∈ {-12, -6, 6, 12}.
   - Doors: open at (s, 0, z) and (0, s, z) for s from -24 to 24 in 1 m steps and z ∈ {z_f + 0.5, z_f + 5.5}. Solid at (±3.5, ±16, z_f + 3), (±16, ±3.5, z_f + 3) (jambs), and at (0, ±16, z_f + 6.5) and (±16, 0, z_f + 6.5) (lintels).
   - Shaft: open at (0, 0, z) and (±2.5, ±2.5, z) for z from 153.5 to 179.5 in 1 m steps. Solid at (±3.5, 0, 166) and (0, ±3.5, 166).
   - Room: open at (s, 0, z) and (0, s, z) for s from -12 to 12 and z ∈ {180.5, 183.5, 186.5}. Solid at (±4.5, ±4.5, 179.9) (floor round the hole). Open at (0, 0, 179.9) (the hole). Solid at (±7, ±7, 183.5) (pillars).
   - Pyramid: solid at (q_c(z) - 0.1, 0, z) and open at (q_c(z) + 0.1, 0, z) for z from 187.5 to 206.5 in 1 m steps. Open at (0, 0, 207.1).
3. Smoke, the route the draft names: for each centre tower, every point is open along (0, s, z_f + 1) for s from -24 to 0 in 0.25 m steps, then along (0, 0, z) from z_f + 1 to 186.5 in 0.25 m steps. That is in through a door, up the hollow and the shaft into the room.
4. PLAN-mapfixes-katabatic-ta-1's cases and `ClassicFlagReachTest/katabatic_ta` still pass.

Do not test literal halves beyond these relations, the post-bake structure count, or colours.

## Playtest steps

P-MAP-97 Katabatic TA towers.
- Setup: `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, then `./play --host`, `/force map katabatic_ta`, `bots 0`, 3D at 1280x720, light suit, then heavy.

1. Each sniper tower:
   - Correct: one clean square tapered tower, a room near the top open on all four sides between four corner pillars, a pyramid on top.
   - Jet into the room and out the other side.
2. Each centre tower:
   - Correct: the same shape, larger, with a 6 m door in the middle of each face at the bottom, a tall empty hall inside with a flat floor (no snow showing through, screenshot 101227), a square hole in the hall's ceiling, and the room near the top.
   - Walk in through each door; jet up the shaft into the room; drop back down.
   - Wrong: terrain inside the hall, a step at a door you cannot walk over, the shaft blocked.
   - Judge whether the 0.3–0.6 m door sill on centre tower B is acceptable.

## Sequencing

1. After PLAN-mapfixes-katabatic-ta-1 has landed: edit the JSON (the deletion boxes and the 10 new structures). Run `bazel build //maps:all`.
2. Extend the README bullet.
3. Tester: extend `katabatic_ta_test.cc`.

## Open questions

None.

## Ready checklist (planner)

- [x] No code API; the map contract is stated.
- [x] Every number has a source: slices, top-height maps and index runs of the classic manifest (cited), the backlog, and probe kata-ta-1 (`generated/probe/kata-ta-1/`, BASE 26bdf2d54f733f8e8bd8ca1c6249f1e6a587d00a; sanity passed; no fixes).
  - Recomputed: H_s and H_c at bottom, room and top; the insets (10600, 7400; lower hosts 6160 and 6380, upper hosts 7480); the cut centres relative to each host centre; every cut plane against every band of its host (the bake checks all bands, so a single centre host failed); the floor margins; and the count 527.
- [x] Current-state claims are cited from the manifest and from PLAN-mapfixes-katabatic-ta-1.
- [x] Terrain premises (bottoms, floors, door sills) carry probe kata-ta-1.
- [x] P-MAP-97 is free. No scene shots. No "with tests" in coder steps.
- [x] No new dependency edge. The plan fits the size limits.
- [x] Simulation invariants untouched.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
