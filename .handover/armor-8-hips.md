# armor-8 hips: the crinkled top of the first tasset chevron

The art critic's open item: the first tasset chevron looks crumpled and glitters where it crosses onto the hip ball (`generated/sv/armor-8-hips/r2x/close/medium/pelvis_profile`, `r2/views/*/side`).

## Cause, as understood (not verified by a dedicated measurement)

- Every grid point of the tasset is a `-x` cast onto the union `{P_v, B, T}`: the core pelvis box, the hip ball, the core thigh.
- The first chevron's upper rows hit three different surfaces:
  - the pelvis box's side face and its rounded vertical edges (rounding 45 on the medium);
  - the box's rounded bottom edge;
  - the ball's upper flank.
- From one grid point to the next the hit normal swings sharply at the crease where the ball comes out of the box, and on the ball's steep flank near the rear columns (`z` near `-0.7 hz`).
- The grid sits only `g_s` off the surface, so the plate copies those jumps.
- `buildShellPlate` triangles are hard-edged with per-point normals, so neighbouring facets catch the light differently. The result reads as crinkle and glitter.
- More rows do not help, and may make it worse: rows only 20 mm apart in drop sample the crease more densely.
- The rear-column dip (up to 3.3 mm on the medium, 4.8 mm on the heavy, inside `{P_v, B, T}` between grid points) comes from the same place. It is set by the column spacing over the ball's flank, not by the rows: halving the row gap to 10 mm did not change it.

## Cheapest fixes to try, in order

1. **A seam row at the pelvis edge.** Put one grid row exactly at the height where the cast first hits the ball, the pelvis' bottom-face height minus its rounding. Above it, seat rows on the pelvis only; below it, on the union. One crisp fold line replaces scattered small facets.
2. **Smooth the plate's grid normals across the crossing.** Average each grid point's hit normal with its row and column neighbours before offsetting, or offset along `-cast` (`+x`) instead of the hit normal for the tasset. The rows then stop zig-zagging between the box rounding and the ball. This is the smallest code change: one helper in `hipTasset`'s `seat_at`.
3. **Extra rows only below the pelvis edge.** Keep the three-row rule (row 0, lip band, lower edge) above the ball, and add the 20 mm rows only where the cast hits the ball or the thigh. This reduces facet count in the crinkled zone, but needs `seatedChevron` to take an explicit list of row drops.
4. **Narrow the tasset's depth share** (`k_tasset_half_depth_share` 0.7 to about 0.5). This keeps the rear columns off the ball's steep flank and also removes most of the rear-column dip. It is a design number, so it needs the developer's word.

Re-measure after any of these:
- the seat-between-points minimum (`minOutsideBetween` in `suit_mesh_test`; the heavy currently has 0.2 mm margin to the half-plate limit);
- the heavy's waist-column clearance;
- the vertex cap.
