# Pack shell look: no C-lip, shading streaks, dark on dark

Area: render-3d
Where: `src/unbound/animation/pack_shell.hpp` (cowls), `src/unbound/render/mount_mesh.hpp` `buildPackShellMesh`

Art review of the mesh-mode pack shell at 1280x720 (scene `pack_shell_a_views.sh`):
- [ ] (a) The cowls no longer read: with the cowls 2t off the orb centres and cut along every open cell, the mains hang on stalks below a plain rim, so the side view is a flat plank, not the C-shaped lip with half-sunk orbs the design asked for.
- [ ] (b) Faint radial (light, medium) and chevron (heavy) shading streaks across the flat shell faces, one grey level at the dark primary; they would read as crumpled facets under a brighter colour.
- [ ] (c) In the default dark primary the shell separates from the near-black undersuit only by a slightly lighter silhouette (shell about 21,27,37 vs 10,13,18); not yet checked under a bright body colour (the scene viewer's `--body-color` does not repaint the suit, issue 26-10-20-02).
Done when each item is fixed or accepted by the developer.
