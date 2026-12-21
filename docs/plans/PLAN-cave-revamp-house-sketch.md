# PLAN-cave-revamp-house-sketch: the cave houses from the developer's floor plan

Status: ready
Branch: feature/cave-revamp
Pair: normal
Backlog source: the developer's sketch and notes, 2026-12-21. The sketch is a photo of a squared notebook page, 1 m per square, with a ground plan "G" and an upper plan "U". The notes: "the house is 10x14 meter (+wall thickness); windows are diagonally striped, doors are the 2m gaps; stairs are marked with triangles up/down; there are two pillars holding a 3m deep balcony; the cellar is just a diagonal hallway connecting the two down ramps/stairs; Check that the 2m doors and hallways and ramps fit a heavy and then implement; Note the up stairs: check whether they need a platform (I sketched it L shaped) or if just up and a 2x2 platform in the top level suffices; I don't think so, but if it does, you can widen the two top left rooms by 2m". Piece CR-6 of docs/plans/PLAN-RUNWAY-cave-revamp.md, decisions F9 and F5 (Pair normal for cave map pieces; this supersedes the runway's older "art-ultra" note for CR-6).
Concept sources: none (map geometry).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Each of the eight cave houses (two per wall, one on each side) becomes the developer's floor plan.
- 14 m along the wall by 10 m deep inside, two storeys, back on the wall's face.
- 2 m doors and windows; a straight up ramp ending on a 2 × 2 m platform; a 3 m deep balcony on two pillars with a 1 m parapet; the 40-degree gable roof.
- A down ramp into a cellar hallway that runs straight under the wall to the mirror-image house's down ramp.

Every suit walks every route through every house (probe below). The dummy house of CR-5 goes.

## Decisions taken with the developer (2026-12-21)

- Orientation: the sketch's long side runs along the wall, its back on the wall's face; G is the ground floor and U the upper floor.
- The house across the wall is the sketch's mirror image, so the cellar hallway runs straight under the wall.
- The 40-degree gable roof stays. The balcony gets a 1 m parapet.
- The up stair is a straight ramp plus a 2 × 2 m platform at its head; the sketch's L-shaped landing goes. A heavy climbs it (probe). The two upper rooms at the outer end widen by 2 m into the space the landing freed (plan a 0-5 instead of 0-3), as the developer offered.

## Scope

- In:
  - `maps/ubd_cave_source/gen_cave.py`: `Layout`'s house block, `houses`, `cellar_regions`, the passage cut in `walls_and_highway`, and the Contract bullets Houses and Cellars;
  - the regenerated `ubd_cave.json`;
  - deleting the eight dummy-house test cases named in Sequencing.
- Out:
  - structure shading of openings (ISSUE 26-12-20-06 stays open);
  - house outline colours (CR-13's rule is kept unchanged: every house record carries its quadrant's colour);
  - the wedges (CR-16);
  - any C++ code.

## Current state

Branch at 2f2e01233, `gen_cave.py`:
- `Layout` lines 186-203: `house_centre_m 124.0`, `house_half_length_m 5.0`, `house_depth_m 8.0`, `house_wall_m 0.3`, `slab_m 0.3`, `storey_m 3.0`, `roof_pitch_deg 40.0`, `door_half_width_m 0.8`, `door_height_m 2.4`, `window_half_m 0.6`, `window_sill_m 4.0`, `hatch_half_m 0.9`, `hatch_offset_m 3.0`, `hatch_axis_m 3.5`, `cellar_floor_m 9.0`, `passage_half_width_m 1.5`, `hidden_overlap_m 0.1`.
- `houses(lay)` builds the dummy: a front wall with a door and two windows, two end walls, two slabs with hatches, and two roof wedges. Every record gets `outline_color = quadrant_rgba(...)`.
- `cellar_regions(lay)`: one z_span void per wall, H-shaped (two cellars plus the passage), from `cellar_floor_m` to the outer floor plus `hidden_overlap_m`.
- `walls_and_highway`: the passage cut through each wall's bottom at `house_centre_m`, half-width `passage_half_width_m + hidden_overlap_m`.
- Contract bullets Houses and Cellars (lines 92-103) describe the dummy.
- The outer floor is `plaza_m + outer_rise_m` = 11.5 m.
- Dummy-house tests:
  - `src/unbound/world/ubd_cave_map_test.cc`: `UnderEachHouseTheCellarIsOpenFromItsFloorUpToTheGroundSlab`, `APassageUnderEachWallJoinsItsTwoCellars`, `EachHouseHasADoorInItsFrontAWalkerFitsThrough`, `EachSlabHasAHatchTheGroundOnesOverTheCellar`, `EachHouseHasAGableRoofOfFortyDegreesWithTheCaveWellClearOfTheRidge`.
  - `src/unbound/physics/ubd_cave_walls_sim_test.cc`: `AHeavyAndALightSkiInThroughEachHousesDoor`, `AHeavyDropsThroughEachGroundHatchOntoTheCellarFloor`, `AHeavySkisThroughEachPassageFromOneCellarToTheOther`.

