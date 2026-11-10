# Void-span series (2026-11-10)

Next: D9, O5

Plans in order: `PLAN-void-span-walls`, `PLAN-void-span-render`, `PLAN-structure-carve-key`; then `planner-11-10` finishes the draft of `PLAN-tutorial-sw-carve` against `main`.

## Decisions (D)

- D1: void-span-walls: the plan's wall rule (rock overlap of more than 2 mm within the body's height) never held a cylinder 2 mm tall or less, so zero-height shockwave parts crossed a pit's rock laterally. Fixed in round 1 as a 2 mm step tolerance at the feet (`fb > z_bottom + min(2 mm, height)`). Side effect accepted by reviewer_high: a face thinner than 2 mm above the feet now also holds a tall body. The plan's Design formula is superseded by the code and its Doxygen.
- D2: STATUS was over its 45 KB cap before this series; I cut the stress-harness bandwidth figures and the `RecordDeltaMemo` sentence from the snapshot bullet to make room.
- D3: structure-carve-key was coded in parallel with void-span-render (disjoint files; the plan's Sequencing allows it). Both plans were judged by one art-critic batch shot from a throwaway preview checkout of both branches merged (`generated/preview-void`, an unreferenced commit, never merged).
- D4: structure-carve-key, art-critic blocker: a carve used the structure's bottom outline, so a frustum on a slope stood in a ring-shaped gap of up to 22 cm. The fix I briefed: frustum, tapered box and sphere carve with the smaller of their cross-sections at the lowest and highest terrain sample under the footprint, then the inset; box and wedge stay as they are.
- D5: void-span-render round 1: the T-junction at spared cells is fixed now; the styled-cap crease exception and the wall-height fallback are documented now; the latent styled-cap crease defect and the coinciding-layer hidden-face quirk near a pit become issue files after the merge.
- D6: structure-carve-key merges with the wedge's moat (the reviewer computes up to about 0.6 m along the ramp's low end; a wedge narrows with height like a tapered box, but the cross-section rule leaves it out). Carving it with the same rule would have been a third fix round, so the moat is filed as an issue, together with the inset message that blames carve_inset_mm when a cross-section vanishes, and the undocumented case where no sample under the outline is finite.
- D7: void-span-render round 2: the art critic found a one-pixel crack in the terrain near the tower's cut (two framings). The tester found off-lattice T-junctions on a circle pit, and the coder found segment-extension T-junctions. The fix is a watertight-mesh contract for span-cut cells and their neighbours.
- D8: tutorial-sw-carve merged with an art-critic blocker accepted: the flat hall floor one cell inside the north and east walls is shaded about 9 % darker, because terrain normals still lean toward the line samples the carve removed. The fix is in render code (per-sample normals beside a span cut), outside this map-only `Pair: low` plan; filed as issue 26-11-10-19 and named in P-MAP-51. Revert the merge if it should not ship before the render fix.

## Open points (O)

- O2: carve_slope's ramp (a ground_relative wedge on the slope) sits in a trench: the carve exposes dirt walls above its long sides, a trap for a skiing game. Decide whether the key should allow this or the map/author must avoid it; it matters for `PLAN-tutorial-sw-carve`.
- O4: decide whether the tutorial ships with the shading band (D8) or the render fix for issue 26-11-10-19 is planned first.
- O1: playtests P-MAP-49 and P-MAP-50 (carve_slope, editor carve keys) cover the whole series; `cp -f bazel-bin/maps/*.fpsmap maps/` first, since `./play`'s map copies are stale.
- O3: `.git/config.lock` (empty, read-only, since 2026-11-09 15:32) makes every `git config` write fail ("could not lock config file"); branch deletes still work. Remove it if it is not deliberate.

## Plans

### PLAN-void-span-walls

An open void (`k_void` with `k_z_span` or `k_layer_offset`) is a lateral wall only where rock stands outside it at the body's height; outside bodies are no longer pulled in. One fix round (the zero-height hole, a false sweep sentence) plus a header-only contract-gap round.
MERGED e586f09, 677 unit + 2 smoke.
Checklist: STATUS touched (world-volume bullet; snapshot bullet trimmed for the cap); issues unchanged (none filed or closed); PLAYTEST unchanged (no shipped map has an open void); KEYS unchanged; MAP unchanged (no header added, moved or deleted); plan deleted; worktree and branch removed; no journals.

### PLAN-void-span-render

A void z-span region draws as an open cut: terrain removed in its span and welded watertight around the cut, floor and ceiling drawn, walls only against rock outside (same column as the collision rule). Two fix rounds: T-junction at spared cells plus Doxygen, then a watertight weld after the art critic found a crack near the tower's cut (confirmed gone by my own r3 batch, not a further critic run).
MERGED caf88c7, 679 unit + 2 smoke.
Checklist: STATUS touched (maps bullet: void z-span loops, open cut); issues touched (filed 26-11-10-16 fan slivers, 26-11-10-17 styled cap creases; shaft T-junctions added to 26-11-09-12; coinciding layers near a pit added to 26-11-10-13; closed 26-10-26-16 by the coder); PLAYTEST via P-MAP-49; KEYS unchanged; MAP unchanged (no header added, moved or deleted); plan deleted; worktree and branch removed; no journals.

### PLAN-structure-carve-key

Structures take `carve_terrain`, `carve_bottom_mm`, `carve_inset_mm`; the bake appends a void z-span region per carving structure (tapered shapes carve their narrowest cross-section over the terrain), `ground_relative` stands on `topSurfaceHeight`; demo map `carve_slope`; editor support. Two fix rounds (BUILD nits plus a `--check` py_test; the art critic's tower-gap blocker); the wedge moat was accepted (D6).
MERGED f8cf6e0, 682 unit + 2 smoke.
Checklist: STATUS touched (maps bullet: carve key); issues touched (filed 26-11-10-18 wedge moat and footprint messages; item (a) of 26-07-31-04 ticked by the coder); PLAYTEST touched (P-MAP-49, P-MAP-50); KEYS unchanged; MAP unchanged; plan deleted; worktree and branch removed; no journals.

Then `planner-11-10` was asked to finish `PLAN-tutorial-sw-carve` against `f8cf6e0`, with the deviations above.

### PLAN-tutorial-sw-carve

The tutorial's SW building carves its site: the ground on the north and east wall lines keeps its natural height above the floor, and the roof box carves the site from the floor up. No fix round; the art critic's shading band was accepted as an issue (D8).
MERGED 1ad0e6a, 682 unit + 2 smoke.
Checklist: STATUS touched (maps bullet); issues touched (filed 26-11-10-19 with code link); PLAYTEST touched (P-MAP-51); KEYS unchanged; MAP unchanged (no header change); plan deleted; worktree and branch removed; no journals.

## Points of attention

- Pictures of two parallel plans can come from one throwaway preview checkout (`git merge-tree --write-tree` + `commit-tree` from the session, `git worktree add --detach` under `generated/`). Remove it before running `//...` on main: Bazel walks into its `bazel-*` symlinks and the gate fails to load.
- A conservative geometric rule fixed for some kinds (frustum, sphere, tapered box) should be checked against every kind with the same property in the same round: the wedge surfaced only in the re-review, past the round budget.
- The terrain-cut code has two T-junction classes that tests did not see until the art critic found a one-pixel crack; a T-junction counter over all emitted vertices belongs in the tester's matrix for any clip change.
- STATUS sits at its 45 KB cap; each merge now costs a trim elsewhere.
- A plan whose probe could not take pictures (the prober has no display) should name the shots the orchestrator takes and leave room for a render fix: the tutorial carve's only defect was visual and outside its file set.
