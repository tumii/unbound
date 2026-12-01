# DEEP heavy: the anvil-top block's step edge cuts the flat-mapped scales

Area: render-3d, suits
Where: `src/unbound/render/suit_mesh.cpp` `buildSuitMeshes`, the DEEP pack slot's `planeMapSkin` with the anvil box

The flat top mapping paints one continuous scale sheet across the raised block behind the neck and the lower anvil top around it. Seen from above-behind, the block's step edge cuts scales mid-scale, and its sloped flanks show the pattern faded as pale smears (`generated/sv/backside-leftovers-skin/r2_t2_empty_top`, saddle around x 776-1098, y 396-458; visible at 720p in `r2_t2_empty_top720`). `k_skin_top_min_up` does not move it: it is a height step under a plan-projected pattern, not a class boundary.
Done when the rows restart at the step with a lapped edge, or the step wall reads as a plain dark ledge under the mail.
