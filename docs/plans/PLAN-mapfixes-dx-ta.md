# PLAN-mapfixes-dx-ta: dangerous_crossing_ta gets its own hand-edited source (authored bases, one-piece piers, flying-roof pagodas)

Status: ready
Pair: normal (one map source, but the coder filters about 800 voxel boxes out of a 12,500-line manifest by rule and writes 34 new structures, with tilted wedges and skewed tapered boxes; judged partly by look, so the art critic runs)
Backlog source: docs/backlog/mapfixes-dx-t2+ta.md (the TA half; the T2 half is PLAN-mapfixes-dx-t2)
Concept sources: none (map content)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The default `dangerous_crossing_ta` replaces the converter's voxel bases (294 boxes each), pier clutter and voxel huts with a few authored primitives:
- each base is a lower frustum, a box and a roof frustum, with corner buttresses, a plus-shaped tunnel, two wedge balconies and one roof tunnel down to the flag;
- each pier is one straight piece;
- the pagodas are T1/T2-style flying roofs over bevelled bases.

The classic `ta_dangerous_crossing` stays pure converter output (the developer's decision, as for T1 and T2).

## Scope

- In:
  - New source folder `maps/dangerous_crossing_ta_source/`. It holds a copy of `ta_dangerous_crossing.json` with `"refine": 2`, with the bases, piers and pagodas replaced as below.
  - `//maps:dangerous_crossing_ta_fpsmap_gen` bakes it.
  - A README "Hand-edited content" bullet.
- Out:
  - `maps/ta_dangerous_crossing_source/` is not touched.
  - No converter change.
  - The bridge deck and rails (19 pieces) are unchanged, including the existing 102 m gap at the map centre (x -51520 to 50880).
  - The base's second roof tier (the narrower stack above z 137 m) is folded into one roof frustum.
  - Colours.
  - Spawn zones and objectives are unchanged.

## Current state

- PLAN-mapfixes-dx-t1 has landed; PLAN-mapfixes-dx-t2 runs before this plan. Both use the pattern this plan copies:
  - an own source folder with `"refine"`;
  - the genrule;
  - the README bullet;
  - `ClassicPair::same_structures` in `src/unbound/world/classic_maps_test.cc`;
  - `src/unbound/world/dangerous_crossing_t1_test.cc` as the geometry-test model.
- `dangerous_crossing_ta_fpsmap_gen` (maps/BUILD.bazel, around line 210) runs `map_compile --refine 2` on `ta_dangerous_crossing_source/ta_dangerous_crossing.json`.
- `ta_dangerous_crossing.json` facts:
  - `cell_size_mm` 5120, one layer, no regions, `mirror: none`, `rotate_quarter_turns: 3` (manifest (x, y) → world (y, -x); probe dx-ta-1 confirmed it on the objectives), `play_bounds` present.
  - 815 structures: 813 boxes and 2 frustums. Every box has yaw 0, except the yaw-45 cap at index 576.
  - Heightmap `ta_dangerous_crossing_layer0.png` (403 KB); sky `skybox/ta_dangerous_crossing_sky.png`.
  - Flags at (347840, 56640, 116000) (team 1) and (-348480, 56640, 116000) (team 2): a mirror in x about x = -320. Team 2's base is the converter's mirror image of team 1's (`copy_base`).
  - Team 1 base, measured from 2 m slices of its boxes for this plan; it is a hollow 1 m voxel shell:
    - outer walls x 323680–371680 at z 84–90 m, narrowing to x 327680–367680 at z 112 m;
    - y walls vertical at y 40320 and 72320;
    - a box section z 112–126 m, x 329680–365680;
    - a roof stack z 126–152 m: x 333–363 m wide at z 127 m, 341–357 m at z 151 m; full y up to z 137 m, then y about 49–67 m;
    - flag floor at z 116 m;
    - inside, a plus of 9 m corridors, z 115–126 m: along y at x 343.7–352.7 m, open through both y walls; along x at y 52.3–61.3 m, ending in coves at x 332.7 and 362.7 m;
    - balconies 10 m wide (x 343.7–353.7 m), 5 m deep, at both y-arm mouths: top at z 116 m, voxel underside stepping down to about z 100 m at the wall;
    - corner boxes stick 1 m out of the lower walls, for example index 448 at x 323680–325680, y 39320–43320;
    - the roof is a closed voxel clutter with no exit.
  - Bridge:
    - Deck and rails: indices 279–281, 302–304, 321–326, 346–348, 446, 447, 699 and 700. The deck runs along x at y 36965–55980, top z 75000, underside at z 72000 with y 38565–54480 at the bottom.
    - Four piers of 20, 16, 19 and 20 boxes: indices 282–301, 305–320, 327–345 and 349–368. Their x spans are -250820..-240320, -100363..-90320, 89680..99723 and 239680..250180, with y 39320–54320 and z 47000–72000.
  - Pagodas, voxel huts with a round frustum roof:
    - W: indices 0–6 (a stepped round base centred at (-450320, 204320)) and 220–278, including frustum 235 (r 6887 → 6392, z 153000–157614).
    - E: indices 36–42 (centred at (449680, 204320)) and 562–621, including frustum 574 and the cap 576.
    - Both have their floor top at z 150000 (solid at z 149.5 m, ring walls from 150.5 m).
- `classic_maps_test.cc`: `ClassicTaTwinBaseTest` and `ClassicTaFlagWalkTest` instantiate only the classic `ta_dangerous_crossing` or other maps, so they are unaffected. `ClassicPairTest` has `{dangerous_crossing_ta, ta_dangerous_crossing, 2}`.
- Wedge (`unbound/structure/structure_primitive.hpp`): the top face slopes from -half_z at local -x to +half_z at local +x. Box/wedge `roll_deg` turns about local x before yaw (`maps/tools/README.md`, `map_compile_lib.hpp` pitch/roll grammar). A tilted wedge needs every half extent > 0 and cannot carve or be cut.
- Box `top_inset_mm` = [neg_x, pos_x, neg_y, pos_y]. The section at height fraction t is min_x = -hx + t·neg_x, max_x = hx - t·pos_x (`world/box_section.hpp`), so opposite insets (a, -a) shift the section by a, giving a skewed box.

## Design

### Files

- `maps/dangerous_crossing_ta_source/dangerous_crossing_ta_layer0.png`: byte copy of `ta_dangerous_crossing_layer0.png`.
- `maps/dangerous_crossing_ta_source/skybox/dangerous_crossing_ta_sky.png`: byte copy of `ta_dangerous_crossing_sky.png`.
- `maps/dangerous_crossing_ta_source/dangerous_crossing_ta.json`: copy of the classic manifest with these changes:
  - `"name": "dangerous_crossing_ta"`;
  - `"heightmap": "dangerous_crossing_ta_layer0.png"`;
  - `"equirect": "skybox/dangerous_crossing_ta_sky.png"`;
  - a new top-level `"refine": 2`;
  - `structures` = the 19 kept bridge pieces in their original order, followed by the 34 new structures below in the listed order.
  - Everything else is verbatim.
- `maps/BUILD.bazel`: `dangerous_crossing_ta_fpsmap_gen` reads `glob(["dangerous_crossing_ta_source/**"])` and bakes `dangerous_crossing_ta_source/dangerous_crossing_ta.json` without `--refine`. The comments list it with the other hand-edited defaults.
- `maps/tools/README.md` "Hand-edited content", new bullet: "`dangerous_crossing_ta` has its own source, `maps/dangerous_crossing_ta_source/`: the `ta_dangerous_crossing` conversion's bridge deck with each base as a lower frustum, a box and a roof frustum with corner buttresses, a plus-shaped tunnel, two wedge balconies and a roof tunnel to the flag, each pier as one box, and the pagodas as a square roof over a 45° bevelled base. A re-conversion of `ta_dangerous_crossing` does not reach it."
- The coder may build the JSON with a throwaway script; it is not committed. The committed source is the JSON.

### Deleted (796 structures; 815 - 796 = 19 kept)

The rules apply in the classic manifest frame:

- Base 1: every structure with centre x in (318000, 380000), centre y in (33000, 80000) and bottom z (centre z - half z) ≥ 76000. That is 294 structures.
- Base 2: the same with centre x in (-380000, -318000). That is 294 structures.
- Pagoda W: every structure with centre x in (-470000, -430000) and y in (185000, 225000). That is 66 structures, indices 0–6 and 220–278.
- Pagoda E: centre x in (430000, 470000), same y range. That is 67 structures, indices 36–42 and 562–621.
- Piers: indices 282–301, 305–320, 327–345 and 349–368. That is 75 structures.
- Kept: 279, 280, 281, 302, 303, 304, 321, 322, 323, 324, 325, 326, 346, 347, 348, 446, 447, 699 and 700.

### New structures (manifest frame; all `"ground_relative": false`)

Base 1 is centred at X = 347680, Y = 56320. Base 2 is identical at X = -348320 (the mirror of 347680 about x = -320), with every listed x offset unchanged. The geometry is symmetric in x, so no yaw or inset flips are needed, except where a corner's own sign is given.

The numbers come from the measured shell, rounded to the voxel walls:

1. Lower frustum F: box, centre (X, Y, 98000), half (24000, 16000, 14000), `top_inset_mm` [4000, 4000, 0, 0].
   - It spans z 84000–112000. The x faces slope from half 24000 to 20000; the y faces are vertical.
   - It is solid: the flag floor is in B.
2. Box B: box, centre (X, Y, 119000), half (18000, 16000, 7000), z 112000–126000. Its cuts (host-local) are:
   - y arm `{"center_mm": [0, 0, 1000], "half_mm": [4500, 17000, 4000]}`: x ±4500, z 116000–124000, open through both y faces.
   - x arm `{"center_mm": [0, 0, 1000], "half_mm": [15000, 4500, 4000]}`: y ±4500, ending 3 m inside the x faces. These are the coves, as today.
   - shaft `{"center_mm": [0, 0, 6000], "half_mm": [4500, 4500, 1000]}`: z 124000–126000 over the plus centre.
3. Roof frustum R: box, centre (X, Y, 139000), half (15000, 16000, 13000), `top_inset_mm` [7000, 7000, 7000, 7000].
   - It spans z 126000–152000, top half (8000, 9000). Its cut is the roof tunnel `{"center_mm": [0, 0, -10000], "half_mm": [4500, 17000, 3000]}`: x ±4500, z 126000–132000, open through both y faces.
   - The roof tunnel floor is B's top, with the shaft as a full-width opening. The route from the roof tunnel to the flag is 10 m down.
   - Cut-rule check:
     - The x planes ±4500 lie inside R at both ends of every band: half x is 13385 at z 132000 and 8000 at the top.
     - The y planes ±17000 lie outside R's and B's 16000, so they are unused.
     - B is untapered.
4. and 5. Balconies, two `wedge`s, half (2500, 5000, 8000), `roll_deg` 180:
   - front: centre (X, 37820, 108000), `yaw_deg` 90;
   - back: centre (X, 74820, 108000), `yaw_deg` -90.
   - The roll turns the ramp over: a flat top at z 116000 (the arm floor), 10 m wide (x ±5000) and 5 m deep from the wall face (y 35320–40320 and 72320–77320).
   - The underside rises from z 100000 at the wall to the top at the outer edge, so the solid thickness at distance a from the wall is 16000 · (1 - a/5000).
   - The thick end (local +x) faces the wall: yaw 90 points local +x to world +y.
6. to 9. Lower buttresses, at each corner (sx, sy) ∈ {±1}²: box, centre (X + sx·24000, Y + sy·16000, 98000), half (1060.66, 1060.66, 14000), `yaw_deg` 45.
   - `top_inset_mm` = [a, -a, b, -b] with a = -sx·2828.427 and b = sx·2828.427.
   - The diamond section (half-diagonal 1500, about 2.1 m thick) is centred on F's corner edge at the bottom, and the skew follows the edge 4000 inward in x over its height.
   - Corner by corner:
     - (-1, -1): [2828.427, -2828.427, -2828.427, 2828.427];
     - (-1, +1): the same;
     - (+1, -1): [-2828.427, 2828.427, 2828.427, -2828.427];
     - (+1, +1): the same.
10. to 13. Roof buttresses, at each corner: box, centre (X + sx·15000, Y + sy·16000, 139000), half (1060.66, 1060.66, 13000), `yaw_deg` 45, following R's edge 7000 inward in x and y:
    - (-1, -1): [9899.495, -9899.495, 0, 0];
    - (-1, +1): [0, 0, -9899.495, 9899.495];
    - (+1, -1): [0, 0, 9899.495, -9899.495];
    - (+1, +1): [-9899.495, 9899.495, 0, 0].

Order: F, B, R, front balcony, back balcony, the four lower buttresses in the corner order above, then the four roof buttresses, for base 1. Then the same 13 for base 2. Then the pagodas and the piers.

- The step from F's top (half x 20000) to B (18000) and from B to R (15000) are the developer's "frustum with a box on top and the roof frustum on top". The y faces of F, B and R's bottom are flush at 16000.
- The buttresses stand clear of every opening: the arm and roof-tunnel mouths are at |x - X| ≤ 4500, the balconies at ≤ 5000, the corners at ≥ 15000.

**Pagodas** (W at (-450320, 204320), E at (449680, 204320), yaw 0; four structures):

- Roof: box, centre (cx, cy, 158300), half (6900, 6900, 2300), `top_inset_mm` [2760, 2760, 2760, 2760].
  - It is square like T1/T2's (the developer's choice), sized from the round roof's bottom radius (6887 / 6930 → 6900).
  - The top is 0.6 of the bottom, T1's proportion.
  - It spans z 156000–160600. The clearance is 6000 above the floor, T2's; today's TA hut has 3000. The roof is lifted by 3000 so it reads as a flying roof.