## Design

### Plan coordinates

- a runs along the wall: 0 at the house's outer end (away from the map centre), 14 at its inner end.
- b runs out from the wall's face: 0 at the face, 10 at the front wall's inner face.
- World: u = `house_centre_m` + 7 − a, v = sg · (`wall_half_thickness_m` + b), for the side sg = ±1 of wall k (`local_xy(k, u, v)`).
- So the house spans u 117-131 m (walls outside that), and the two houses of a wall are mirror images in v.
- Heights:
  - floor 11.5 m (the outer floor);
  - upper floor 14.5 m (`storey_m` higher), its slab 14.2-14.5 m;
  - eaves 17.5 m;
  - ridge 21.82 m (roof half-height 0.25 · 10.3 · tan 40° = 2.16 m, twice).
  - Cellar floor 9.0 m.

### The floor plan (the probe's `Layout`)

Ground floor:
- Front wall b 10-10.3 (`house_wall_m`): windows a 1.5-3.5 and 10-12.5, door a 6-8. End walls 0.3 m outside a 0 and a 14.
- Down channel a 5-7: walls at a 5 and a 7, b 0-6.5, standing from the cellar floor. The down ramp falls from b 6.5 (11.5 m) to b 1.0 (9.0 m): 2.5 m over 5.5 m, 24.4°. A 1 m landing block (b 6.5-7.5, full channel width) lies flush with the floor at its head.
- Up channel a 7-9: wall at a 9, b 0-6.5. The up ramp rises toward the wall from b 8 (11.5 m) to b 2 (14.5 m): 3 m over 6 m, 26.6°. A solid head block lies under the platform (b 0-2).
- Pillar stubs a 5 and a 9, b 9-10; the room wall b 5, a 9.1-14, with a door a 10-12.

Upper floor:
- Front: windows a 2.5-4 and 10-12, door a 5-7 onto the balcony.
- Wall a 5, b 0-8.6, with doors b 1-3 (into the two outer rooms) and b 5.5-7.5.
- Room walls b 4 and b 8.5, a 0-4.9.
- Corridor a 5-7 from the 2 × 2 m platform (a 5-7, b 0-2) to the front door.
- Wall a 7, b 2-8.2 (the ramp's side); wall a 9, b 0-8.2; wall b 8.1, a 7.1-8.9 (closing the ramp hole's front).
- The upper slab covers a 0-14, b 0-10 except the hole over the up ramp.

Balcony:
- Slab a 1-13, b 10.3-13.3, at the upper slab's height.
- Parapet 1 m high, `house_inner_wall_m` thick, on its three open sides.
- Two vertical capsule pillars, radius 0.25 m, at a 5 and a 9, b 11.8, from the floor to the slab.

End-wall windows:
- Outer end (a 0): ground b 1-3.5 and 6-8.5; upper b 1-3.
- Inner end (a 14): ground b 0.5-3.5; upper b 0.5-3.5 and 6-9.

Every window has a sill 1.0 m above its storey's floor and is 1.2 m high. Every door is `door_height_m` (2.4 m) high. Inner walls are 0.2 m thick.

