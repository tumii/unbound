# classic-ta-arx-ride: fix round 1 report

## Outcome

All five must-fix findings and all four nits from round 1 are fixed, `ta_arx_novena` is regenerated, and everything is committed. The full suite with smoke and all three gates pass. The ramp heights asked for are below: they show a 2.9 to 3.2 m step at each ramp's low end, which the in-trough shots do not show.

- Worktree: /ai/unbound/.claude/worktrees/agent-a8347e4f54b989b71
- Branch: worktree-agent-a8347e4f54b989b71

## Commits

On top of the tester's 7e74cfd and 15b72f9:

- 059e819 maps/tools: overlapping bend carve sectors, mm tolerance in bend_band, tight bends fail, review nits
- c0b9c95 maps: ta_arx_novena regenerated from /ai/unbound/generated/probe/ta-extract-5/data
  - Summary line: `buildings 2516 instances, boxes 4016, cylinders 0, troughs 21, bends 4, carves 317`.

## Fixes

1. Art-critic blocker, walls inside the bends (`ta_ride.bend_carves`):
   - Each internal sector edge now reaches past its neighbour by the angle CARVE_GROW_M / r_in. Neighbouring sectors overlap by 0.5 m along the inner rim, the same as the straight carves, and no two share an edge.
   - The edges at phi = 0 and phi = 90 are unchanged, so the 0.25 m overlap with the straights stays.
   - r_out is now computed per sector from its actual angular width, so every sector stays convex and counter-clockwise. The docstring is rewritten to match.
   - Ridge check on the new manifest: on every internal edge of all 4 bends, points along the edge and 1 mm either side, from r - 10 m to r + 10 m, each lie in at least 2 carve regions. No zero-width ridge is left.
   - I have not looked at the shots again. The bend shots (`bend_c3_steep`, `bend_c3_inside`) need re-shooting.
2. F1, bend_band tolerance: the inside-the-square test now uses CONTACT_MM (in mm) instead of SPLIT_EPS_M. A box edge less than 1 mm outside the square therefore counts as inside and gets cut. On Arx the box count is unchanged at 4016.
3. F2: the `classic_ta_maps_test` srcs now list `interior_solid.py` and `mesh_solid.py`.
4. F3:
   - `network_thickness` now raises ValueError ("bend radius ... is too tight") when a bend's radius is below 11 m + thickness + 0.01 m after the clamps. The conversion exits 2 instead of writing a bend that breaks the engine's precondition.
   - Its docstring now says what `cells` is: the set of occupied 1 m voxels (ix, iy, iz), ints, in our frame, as `surface_cells` returns them.
5. F6: README rule 7's "Viaduct" bullet now says triangles more than 1.5 m below the ride floor stay buildings (a 1 m shell plus 0.5 m, not the network thickness). For a half pipe that is its own fitted floor; for a pair it is the network's ride floor at that point.

## Nits

- F7: `ta_to_source` now takes `TROUGH_CARVE_GROW_M` and `TROUGH_CARVE_MARGIN_M` from `ta_ride.CARVE_GROW_M` and `CARVE_MARGIN_M`.
- F4b: the `_split_ranges` docstring now says a split must also lie at least CONTACT_MM below hi.
- F8: `bend_band` now says "the square's low corner".
- F9: no line in `ta_to_source.py` or `ta_ride.py` is over 100 columns now.

## Ramp heights (report only)

The height of each ramp's ride floor at its low end above the network trough surface at that point. Every low end lies on the network axis (lateral offset 0.00 m).

| Ramp centre (mm) | Slope | Height above network surface |
|---|---|---|
| (-7860, 0) | +0.152 | 2.947 m |
| (7860, 0) | -0.152 | 2.947 m |
| (-252620, 409600) | -0.152 | 2.937 m |
| (-268340, 409600) | +0.152 | 2.937 m |
| (252620, -409600) | +0.152 | 2.947 m |
| (268340, -409600) | -0.152 | 2.947 m |
| (35660, 409600) | +0.152 | 3.220 m |
| (-35660, -409600) | -0.152 | 3.175 m |

So the critic's figure of about 2.9 m holds: each ramp arc's floor starts about 3 m above the trough floor. The ramp is a thin concave shell 17.96 m long fitted to its own narrower mesh, so the step may only show as a shell edge, not a slab; that would fit the in-trough shots showing no slab. I have not seen it rendered. A playtest should say whether skiers catch on it.

## Tests I rewrote or deleted

None this round. The tester's `BendCarvesTest` checks convexity and coverage, not exact shared edges, and passes against the new sectors.

## Gates

- `tools/run_tests.sh --config=quiet`: exit 0 ("Executed 14 out of 806 tests: 806 tests pass." and smoke "2 tests pass.")
- `python3 scripts/unused_deps.py --check`: exit 0
- `scripts/dependency-graph.sh --check`: exit 0
- `python3 scripts/check_docs_refs.py --check`: exit 0

## Other maps and state

- `ta_raindance`, `ta_katabatic`, `ta_dangerous_crossing` and `ta_drydock` were not regenerated this round. They have no bends, and none of this round's changes touches the code they run.
- The manifest still meets criteria 2 to 6: 4 bends, a single chain with only the two expected ends open, no clearance violations, and the point-symmetry check passes.
- No background jobs are running. The worktree has an untracked `.vscode` folder that I did not create and left alone.