- Base: box, centre (cx, cy, 148500), half (9900, 9900, 1500), `top_inset_mm` [3000, 3000, 3000, 3000]. The top half is 6900 at z 150000 (today's floor), with a 45° bevel to half 9900 at z 147000.
- Depth 3000 comes from probe dx-ta-1, rule "smallest whole metre with terrain ≥ bevel bottom + 250 on the bottom outline": margin 741 (W) and 727 (E) at k = 3, with -38 and -91 at k = 2.
- The terrain under both huts is flat at about 148.3 m, so the platform stands about 1.7 m clear and its bevel meets the ground all round.

**Piers** (four boxes, half (1500, 7500, (72000 - z_bot)/2), centre y 46820, top at the deck underside z 72000):

| x centre (cluster midpoint) | z_bot | centre z |
|---|---|---|
| -245570 | 48000 | 60000 |
| -95341 | 49000 | 60500 |
| 94701 | 49000 | 60500 |
| 244930 | 47000 | 59500 |

- z_bot is the dx-ta-1 `PIER` terrain minimum less 1000, rounded down to a whole metre. The minimums are 49191, 50462, 50781 and 48770.
- Pier y 39320–54320 lies inside the deck underside's y 38565–54480.

**Probe dx-ta-1** (`generated/probe/dx-ta-1/`, BASE af1b76a2) on `dangerous_crossing_ta`:
- The base bottom outline terrain is ≥ 89758 / 89877, against the bottom z 84000, so the base is buried all round.
- The terrain under the balconies is ≤ 92859, below the underside's lowest point, 100000.

Structure count: 19 + 26 + 4 + 4 = 53 authored structures.

### Public API sketch

There is no code API change. The tester's contract is the baked `maps/dangerous_crossing_ta.fpsmap` with `structureContainsPoint` over `map.structures`. Frames:

- World = manifest turned by `rotate_quarter_turns` 3: manifest (x, y) → world (y, -x), z unchanged. All offsets below are manifest-frame (u along manifest x, v along manifest y) from the named centre.
- Bases: centre (X, 56320), X = 347680 (team 1), -348320 (team 2). Flag floor z_f = 116000.
  - F: z 84000–112000, hxF(z) = 24000 - 4000 t (t over F's height), hyF = 16000.
  - B: z 112000–126000, half (18000, 16000).
  - R: z 126000–152000, hxR(z) = 15000 - 7000 t, hyR(z) = 16000 - 7000 t.
  - Arms: |u| ≤ 4500 (all v) and |v| ≤ 4500 (|u| ≤ 15000), z 116000–124000.
  - Shaft: |u|, |v| ≤ 4500, z 124000–126000.
  - Roof tunnel: |u| ≤ 4500, z 126000–132000.
  - Balconies: |u| ≤ 5000, v from ±16000 to ±21000, top z 116000, underside z = 100000 + 16000 · a/5000 at distance a from the wall.
  - Buttresses: the diamond |du| + |dv| ≤ 1500 about F's and R's corner edges.
- Pagodas: centre (cx, 204320), cx = -450320 (W) and 449680 (E). Base top z_b = 150000, half 6900, bevel depth 3000. Roof underside z_r = 156000.
- Piers: x centres -245570, -95341, 94701 and 244930; y 46820 ± 7500; x ± 1500; from z_bot (table) to 72000.

### Blast radius

- No header changes.
- `//maps:dangerous_crossing_ta.fpsmap` is data for the same tests as the other defaults.
- Files:
  - 3 new: JSON, PNG copy, sky copy;
  - 2 edited by the coder: `maps/BUILD.bazel`, `maps/tools/README.md`;
  - 2 for the tester.
- About 60 coder turns.

### Derived data

- The baked `.fpsmap` is a build product.
- `ta_dangerous_crossing.fpsmap` is unchanged.
- In `ClassicPairTest`, terrain, objectives and spawns stay equal; structures do not.
- The orchestrator updates `docs/status/maps.md` (defaults with their own source: t1, t2, ta) on landing.

## Acceptance criteria

- `maps/dangerous_crossing_ta_source/` holds the JSON, `dangerous_crossing_ta_layer0.png` and `skybox/dangerous_crossing_ta_sky.png`. Both image files are byte-identical to the classic's.
- `maps/ta_dangerous_crossing_source/` is unchanged.
- The manifest has `"refine": 2`, `"name": "dangerous_crossing_ta"` and 53 structures.
  - The first 19 are byte-equal to the classic's kept indices, in order.
  - Spawn zones, objectives, layers (except the heightmap name), `play_bounds`, skybox (except the equirect path) and `rotate_quarter_turns` equal the classic's.
- The 34 new structures match the Design's kinds, centres, halves, yaws, rolls, insets and cuts.
- The genrule reads only `dangerous_crossing_ta_source/**` and passes no `--refine`. The README bullet is present.
- `bazel build //maps:all` succeeds. `tools/run_tests.sh` passes, including `ClassicFlagReachTest/dangerous_crossing_ta`, the adjusted `ClassicPairTest` and the new geometry test.
- `python3 scripts/check_docs_refs.py --check` passes.

## Test contract

The tester adjusts `classic_maps_test.cc` (the `dangerous_crossing_ta` pair gets `same_structures` false, and the suite comment names the three defaults). They also add `src/unbound/world/dangerous_crossing_ta_test.cc`, modelled on `dangerous_crossing_t1_test`, with data `//maps:dangerous_crossing_ta_fpsmap`.

Points are given as (u, v, z) in the frames above, then turned to world. "Open" means no structure contains the point; "solid" means one does.

1. Plus tunnels, for each base:
   - Open for u ∈ {-4, 0, +4} m, v from -16.5 to +16.5 m in 0.5 m steps, z ∈ {116.5, 123.5} m.
   - Open for v ∈ {-4, 0, +4} m, u from -14.5 to +14.5 m in 0.5 m steps, same z.
   - Solid at:
     - (±15.5 m, 0, 120 m) — the cove ends;
     - (u, 0, 115.9 m) for |u| ≤ 14 m — the floor;
     - (±10, ±10, 120 m) — between the arms.
2. Shaft and roof tunnel, for each base:
   - Open at (0, 0, z) for z from 116.5 to 131.5 m in 0.5 m steps.
   - Open for u ∈ {-4, 0, +4} m, v from -16.5 to +16.5 m in 0.5 m steps, z ∈ {126.5, 131.5} m.
   - Solid at (0, ±6 m, 125.9 m) — the roof tunnel floor beside the shaft.
   - Solid at (0, 0, 132.5 m) — above the tunnel.
   - Open at (0, 0, 152.5 m).
3. Faces, for each base, z in 1 m steps over each piece's height, 0.5 m inside its ends:
   - F: solid at (±(hxF - 0.1 m), 0, z) and open at (±(hxF + 0.1 m), 0, z).
   - B: solid at (±17.9 m, 0, z) and open at (±18.1 m, 0, z).
   - R: solid at (±(hxR - 0.1 m), 0, z) and open at (±(hxR + 0.1 m), 0, z).
   - y faces of F and B: solid at (±8 m, ±15.9 m, z) and open at (±8 m, ±16.1 m, z), for z from 84.5 to 125.5 m.
   - y faces of R: solid at (±4.8 m, ±(hyR - 0.1 m), z) and open at (±4.8 m, ±(hyR + 0.1 m), z). The point |u| = 4.8 m lies outside the roof tunnel and inside the top half x of 8 m.
4. Balconies, for each base, front and back:
   - Solid at (0, ±16.5 m, 115.9 m) and (±4.5 m, ±20.5 m, 115.9 m).
   - Open at (0, ±21.5 m, 115.9 m) and (0, ±18 m, 116.1 m).
   - For a ∈ {1, 2.5, 4} m: solid at (0, ±(16 m + a), underside(a) + 0.1 m) and open at (0, ±(16 m + a), underside(a) - 0.1 m).
5. Buttresses, for each base and corner:
   - Solid at (sx·(hxF(z) + 0.5 m), sy·16.5 m, z) for z from 85 to 111 m in 2 m steps; open at (sx·(hxF(z) + 1.0 m), sy·17.0 m, z).
   - Solid at (sx·(hxR(z) + 0.5 m), sy·(hyR(z) + 0.5 m), z) for z from 127 to 151 m in 2 m steps; open at (sx·(hxR(z) + 1.0 m), sy·(hyR(z) + 1.0 m), z).
6. Pagodas, for each pagoda:
   - Open at (u, v, z) for u, v ∈ {-6, 0, +6} m, z from z_b + 0.25 m to z_r - 0.25 m in 0.5 m steps.
   - Solid at (0, 0, z_r + 0.5 m) and at (±6.5 m, 0, z_b - 0.1 m) and (0, ±6.5 m, z_b - 0.1 m).
   - For s ∈ {0.25, 2.75} m at the four side midpoints (local (±(6.9 m + s), 0) and (0, ±(6.9 m + s))): solid at z_b - s - 0.1 m and open at z_b - s + 0.1 m.
7. Piers, for each pier:
   - Solid at (x_p, 46.82 m, z) for z from z_bot + 0.5 m to 71.5 m in 1 m steps.
   - Open at (x_p ± 6 m, 46.82 m, 60 m) — no struts beside the pier.
   - Solid at (x_p, 46.82 m, 73.5 m) — the deck is kept.
8. Smoke: `ClassicFlagReachTest/dangerous_crossing_ta` still passes.

Do not test the literal halves or insets, the post-bake structure count, or colours.

## Playtest steps

P-MAP-86 Dangerous Crossing TA bases, piers and pagodas. First `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`, then `./play --host`, `/force map dangerous_crossing_ta`, `bots 0`, 3D at 1280x720, light suit, then heavy.

1. Fly round each base:
   - Correct: a clean lower frustum, a box, a roof frustum, a buttress fin along each of the eight corner edges, a single wedge balcony centred on each long face, and the roof tunnel mouths centred in the roof's long faces.
   - Wrong: voxel stair-steps, leftover clutter, or a buttress blocking an opening.
2. Walk the plus from the flag:
   - Correct: out both ways along y onto the balconies, and both ways along x into the closed coves.
3. Enter the roof tunnel, drop the 10 m onto the flag, grab it and jet out the roof tunnel, light and heavy.
4. Fly under the bridge:
   - Correct: four single straight piers from the ground to the deck.
5. Visit both pagodas:
   - Correct: a square roof floating 6 m over a bevelled platform whose 45° edges meet the ground.
   - Compare with the T1 and T2 pagodas: same style.

## Sequencing

1. Create `maps/dangerous_crossing_ta_source/` (images and JSON built by the deletion rules plus the new structures). Switch the genrule and its comments. Run `bazel build //maps:all`.
   - After this step only `ClassicPairTest.StructuresMatchInPlanAndSize/dangerous_crossing_ta` fails, until the tester's change.
2. Add the README bullet.
3. Tester: `classic_maps_test.cc` and `dangerous_crossing_ta_test.cc`.

It runs after PLAN-mapfixes-dx-t2, because both touch `maps/BUILD.bazel`, `maps/tools/README.md` and `classic_maps_test.cc`.

## Open questions

None.

## Ready checklist (planner)

- [x] No code API; the map contract is stated.
- [x] Every number has a source: the measured shell, the cluster extents, the flags, or probe dx-ta-1 (BASE af1b76a2, sanity passed).
  - Recomputed: cut planes, buttress skews (a corner's top shift turned back to world equals the edge's inward run), balcony orientation from the wedge rule and the roll, pier heights, and the count 53.
- [x] Current-state claims are cited from the manifest, the BUILD file, the README and the test files read for this plan.
- [x] Terrain premises (base burial, balcony clearance, piers, bevel depths) carry probe dx-ta-1.
- [x] P-MAP-86 is free. No scene shots. No "with tests" in coder steps.
- [x] No new dependency edge. No shared header. The plan fits the size limits.
- [x] Simulation invariants untouched.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