Cellar and passage:
- One z_span void per wall, a 5-7, v from −(2 + 7.5) to +(2 + 7.5): the straight hallway from one landing to the other, under both down ramps and through the wall.
- The wall's passage cut is centred at the channel's middle (u = 125 m), half-width 1.0 + `hidden_overlap_m`.

### Code

The coder applies the `gen_cave.py` hunks of probe `cave-revamp-12-r2`'s patch. The patch's artifacts lie in `/ai/unbound/.claude/worktrees/agent-a8b3b19a237d991ef/.probe-out/cave-revamp-12-r2/probe.patch`; the orchestrator copies them to `probes/cave-revamp-12-r2/` before the coder starts. The patch's other hunks (`ubd_cave.json`, `src/unbound/physics/BUILD.bazel`, `ubd_cave_house_probe_test.cc`) are not applied: the JSON is regenerated, and the probe test is not production code. In full, the patch does the following.

`Layout`, the house block:
- Remove `house_half_length_m`, `door_half_width_m`, `window_half_m`, `hatch_half_m`, `hatch_offset_m`, `hatch_axis_m` and `passage_half_width_m`.
- Keep `house_centre_m`, `house_wall_m`, `slab_m`, `storey_m`, `roof_pitch_deg`, `door_height_m`, `cellar_floor_m` and `hidden_overlap_m`.
- Set or add:

```python
    house_length_m: float = 14.0
    house_depth_m: float = 10.0
    house_inner_wall_m: float = 0.2
    window_sill_m: float = 1.0
    window_height_m: float = 1.2
    down_channel_a: tuple = (5.0, 7.0)
    up_channel_a: tuple = (7.0, 9.0)
    down_ramp_b: tuple = (1.0, 6.5)
    up_ramp_b: tuple = (2.0, 8.0)
    cellar_landing_m: float = 1.0
    ground_walls: tuple = ((5.0, 0.0, 5.0, 6.5, True, ()), (7.0, 0.0, 7.0, 6.5, True, ()),
                           (9.0, 0.0, 9.0, 6.5, False, ()), (5.0, 9.0, 5.0, 10.0, False, ()),
                           (9.0, 9.0, 9.0, 10.0, False, ()), (9.1, 5.0, 14.0, 5.0, False, ((10.0, 12.0),)))
    upper_walls: tuple = ((5.0, 0.0, 5.0, 8.6, False, ((1.0, 3.0), (5.5, 7.5))),
                          (0.0, 4.0, 4.9, 4.0, False, ()), (0.0, 8.5, 4.9, 8.5, False, ()),
                          (7.0, 2.0, 7.0, 8.2, False, ()), (9.0, 0.0, 9.0, 8.2, False, ()),
                          (7.1, 8.1, 8.9, 8.1, False, ()))
    front_ground: tuple = ((1.5, 3.5, False), (6.0, 8.0, True), (10.0, 12.5, False))
    front_upper: tuple = ((2.5, 4.0, False), (5.0, 7.0, True), (10.0, 12.0, False))
    outer_end_windows: tuple = (((1.0, 3.5), (6.0, 8.5)), ((1.0, 3.0),))
    inner_end_windows: tuple = (((0.5, 3.5),), ((0.5, 3.5), (6.0, 9.0)))
    balcony_a: tuple = (1.0, 13.0)
    balcony_depth_m: float = 3.0
    parapet_height_m: float = 1.0
    pillar_a: tuple = (5.0, 9.0)
    pillar_radius_m: float = 0.25
```

- A wall tuple is (a0, b0, a1, b1, deep, doors). a0 == a1 is a wall along b; deep walls stand from the cellar floor. Each door is a (from, to) span along the wall.
- An opening tuple is (from, to, is_door).
- The end-window tuples hold (ground spans, upper spans).

`walls_and_highway`, after `passage_bottom = ...`:

```python
    passage_u = lay.house_centre_m + 0.5 * lay.house_length_m - 0.5 * sum(lay.down_channel_a)
    passage_half = 0.5 * (lay.down_channel_a[1] - lay.down_channel_a[0])
```

The passage cut's centre uses `passage_u` in place of `lay.house_centre_m`, and its half u-size `passage_half + lay.hidden_overlap_m`.

