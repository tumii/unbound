# Pack shell has sub-cell features that the grid-alignment search hides

Area: render-3d, animation
Where: `src/unbound/render/mount_mesh.hpp` `buildPackShellMesh`; `src/unbound/animation/pack_shell.hpp`

The pack shell's distance function has features thinner than one 6 mm mesh cell (fins between carved cuts, the bridge between the medium's two main cavities, where heavy columns cross). At most grid alignments surface nets folds 10-90 triangles; `buildPackShellMesh` picks the first of nine alignments without a fold, which is the same criterion `suit_mesh_test` checks, so the test goes red only when all nine fold. The stow clearance margin is 0.17 mm at the cowl-spine fillet.
Done when the shell has a minimum feature size of about one cell (no folds at any alignment), and the stow margin has room.
