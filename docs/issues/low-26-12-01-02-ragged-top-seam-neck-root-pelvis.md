# Ragged ring/top seam fragments at the neck root and the pelvis top

Area: render-3d, suits
Where: `src/unbound/render/skin_plane.hpp` `skinFaceOf` (`k_skin_top_min_up`), applied to the smoothly curved yoke, chest and pelvis tops

Where a curved mail surface crosses the top limit, neighbouring triangles alternate between ring and flat mapping, leaving garbled pebble fragments (CORE) and dangling hex-line stubs and specks (MERC, most visible because the lines glow) at the yoke/chest neck root and on the pelvis top, on light and medium suits (`generated/sv/backside-leftovers-skin/r2_yoke_t1_light`, `r2_yoke_t3_light`, `r2_shb_t3_medium`). Sweeping the limit from 25° to 75° from upright finds no value that keeps these surfaces on one side; each fragment stays under about 25 px at 1 m.
Done when every pattern cell at those loci is whole and MERC lines end in junctions, or the developer accepts the look.