`houses(lay)` becomes:

```python
def houses(lay):
    """Per wall k and side sg (+1, then -1), the house of the floor plan with its back on the wall's
    face. Plan coordinates a (along the wall, 0 at the outer end) and b (out from the wall's face)
    map to u = house_centre_m + house_length_m / 2 - a and v = sg (wall_half_thickness_m + b), so
    the two houses of a wall are mirror images."""
    floor = lay.plaza_m + lay.outer_rise_m
    hw = lay.wall_half_thickness_m
    length, depth = lay.house_length_m, lay.house_depth_m
    u_a0 = lay.house_centre_m + 0.5 * length
    t, ti = lay.house_wall_m, lay.house_inner_wall_m
    up = floor + lay.storey_m
    under = up - lay.slab_m
    top = floor + 2.0 * lay.storey_m
    front = depth + t
    roof_half_z = 0.25 * front * math.tan(math.radians(lay.roof_pitch_deg))
    out = []
    for k in range(4):
        a_yaw = 90.0 * k
        for sg in (1, -1):
            start = len(out)
            outline = quadrant_rgba(lay, round(((90.0 * k + 45.0 * sg) % 360.0 - 45.0) / 90.0))

            def centre(a, b, z):
                x, y = local_xy(k, u_a0 - a, sg * (hw + b))
                return [mm(x), mm(y), mm(z)]

            def box(a0, a1, b0, b1, z0, z1, cuts=()):
                ac, bc, zc = 0.5 * (a0 + a1), 0.5 * (b0 + b1), 0.5 * (z0 + z1)
                rec = {"kind": "box", "center_mm": centre(ac, bc, zc),
                       "half_mm": [mm(0.5 * (a1 - a0)), mm(0.5 * (b1 - b0)), mm(0.5 * (z1 - z0))],
                       "yaw_deg": a_yaw}
                if cuts:
                    rec["cuts"] = [{"center_mm": [mm(ac - 0.5 * (c[0] + c[1])),
                                                  mm(sg * (0.5 * (c[2] + c[3]) - bc)),
                                                  mm(0.5 * (c[4] + c[5]) - zc)],
                                    "half_mm": [mm(0.5 * (c[1] - c[0])), mm(0.5 * (c[3] - c[2])),
                                                mm(0.5 * (c[5] - c[4]))]} for c in cuts]
                return rec

            def ramp(a0, a1, b0, b1, z0, z1, toward_wall):
                return {"kind": "wedge",
                        "center_mm": centre(0.5 * (a0 + a1), 0.5 * (b0 + b1), 0.5 * (z0 + z1)),
                        "half_mm": [mm(0.5 * (b1 - b0)), mm(0.5 * (a1 - a0)), mm(0.5 * (z1 - z0))],
                        "yaw_deg": a_yaw - 90.0 * sg if toward_wall else a_yaw + 90.0 * sg}

            def walls(plan, z0_deep, z0, z1):
                for a0, b0, a1, b1, deep, doors in plan:
                    zb = z0_deep if deep else z0
                    if a0 == a1:
                        out.append(box(a0 - 0.5 * ti, a0 + 0.5 * ti, b0, b1, zb, z1,
                                       [(a0 - ti, a0 + ti, s0, s1, z0, z0 + lay.door_height_m)
                                        for s0, s1 in doors]))
                    else:
                        out.append(box(a0, a1, b0 - 0.5 * ti, b0 + 0.5 * ti, zb, z1,
                                       [(s0, s1, b0 - ti, b0 + ti, z0, z0 + lay.door_height_m)
                                        for s0, s1 in doors]))

            def opening(base, is_door):
                z0 = base if is_door else base + lay.window_sill_m
                return z0, z0 + (lay.door_height_m if is_door else lay.window_height_m)

            front_cuts = []
            for base, plan in ((floor, lay.front_ground), (up, lay.front_upper)):
                for s0, s1, is_door in plan:
                    z0, z1 = opening(base, is_door)
                    front_cuts.append((s0, s1, depth - t, front + t, z0, z1))
            out.append(box(-t, length + t, depth, front, floor, top, front_cuts))
            for a0, a1, windows in ((-t, 0.0, lay.outer_end_windows),
                                    (length, length + t, lay.inner_end_windows)):
                cuts = []
                for base, spans in zip((floor, up), windows):
                    for s0, s1 in spans:
                        z0, z1 = opening(base, False)
                        cuts.append((a0 - t, a1 + t, s0, s1, z0, z1))
                out.append(box(a0, a1, 0.0, depth, floor, top, cuts))
            walls(lay.ground_walls, lay.cellar_floor_m, floor, under)
            walls(lay.upper_walls, up, up, top)
            ua0, ua1 = lay.up_channel_a
            da0, da1 = lay.down_channel_a
            ub0, ub1 = lay.up_ramp_b
            out.append(box(0.0, length, 0.0, depth, under, up,
                           [(ua0 + 0.5 * ti, ua1 - 0.5 * ti, ub0, ub1, under - lay.slab_m, up + lay.slab_m)]))
            out.append(box(ua0 + 0.5 * ti, ua1 - 0.5 * ti, 0.0, ub0, floor, under))
            out.append(ramp(ua0 + 0.5 * ti, ua1 - 0.5 * ti, ub0, ub1, floor, up, True))
            out.append(ramp(da0 + 0.5 * ti, da1 - 0.5 * ti, lay.down_ramp_b[0], lay.down_ramp_b[1],
                            lay.cellar_floor_m, floor, False))
            out.append(box(da0 - 0.5 * ti, da1 + 0.5 * ti, lay.down_ramp_b[1],
                           lay.down_ramp_b[1] + lay.cellar_landing_m + lay.hidden_overlap_m,
                           lay.cellar_floor_m, floor))
            ba0, ba1 = lay.balcony_a
            bb1 = front + lay.balcony_depth_m
            out.append(box(ba0, ba1, front, bb1, under, up))
            rail = up + lay.parapet_height_m
            out.append(box(ba0, ba1, bb1 - ti, bb1, up, rail))
            out.append(box(ba0, ba0 + ti, front, bb1 - ti, up, rail))
            out.append(box(ba1 - ti, ba1, front, bb1 - ti, up, rail))
            for pa in lay.pillar_a:
                out.append({"kind": "capsule",
                            "center_mm": centre(pa, front + 0.5 * lay.balcony_depth_m, 0.5 * (floor + under)),
                            "radius_mm": mm(lay.pillar_radius_m), "half_length_mm": mm(0.5 * (under - floor)),
                            "tilt_deg": 0.0, "tilt_toward_deg": 0.0})
            for vc, face in ((0.25 * front, 1), (0.75 * front, -1)):
                yaw = a_yaw + (90.0 if sg * face > 0 else -90.0)
                out.append({"kind": "wedge", "center_mm": centre(0.5 * length, vc, top + roof_half_z),
                            "half_mm": [mm(0.25 * front), mm(0.5 * length + t), mm(roof_half_z)],
                            "yaw_deg": yaw})
            for rec in out[start:]:
                rec["outline_color"] = outline
    return out
```

