# PLAN-cave-revamp-wedge-sides: the hole wedges continue the hole's circle; softer foot; spawn zones to 120 m

Status: ready
Branch: feature/cave-revamp
Pair: normal
Backlog source: the developer's playtest note, 2026-12-21: "the wedge at the colored holes as an artifact (the slope down is fine, but the sides are not a smooth continuation but are less wide => fix it as a smooth continuation, if the wedge becomes broader overall, no issue; also minor: the slope may be a bit less steep at the bottom (slightly smoother transition between wall and floor)". Piece CR-16 of docs/plans/PLAN-RUNWAY-cave-revamp.md, decision F11. The developer chose the full outer quarter, with the spawn zones shrinking to 120 m.
Concept sources: none (map geometry).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Behind each coloured hole, the floor wedge's top line follows the hole's own circle over the hole's outer quarter. From there it curves smoothly (C1) out to the cave rim. Today the line leaves the circle at the bisector and runs inside the hole's flanks. The wedge's foot gets longer and softer. The spawn zones end at 120 m, so they stay clear of the wider foot.

## Scope

- In, in `maps/ubd_cave_source/gen_cave.py`:
  - `Layout`;
  - `wedge_line_m`, `floor_height` and `guard_failure`;
  - the module Contract's Wedges, Clearance and Spawn bullets;
  - the regenerated `ubd_cave.json` and layer PNGs;
  - the two map-test cases that pin the old numbers (the tester's).
- Out:
  - the sawtooth where the wedge meets the ceiling (ISSUE 26-12-21-08, the terrain mesh); its link stays above `wedge_line_m`;
  - the houses (CR-6);
  - any other map.

## Current state

Branch at 14ac46868, `gen_cave.py`:
- `Layout`: `spawn_r_out_m 129.0` (line 167); `wedge_flank_deg 30.0`, `wedge_run_m 6.0`, `wedge_tuck_m 0.0`, `wedge_seal_m 3.0`, `wedge_seal_deg 20.0` (lines 238-242); `hole_distance_m 112`, `hole_radius_m 28`, `rim_outer_m 184`.
- `wedge_line_m(lay, delta_deg)` (line 313): `r0 + (rim_outer_m - r0) * smoothstep(delta / wedge_flank_deg)`, with r0 = 140 m on the bisector. At δ 10 the line is about 143.5 m, where the hole's own edge lies at 130.4 m. So the wedge's flanks stand well behind the hole's sides: that is the "less wide" artifact.
- `floor_height` (line 322): the floor rises over `wedge_run_m` as `(1 - d / run) ** 2`.
- `guard_failure` (line 683) checks only the bisector's foot against `spawn_r_out_m`.
- `wedge_seal(lay, deg)` builds the solid crescent outside the hole's outer arc over ±`wedge_seal_deg`.
- Contract bullets (lines 39-52 and 56-57): Wedges, Clearance ("10 m at 145 m at least 10 degrees off every bisector") and Spawn.
- `src/unbound/world/ubd_cave_map_test.cc`:
  - `k_spawn_r_out = 129000.0` (line 234);
  - `OuterFloorIsOneAndAHalfMetresAboveThePlazaPastTheOuterLip` checks the band from `k_outer_lip + 50` to 132 m (line 166);
  - `CeilingClearsTheFloorBy20MetresAtTheHighway15At125And10At145OffTheWedges` (line 402) requires 10 m at 145 m from 10 degrees off.

## Design

Probe `probes/cave-revamp-13/` (BASE 14ac46868). Its sanity line reproduced today's line 140.0 m and foot 134.0 m on the bisector. There were no prober fixes. The probe's patch is this plan's generator change.

### Layout

- `wedge_run_m` 6.0 → 8.0.
- New `wedge_power: float = 3.0`, after `wedge_run_m`.
- New `wedge_arc_deg: float = 45.0`, after it.
- `wedge_seal_deg` 20.0 → 45.0.
- `spawn_r_out_m` 129.0 → 120.0.

### `wedge_line_m`

The body becomes the following, verbatim:

```python
    hd = lay.hole_distance_m
    rh = lay.hole_radius_m - lay.wedge_tuck_m
    q = math.radians(lay.wedge_arc_deg)
    r_e = math.hypot(hd + rh * math.cos(q), rh * math.sin(q))
    d_e = math.degrees(math.atan2(rh * math.sin(q), hd + rh * math.cos(q)))
    if delta_deg <= d_e:
        s = hd * math.sin(math.radians(delta_deg))
        return hd * math.cos(math.radians(delta_deg)) + math.sqrt(rh * rh - s * s)
    if delta_deg >= lay.wedge_flank_deg:
        return lay.rim_outer_m
    slope = -hd * math.sin(q) * r_e / (hd * math.cos(q) + rh) * math.pi / 180.0
    h = lay.wedge_flank_deg - d_e
    t = (delta_deg - d_e) / h
    return r_e + (lay.rim_outer_m - r_e) * t * t * (3.0 - 2.0 * t) + slope * h * t * (1.0 - t) ** 2
```

- Up to the end point E, the line is the circle of radius `hole_radius_m - wedge_tuck_m` about the hole's centre. E lies `wedge_arc_deg` around that circle from the hole's outward direction: δ_E = 8.54°, r_E = 133.28 m.
- Past E, a cubic Hermite curve starts at E with the circle's slope dr/dδ. It reaches `rim_outer_m` with zero slope at `wedge_flank_deg`. It stays at the rim beyond that.

Docstring: "Radius of the wedges' top line `delta_deg` off the nearest hole bisector. Up to `wedge_arc_deg` around the hole's centre from its outward direction, the line is the hole's circle, shrunk by `wedge_tuck_m`. Past that, a cubic curve leaves it with the circle's slope and reaches `rim_outer_m` flat at `wedge_flank_deg`, staying there beyond."

### `floor_height`

- The exponent becomes `lay.wedge_power`.
- The docstring's "(1 - d / run)^2" becomes "(1 - d / run)^`wedge_power`".

### `guard_failure`

The foot check becomes, verbatim:

```python
    if min(wedge_line_m(lay, 0.1 * i) for i in range(451)) - lay.wedge_run_m <= lay.spawn_r_out_m:
        return "wedge foot inside spawn_r_out_m"
```

The docstring says "a wedge foot inside the spawn zones at any bearing".

### Contract bullets

- Wedges, rewritten: "behind each hole the floor rises to the ceiling inward of `wedge_line_m`. The line follows the hole's circle, shrunk by `wedge_tuck_m`, over `wedge_arc_deg` either side of the hole's outward direction, then curves out with a continuous slope to `rim_outer_m` at `wedge_flank_deg` off the bisector. No floor sample inside a hole's circle reaches the ceiling, so the hole's rim is the roof's clean circular cut. A solid seal (`wedge_seal_m` wide at the bisector, tapering to nothing `wedge_seal_deg` off the hole's outward direction) fills the cave gap just outside each hole's outer edge. The wedge's foot, the line minus `wedge_run_m`, lies outside `spawn_r_out_m` at every bearing, so every spawn zone stays on the flat outer floor; the generator refuses to write otherwise. Over `wedge_run_m` the floor rises as (1 - d / run)^`wedge_power` of the ceiling's height above the plain floor." The bullet's last two sentences (outward of the line / bisectors) stay.
- Clearance: "10 m at 145 m at least 20 degrees off every bisector".
- Spawn: unchanged wording; the number comes from `Layout`.

### Measured (probe `cave-revamp-13`)

| δ off the bisector (°) | 0 | 5 | 8 | 10 | 11 | 12 | 15 | 20 | 25 | 30 |
|---|---|---|---|---|---|---|---|---|---|---|
| line (m) | 140.00 | 137.82 | 134.17 | 131.77 | 131.81 | 132.62 | 138.87 | 156.94 | 175.49 | 184.00 |
| hole edge (m) | 140.00 | 137.82 | 134.17 | 130.44 | 128.03 | 125.10 | – | – | – | – |

- The line never lies inside the hole's circle (0 samples in 0.1° steps).
- Smallest foot: 123.69 m at δ 10.4°, which is 3.69 m outside the new `spawn_r_out_m`.
- Floor on the bisector:
  - flat to 132 m;
  - 11.73 m at 134 m, 13.30 m at 136 m, 17.34 m at 138 m, 22.57 m at 139.5 m;
  - meets the ceiling at 140 m (24.80 m).
- Clearance (ceiling − floor):
  - at 120 m: at least 18.39 m at every bearing;
  - at 125 m: at least 17.13 m (at δ 10);
  - at 145 m: at least 10 m from δ 18° (10.49 m); 11.90 m at 35° and at 45°; 0 on the bisector (closed).
- Tests on the probe's tree:
  - `ubd_cave_map_test`: 55 of 57 pass. The two failing cases are the ones below; the slit, hole, seal and fade cases pass.
  - The other 45 test targets that depend on `//maps:ubd_cave` all pass.

### Blast radius

- No C++ header changes.
- `//maps:ubd_cave` has 70 reverse dependencies; all rebuild their map data.
- Files: `gen_cave.py`, `ubd_cave.json`, the layer PNGs it writes, and `ubd_cave_map_test.cc`.

### Derived data

The regenerated `maps/ubd_cave_source/ubd_cave.json` and the layer PNGs (`python3 maps/ubd_cave_source/gen_cave.py`): in scope. No snapshot, wire, kernel or STATUS version change.

## Acceptance criteria

- `python3 maps/ubd_cave_source/gen_cave.py --check` exits 0, and the committed outputs equal a fresh run.
- `gen_cave.py` carries the `Layout` values, functions and Contract text above.
- On the baked map, the floor stays flat out to at least 123 m at every bearing; this holds for every hole, since the map is mirror-symmetric.
- On the baked map, at every bearing within `wedge_arc_deg` around a hole's centre from its outward direction, the floor meets the ceiling within one baked cell of the hole's circle. The cave stays open inside the circle.
- Every test and `tools/merge_gate.sh` pass.

## Test contract

Tester, in `src/unbound/world/ubd_cave_map_test.cc`.

- `k_spawn_r_out` becomes 120000. `EightSpawnZones...` keeps its relations.
- `OuterFloorIsOneAndAHalfMetresAboveThePlazaPastTheOuterLip`: the band ends at 123 m, inside the smallest foot.
- `CeilingClearsTheFloor...At145OffTheWedges`: the 145 m ring requires 10 m from 20 degrees off the bisectors. Rename the case so its name still states the rule. The "closed within ±5° at 145 m" part stays.
- `BehindEachHoleTheFloorRisesAsAWedgeIntoTheCeiling`: its flat-floor loop runs from `k_spawn_r_out` to the bisector's foot, 132 m. Adapt the loop bounds so the loop is not empty.
- New: `TheWedgeFollowsEachHolesCircleOverItsOuterQuarter`:
  - for each hole, at angles −45, −30, −15, 0, 15, 30 and 45 degrees around the hole's centre from its outward direction:
    - the floor sampled 1.5 m inside the circle along the radius through that point is at least 1 m below the ceiling;
    - the floor 1.5 m outside it is within 1 mm of the ceiling.
  - 1.5 m spans the 1 m baked cell plus margin; the samples lie well within the 8 m run.
- New: `TheWedgeFootStaysOutsideTheSpawnZonesAtEveryBearing`: for every bearing in 1-degree steps, the floor at `k_spawn_r_out + 2000` is the outer floor within 1 mm.
- Unchanged and still passing: the slit, hole, seal, fade and spawn smoke cases.
- Not tested: the Hermite's coefficients, the exponent, any measured radius in the table above.

## Playtest steps

New, area MAP (held in the runway, numbered at the branch end): `./play --host`, `/force map ubd_cave`, `bots 0`, 3D, 1280x720.
- Ski the outer floor past the yellow hole at about 125 m from the centre.
- The rock behind the hole rises as one smooth wedge whose top edge continues the hole's round outline on both sides, with no step or notch, before it bends away into the cave's outer rim.
- Its foot runs out softly into the floor.
- No spawn point lies on the slope.

This supersedes nothing held. CR-11's P2' describes the tucked form; the orchestrator replaces it with this plan's numbers in the runway's measured facts.

## Sequencing

Not in parallel with CR-6 (both edit `gen_cave.py` and `ubd_cave.json`).

1. Coder: `Layout`, `wedge_line_m`, `floor_height`, `guard_failure`, the Contract bullets. Regenerate, and run `--check`. The tree builds. `ubd_cave_map_test` fails exactly the two cases named under Test contract; nothing else fails.
2. Tester: the test contract.

## Out of scope / follow-ups

- ISSUE 26-12-21-08 (sawtooth at the ceiling seam) stays open.

## Open questions

None.

## Ready checklist (planner)

- [x] Numbers from probe `cave-revamp-13`; the foot margin and clearances were recomputed from its rows, not from one example.
- [x] Current state cited from `gen_cave.py` and the map test on 14ac46868.
- [x] Probe sanity passed; no prober fixes.
- [x] Derived data named (the JSON and PNGs).
- [x] Every acceptance criterion covers all four holes, by mirror symmetry and the per-hole loops.
- [x] Playtest absolute; open questions empty.
