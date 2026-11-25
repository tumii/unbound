# PLAN-mapfixes-raindance-ta-2: raindance_ta part 2 (mid-field: forward towers, heaps, bridge)

Status: ready
Pair: low (edits the source PLAN-mapfixes-raindance-ta-1 creates; five deletion boxes and 31 new structures given verbatim; no C++, no sim, wire or threading change)
Backlog source: docs/backlog/mapfixes-raindance.md (the raindance_ta mid-field items)
Concept sources: none (map content)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The rest of `raindance_ta` loses its voxel clutter:
- each forward tower becomes "a rectangular tower with a side tower (slanted roof) and a slanted top roof ... and a single antenna on top";
- each heap becomes one frustum foundation;
- the bridge becomes a flat deck with a small railing, symmetric pillars and a symmetric roof of two parallel bars with crossbars over the pillars.

## Scope

- In: the edits below to `maps/raindance_ta_source/raindance_ta.json`, an updated README bullet, and the tests.
- Out:
  - The 14 turret boxes at manifest (±89.5 m, ∓253.5 m) are kept.
  - Colours.
  - The classic `ta_raindance` is not touched.

## Current state

- After PLAN-mapfixes-raindance-ta-1: `maps/raindance_ta_source/raindance_ta.json` holds 346 structures:
  - the 306 classic structures outside the team-area boxes, in classic order;
  - then 40 new ones.
  - `rotate_quarter_turns` 2: world = manifest (-x, -y).
  - The forward towers, heaps and bridge are the converter's voxel pieces.