`cellar_regions(lay)`:
- Docstring: "Per wall, one z_span void from `cellar_floor_m` to `hidden_overlap_m` above the outer floor, under both houses' down channels, their landings and the wall between them: the straight cellar hallway from one down ramp's head to the other's."
- Body:

```python
    hw = lay.wall_half_thickness_m
    u_a0 = lay.house_centre_m + 0.5 * lay.house_length_m
    c0, c1 = lay.down_channel_a
    v = hw + lay.down_ramp_b[1] + lay.cellar_landing_m
```

then, per wall, `uv = [(u_a0 - c1, -v), (u_a0 - c1, v), (u_a0 - c0, v), (u_a0 - c0, -v)]` and `pts = [[mm(x), mm(y)] for x, y in (local_xy(k, u, w) for u, w in uv)]`. The region record is unchanged otherwise.

The landing block exists because, in round 1, every suit climbing a down ramp stuck 0.11-0.25 m below its top, where the ramp ended against the edge of the terrain cut. Ending the ramp on a structure block, as the up ramp ends on its head block, fixed it for every suit and house.

### Contract bullets

- Houses, rewritten: "on each side of each wall, a two-storey house of `house_length_m` by `house_depth_m` inside, its back on the wall's face and its middle `house_centre_m` out along it. The two houses of a wall are mirror images. Plan coordinate a runs along the wall from the outer end, b out from the wall's face; the floor plan is `Layout`'s house block. Outer walls are `house_wall_m` thick, inner walls `house_inner_wall_m`. Doors are `door_height_m` high; windows are `window_height_m` high from `window_sill_m` over their storey's floor. A straight up ramp in `up_channel_a` rises toward the wall to a platform under the upper slab's ramp hole. A straight down ramp in `down_channel_a` falls toward the wall to the cellar floor, its head on a `cellar_landing_m` block flush with the floor. A `balcony_depth_m` balcony over `balcony_a` rests on two capsule pillars, with a `parapet_height_m` parapet. A gable roof of `roof_pitch_deg` covers the house. Every opening, ramp, platform and the balcony is passable on foot by every suit."
- Cellars, rewritten: "per wall the ground is open from `cellar_floor_m` up to the outer floor under both houses' down channels and landings and through the wall's bottom between them: one straight hallway from one down ramp to the other."
- The "Houses: every record ... outline_color" bullet stays.

