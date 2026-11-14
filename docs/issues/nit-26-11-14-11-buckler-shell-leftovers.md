# Buckler shell: stale wording and a dead parameter

Area: render, tools
Where: `src/unbound/render/buckler_flash.hpp` (2D alphas), `src/unbound/render/entity_visual_tuning.hpp` (2D dome alpha), `src/unbound/render/renderer.cpp` (`drawBucklerShell`), `tools/scene_viewer/scenes/buckler_b_dome.sh`

- (a) `buckler_flash.hpp` (two alphas) and `entity_visual_tuning.hpp` (the 2D dome alpha) still say "half disc"; the 2D shell is the half stadium.
- (b) `drawBucklerShell`'s `min_z_mm` has no caller that passes it any more (only the projector calls it).
- (c) One header comment line in `buckler_b_dome.sh` runs to about 113 characters against the ~100 of the rest.
- (d) The 3D shell is inflated about the capsule centre, so its bottom cap reaches about 130 mm below the feet and meets the ground in a curve; 2D clips at the feet. Harmless on flat ground; check on slopes (P-WPN-79).

Done when (a) to (c) are fixed and (d) is judged.