- All coordinates below are manifest frame. "Copy 1" is the piece at negative manifest x; copy 2 is its point image (-x, -y), as the converter made it (the forward towers' top frustums 215 and 1030 are exact images).
- Forward tower copy 1 (classic structures with centre x in (-245000, -192000), y in (-150000, -105000); 68 of them; copy 2 has 91; screenshots 221054, 221107):
  - Below z 140 m: a hollow frame of thin walls. Probe raindance-2 puts the terrain there at 139768–143224, so it is buried.
  - Main tower: solid from about 140 to 180 m over x -238..-221 m, y -141..-125 m.
  - Top roof: rises toward +x to about 196 m.
  - Antenna: about (-222, -133.8) m, up to 212 m (frustum 215 at 205–206 m).
  - Side tower: north of it (x -236..-222 m, y -125..-112 m). Its slanted roof climbs from about 141 m at y -112 m to about 172 m at the main tower.
  - East ledge: a thin slab, x -219..-199 m, y -137.5..-127.5 m, top about 148 m.
  - Measured from slices and top-height maps of the manifest for this plan.
- Heaps (copy 1: centre x in (-73000, -52000), y in (84000, 106000), 30 structures; copy 2: 25; screenshot 221335): a stepped voxel pile about (-62.7, 95.2) m, plateau about 130–131 m, with a round pad on top.
- Bridge (x in (-13000, 13000), y in (-84000, 84000), 78 structures; screenshot 221346):
  - Deck: x -10672..11040, y -81920..82720, top about 125 m, with a girder below to 118 m.
  - Rails: 1 m high at both edges.
  - Pillars: at stations y ≈ ±25.7 m and ±66.5 m about y 0.4 m, with lintels at 146–151 m.
  - Roof: an asymmetric pair of bars at 153–157 m (+x bar 6 m wide, -x bar 4 m), crossbars at 157–158 m, decorative frustums 600, 628, 629.
  - Probe raindance-2: the terrain under the deck is 72 m at y 0. It rises above the deck top at the ends, 124883–126963 at |y| ≥ 69–70 m, so the deck runs into the hillsides as today.
- The geometry test `src/unbound/world/raindance_ta_test.cc` and the README bullet come from PLAN-mapfixes-raindance-ta-1.

## Design

### Deleted (292 structures; by structure centre, manifest frame)

- Forward towers: x in (-245000, -192000), y in (-150000, -105000) (68); and x in (192000, 245000), y in (105000, 150000) (91).
- Heaps: x in (-73000, -52000), y in (84000, 106000) (30); and x in (52000, 73000), y in (-106000, -84000) (25).
- Bridge: x in (-13000, 13000), y in (-84000, 84000) (78).
- None of PLAN-mapfixes-raindance-ta-1's 40 new structures lies in these boxes. The remaining 54 structures keep their order; the 31 new ones below follow them in the listed order.

### New structures (every one has `"ground_relative": false`)

**Forward towers.** Copy 2 negates x and y and adds 180° to each wedge's yaw. Boxes stay at yaw 0.

| # | piece | kind | center_mm copy 1 | center_mm copy 2 | half_mm | yaw c1 / c2 | top_inset_mm |
|---|---|---|---|---|---|---|---|
| 1 | main tower | box | [-229500, -133000, 159000] | [229500, 133000, 159000] | [8500, 8000, 21000] | 0 / 0 | — |
| 2 | top roof | wedge | [-229500, -133000, 188000] | [229500, 133000, 188000] | [8500, 8000, 8000] | 0 / 180 | — |
| 3 | side tower | wedge | [-229000, -118500, 155000] | [229000, 118500, 155000] | [6500, 7000, 17000] | -90 / 90 | — |
| 4 | antenna | box | [-222500, -133000, 202500] | [222500, 133000, 202500] | [1500, 1500, 9500] | 0 / 0 | [1000, 1000, 1000, 1000] |
| 5 | east ledge | box | [-210000, -132500, 146000] | [210000, 132500, 146000] | [11000, 5000, 2000] | 0 / 0 | — |

- Copy 1 geometry:
  - Main tower: x -238000..-221000, y -141000..-125000, z 138000–180000.
  - Top roof: rises from zero height at x -238000 to 196000 at x -221000 (local +x = manifest +x).
  - Side tower: one wedge over x -236000..-222000, y -125000..-112000. With yaw -90 its local +x is manifest -y, so it rises from 138000 at y -112000 to 172000 against the main tower's north face. The draft asks for a side tower with a slanted roof. Below about 141 m it is buried.
  - Antenna: tapers from half 1500 to 500 between 193000 and 212000. Its foot sinks into the top roof, whose surface is 193176–196000 under it.
  - East ledge: today's thin slab, z 144000–148000, against the main tower's east face. The draft does not name it; it is kept as one piece rather than dropped, because it is a standing surface.
- Bottom: probe raindance-2 gives the terrain along both towers' outlines as ≥ 139768 (copy 1) and 139893 (copy 2). By the rule (largest whole metre ≤ min - 1000) the bottom is 138000. The hollow frame below goes.

**Heaps.**

| # | piece | center_mm copy 1 | center_mm copy 2 | bottom / top radius | half_height |
|---|---|---|---|---|---|
| 6 | heap | [-62720, 95220, 126500] | [62720, -95220, 126500] | 10000 / 6000 | 3500 |

- A round frustum foundation from 123000 to 130000, today's plateau height, with today's pile's footprint (about 16 × 19 m) rounded to radius 10 m.
- Probe raindance-2: the terrain on the bottom circle is ≥ 124639 (both copies), so by the rule the bottom is 123000. About 5 m shows above the ground.

**Bridge** (yaw 0, centred on x 0, y 400; symmetric about both).

| # | piece | center_mm | half_mm |
|---|---|---|---|
| 7 | deck | [0, 400, 124000] | [10800, 82300, 1000] |
| 8, 9 | rails | [-10400, 400, 125500], [10400, 400, 125500] | [400, 82300, 500] |
| 10–17 | pillars | [±9000, y_s, 139000] for y_s ∈ {66900, 26100, -25300, -66100} (order: y_s descending, -x before +x) | [1500, 5000, 14000] |
| 18, 19 | roof bars | [-8250, 400, 155000], [8250, 400, 155000] | [2250, 72000, 2000] |
| 20–23 | crossbars | [0, y_s, 155000] for the same y_s, descending | [6000, 5000, 2000] |

- Deck: today's extent (x -10800..10800, y -81900..82700), one 2 m slab with its top at today's 125000. The girder below goes.
- Rails: 0.8 m wide, 1 m high, the full length.
- Pillars: 3 m × 10 m, standing on the deck at 7500 ≤ |x| ≤ 10500 from 125000 to the bars at 153000. The deck stays open 15 m wide between them.
- The stations are today's (±25.7 m, ±66.5 m about y 400), made symmetric.
- Roof: two bars 4.5 m wide at 6000 ≤ |x| ≤ 10500, flush with the pillars' outsides, z 153000–157000, y -71600..72400. They cover the outer stations' pillars (to |y - 400| = 71500).
- Crossbars between the bars over each station: |x| ≤ 6000, the pillars' length.

Structure count: 346 - 292 + 31 = 85. That is 2 × 5 forward tower pieces, 2 heaps and 17 bridge pieces (deck, 2 rails, 8 pillars, 2 bars, 4 crossbars).

### Files

- `maps/raindance_ta_source/raindance_ta.json`: the structure edits above.
- `maps/tools/README.md`: the `raindance_ta` bullet gains: "..., the forward towers as a box with a slanted roof wedge, a side-tower wedge, a ledge and one antenna, the heaps as round frustum foundations, and the bridge as one deck with two rails, eight pillars and a roof of two bars with crossbars."

### Public API sketch

There is no code API change. The contract is the baked `maps/raindance_ta.fpsmap` with `structureContainsPoint`. World = manifest (x, y) → (-x, -y). Copy 2 frames are copy 1's turned 180° about the origin.

- Forward tower copy 1 (manifest):
  - Main tower: x -238000..-221000, y -141000..-125000, z 138000 to 180000.
  - Roof top: z = 180000 + 16000 (x + 238000) / 17000 over the same footprint.
  - Side tower: x -236000..-222000, y -125000..-112000, top z = 138000 + 34000 (-112000 - y) / 13000.
  - Antenna: centre (-222500, -133000), half 1500 → 500 over z 193000–212000.
  - Ledge: x -221000..-199000, y -137500..-127500, z 144000–148000.
- Heaps: centre (-62720, 95220) / (62720, -95220); radius 10000 at z 123000 → 6000 at 130000.
- Bridge (manifest):
  - Deck |x| ≤ 10800, -81900 ≤ y ≤ 82700, z 123000–125000.
  - Rails 10000 ≤ |x| ≤ 10800, z 125000–126000.
  - Pillars 7500 ≤ |x| ≤ 10500, |y - y_s| ≤ 5000, z 125000–153000.
  - Bars 6000 ≤ |x| ≤ 10500, -71600 ≤ y ≤ 72400, z 153000–157000.
  - Crossbars |x| ≤ 6000, |y - y_s| ≤ 5000, z 153000–157000.

### Blast radius

- No header changes.
- The same map target as PLAN-mapfixes-raindance-ta-1 (35 reverse dependencies, 14 tests, all data).
- Files: the JSON and the README (coder), `raindance_ta_test.cc` (tester).
- About 30 coder turns.

### Derived data

Only the baked `raindance_ta.fpsmap`. `ClassicPairTest` already skips its structures.

## Acceptance criteria

- The manifest has 85 structures: the 54 kept ones, byte-equal and in order, then the 31 new ones exactly as in the tables.
- No classic structure with its centre in the five deletion boxes remains.
- The README bullet carries the mid-field sentence.
- `bazel build //maps:all` succeeds.
- `tools/run_tests.sh` passes, including `raindance_ta_test` with the cases below, `ClassicFlagReachTest/raindance_ta` and `ClassicTaFlagWalkTest/RaindanceTower`.
- `python3 scripts/check_docs_refs.py --check` passes.

## Test contract

The tester extends `src/unbound/world/raindance_ta_test.cc`. Points are manifest-frame metres, turned to world, for copy 1 and (negated) for copy 2.

1. Forward towers:
   - Main faces: solid at x -237.9 and -221.1 and open at -238.1 and -220.9, at y -133 and z from 138.5 to 179.5 in 1 m steps.
     - Skip the open probe at x -220.9 for z 143.9–148.1 (the ledge).
     - Solid at y -140.9 and open at -141.1, at x -230.
   - Top roof: at x ∈ {-236, -230, -224}, y -138: solid at roof(x) - 0.1 and open at roof(x) + 0.1.
   - Side tower: at y ∈ {-114, -118, -122}, x -229: solid at side(y) - 0.1 and open at side(y) + 0.1.
     - Open at x -236.1 and -221.9 for z 150, at y -118.
   - Antenna: solid at (-222.5, -133, z) for z 196.5–211.5; open at (-222.5, -133, 212.1) and at (-220.4, -133, 205).
   - Ledge: solid at (-205, -132.5, 146); open at (-205, -132.5, 148.1) and (-205, -132.5, 143.9).
2. Heaps:
   - Solid at radius 9.9 at z 123.1 and radius 6.0 - 0.1 at z 129.9 (8 directions).
   - Open at radius 10.1 at z 123.1 and radius 6.1 at z 129.9.
   - Open at the centre at z 130.1.
3. Bridge:
   - Deck: solid at (x, y, 124.9) for x ∈ {-10.5, 0, 10.5}, y from -81.5 to 82.5 in 5 m steps. Open at (±10.9, 0.4, 124).
   - Rails: solid at (±10.4, y, 125.9); open at (±10.4, y, 126.1) and (±9.9, y, 125.5) away from pillars (|y - y_s| > 5.5).
   - Pillars, for each y_s and side: solid at (±7.6, y_s, z) and (±10.4, y_s, z), open at (±7.4, y_s, z), for z from 126.5 to 152.5 in 2 m steps.
   - Clear span: open at (x, y, z) for |x| ≤ 7.4, y ∈ {y_s, (y_s + next y_s)/2}, z from 125.1 to 152.9. Nothing between deck and roof but the pillars.
   - Roof: solid at (±8.25, y, 155) for y from -71 to 72 in 5 m steps. Open at (0, y, 155) midway between stations. Solid at (0, y_s, 155) for every station. Open at (±10.7, y_s, 155).
   - Nothing left below: open at (0, 0.4, 120) and (±8, 0, 140) (no girder, no lintel).
4. Smoke: the TA-1 cases and `ClassicFlagReachTest/raindance_ta` still pass.

Do not test literal halves beyond these relations, the post-bake structure count, or colours.

## Playtest steps

P-MAP-90 Raindance TA mid-field. First `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, then `./play --host`, `/force map raindance_ta`, `bots 0`, 3D at 1280x720.

1. Each forward tower:
   - Correct: one rectangular tower with a slanted top roof and one tapered antenna, a side tower whose roof slopes from the hill up to the main tower, and a flat ledge on the east side.
   - Wrong: voxel steps, round arcs, a hollow frame.
   - Judge whether the ledge should stay.
2. Each heap: one round, flat-topped mound about 5 m high.
3. Bridge:
   - Correct: one flat deck with a low railing along both edges, eight identical pillars (four per side), a roof of two straight bars joined by four crossbars over the pillars, symmetric from every side, no lintels or girder clutter.
   - Ski across both ways; the deck runs into the hillsides at both ends as before.

## Sequencing

1. After PLAN-mapfixes-raindance-ta-1 has landed: edit the JSON (the deletion boxes and the 31 new structures). Run `bazel build //maps:all`.
2. Update the README bullet.
3. Tester: extend `raindance_ta_test.cc`.

## Open questions

None.

## Ready checklist (planner)

- [x] No code API; the map contract is stated.
- [x] Every number has a source: slices and top-height maps of the classic manifest (cited), the backlog, and probe raindance-2 (`generated/probe/raindance-2/`, BASE eba8dafa88fa5ed56c1ec4984ba0bc5f07886b46; sanity passed; no fixes).
  - Recomputed: the deletion counts (68, 91, 30, 25, 78; the 14 turret boxes outside every box), the roof wedge under the antenna (193176 at its west edge > its foot 193000), the side-tower slope, the pillar, bar and crossbar extents, and the count 85.
- [x] Current-state claims are cited from the manifest and from PLAN-mapfixes-raindance-ta-1.
- [x] Terrain premises (forward tower and heap bottoms, bridge ends) carry probe raindance-2.
- [x] P-MAP-90 is free. No scene shots. No "with tests" in coder steps.
- [x] No new dependency edge. The plan fits the size limits.
- [x] Simulation invariants untouched.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