### Measured (probe `cave-revamp-12`, rounds 1 and 2)

Round 1: BASE 14ac46868, artifacts in `probes/cave-revamp-12/`. Round 2: BASE 2f2e01233, with round 1's patch plus the landing block, artifacts to be copied to `probes/cave-revamp-12-r2/`. Neither round needed a prober fix.

- Sanity, both rounds: a heavy dropped through the down channel at plan (6, 0.5) lands on the cellar floor at 9000 mm, grounded, in all eight houses.
- Routes are walks with `move_forward` held and the view turned to the next point, 1500 ticks at most per leg. They run for heavy, medium and light in all eight houses: 72 runs, 72 ok.
  - A: start outside the front at (7, 14), then the hall (7, 9), the ramp foot (8, 8.8), the ramp head (8, 1.0), the platform (6, 1.0), the corridor (6, 9.2), the balcony (6, 12).
  - B: start at (6, 9), then the landing (6, 7.5), the cellar (6, 0.6), the other house's cellar (6, 0.6), its landing (6, 7.5), its hall (6, 9).
  - C: start on the upper floor at (6, 5), then the platform, the ramp head, the ramp foot, the hall, outside (7, 14).
- Round 1, without the landing: route B stuck climbing the other house's down ramp for all 24 suit and house combinations, feet 11246 mm (heavy), 11339 mm (medium) and 11387 mm (light).
- Round 2: the heavy reached the landing at feet 11818 mm in 92 ticks.
- `gen_cave.py --check` passes. The loaded map has 1090 structures.
- On the probe trees, exactly the eight dummy-house cases fail. The 44 other test targets that depend on `//maps:ubd_cave` pass.
- Not established: the probe ran without CR-16's wedge change. The houses lie within 10 degrees of the axes, and CR-16's wedges within 30 degrees of the bisectors, so they do not meet.

### Blast radius

- No C++ header changes. `//maps:ubd_cave` has 70 reverse dependencies.
- Files: `gen_cave.py`, `ubd_cave.json`, the two test files (deletions; the tester adds cases).

### Derived data

The regenerated `maps/ubd_cave_source/ubd_cave.json`: in scope. The layer PNGs do not change (the houses are structures and regions only); the coder regenerates and commits whatever the generator writes. No snapshot, wire or kernel change.

## Acceptance criteria

- `python3 maps/ubd_cave_source/gen_cave.py --check` exits 0, and the committed JSON equals a fresh run.
- `gen_cave.py` carries the `Layout`, functions and Contract text above. No removed `Layout` name remains in the file, docstrings included.
- The eight dummy-house cases are gone. The tester's new cases (below) pass.
- Every test and `tools/merge_gate.sh` pass.

## Test contract

