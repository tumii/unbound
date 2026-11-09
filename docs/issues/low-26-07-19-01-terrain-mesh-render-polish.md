# Terrain renderer culling, vertex waste, far edge and AA

Area: render-3d
Where: src/unbound/render/ TerrainRenderer::render; TerrainChunk; render/terrain_mesh.cpp; terrain rendering; renderer, maps

Terrain rendering and mesh quality in render3d. Done when each item below is fixed, measured-and-declined, or decided.

- [ ] (a) [src/unbound/render/ TerrainRenderer::render; TerrainChunk] `TerrainRenderer::render()` draws every chunk unconditionally each frame. `TerrainChunk` already carries per-chunk horizontal bounds for frustum/distance culling: wire that first; add LOD (clipmaps/CDLOD) when maps grow further.
- [ ] (b) [render/terrain_mesh.cpp] Culled quads leave their vertices in the buffer (a few percent of a layer's vertex buffer on a map with a converging rim). Compacting needs a second pass; measure before bothering.
- [ ] (c) [terrain rendering] The terrain far edge is a hard notched sawtooth against the sky, with no haze.
- [ ] (d) [renderer, maps] No anti-aliasing; lateral map edges show void under structures ending at y = +-40 m (pre-existing). At 720p the skatepark canyon wall's orange grid turns into strong moire (`tools/scene_viewer/scenes/map_b_skatepark_canyon_rim.sh`, `rim_straight`), and the one-pixel orange lip seen from inside the canyon breaks into dashes where it runs nearly horizontal (`--map skatepark --camera free --camera-frame world --camera-at 129000,30000,42000 --look-at 129000,10000,48000 --at 100`).
