# Pack ridge look: shading streaks, dark on dark

Area: render-3d
Where: `src/unbound/render/pack_ridge.hpp` `buildPackRidgeMesh`

Art review of the mesh-mode pack ridge at 1280x720 (scene `pack_shell_a_views.sh`):
- [ ] (b) Faint radial (light, medium) and chevron (heavy) shading streaks across the flat shell faces, one grey level at the dark primary; they would read as crumpled facets under a brighter colour.
- [ ] (c) In the default dark primary the shell separates from the near-black undersuit only by a slightly lighter silhouette (shell about 21,27,37 vs 10,13,18); not yet checked under a bright body colour (the scene viewer's `--body-color` does not repaint the suit, issue 26-10-20-02).
Done when each item is fixed or accepted by the developer.