Tester. The house geometry is pinned in plan coordinates: the map test file and the sim test file each get a small `plan(wall_deg, sg, a_m, b_m, z)` helper that maps to world as Design "Plan coordinates" states. `ubd_cave_map_test.cc` (geometry) and `ubd_cave_walls_sim_test.cc` (walks) cover all eight houses (walls 0/90/180/270 degrees × side ±1).

Map test:
- Mirror: for sample plan points, the column at (a, b) on side +1 equals the column at (a, b) on side −1 (the map's mirror symmetry already covers walls).
- Each front door: the column at its middle is open from the floor for at least the heavy's height (2200 mm) plus margin, with solid on both sides of the 2 m span.
- The cellar column at plan (6, 0.5) is open from `cellar_floor_m` up to the floor level; at plan (6, −1) (under the wall, other side of the face) it is open over the same heights.
- The up-ramp head at plan (8, 1.5) has a solid top at the upper floor height (14500 ± 1 mm). The landing at (6, 7.0) has its top at the floor height (11500 ± 1 mm).
- Balcony at (6, 12): solid top at 14500 ± 1; the parapet at (6, 13.2) rises 1 m above it.
- Roof: the highest solid over plan (7, 5.15) is the ridge, 21820 ± 10 mm, and the cave ceiling there stands at least 2 m above it.
- `NothingStandsOverTheOuterFloorAlongsideTheWallAwayFromTheHouses` stays as is.

Sim test (the probe's walker, written fresh from the public sim headers, as the file's existing helpers do):
- Routes A, B and C above, for heavy, medium and light in all eight houses. Each leg is reached within 300 mm horizontally within 1500 ticks; the body is never inside a structure.
- A heavy dropped at plan (6, 0.5) lands on the cellar floor at 9000 ± 60 mm, grounded.
- Smoke: route B for the heavy through one wall end to end.
- Not tested: window spans, exact wall positions beyond the relations above, structure counts.

## Playtest steps

The held CR-5 MAP step's wording is replaced by (held in the runway, numbered at the branch end): `./play --host`, `/force map ubd_cave`, `bots 0`, 3D, 1280x720, heavy. Then:
1. Walk into a house through its front door, under the balcony.
2. Climb the straight ramp to the upper floor and walk the corridor out onto the balcony.
3. Go back down, take the down ramp into the cellar, follow the hallway under the wall, and climb the other house's down ramp.

Correct:
- every door and ramp is passable at a walk;
- the balcony rests on two pillars and has a waist-high parapet;
- the house's back is flat on the wall;
- a plain gable roof;
- the cellar is enclosed (no sky, no gap to the outside).

Wrong:
- snagging on a ramp's head or a door frame;
- a gap between house and wall;
- light into the cellar from outside.

This supersedes the held CR-5 step "Walk into a house by its door, drop through the floor hatch ...".

## Sequencing

After CR-16 (both edit `gen_cave.py` and `ubd_cave.json`; CR-16 is ready first).

1. Coder:
   - the `Layout` block, `walls_and_highway`'s passage, `houses`, `cellar_regions` and the Contract bullets;
   - regenerate and run `--check`;
   - delete the eight dummy-house cases named in Current state, with any test helper only they use.
   - The tree builds, and every test passes.
2. Tester: the test contract.

## Out of scope / follow-ups

- ISSUE 26-12-20-06 (openings do not read as openings) stays open. The floor hatches it names are gone; the orchestrator drops "and hatches" from its wording at merge.
- The heavy's route-A ramp-head leg ended with feet at 14873 mm, 373 mm over the platform, before the platform leg settled at 14500. It was not investigated: no route failed, and no buried tick appeared.

## Open questions

None.

## Ready checklist (planner)

- [x] Developer decisions recorded (F9), and the sketch's L-landing question answered by the probe.
- [x] Numbers from probe rounds 1 and 2; ramp angles recomputed (24.4° and 26.6°, both under the 60° walk limit); ridge recomputed (21.82 m).
- [x] Current state cited from `gen_cave.py` at 2f2e01233.
- [x] Every criterion holds for every suit and all eight houses (72 of 72 routes).
- [x] Derived data named; playtest absolute; the superseded held step named.
- [x] Not established: the combined tree with CR-16 (argued disjoint above).
