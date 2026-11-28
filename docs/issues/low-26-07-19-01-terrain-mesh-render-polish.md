# Terrain renderer culling, vertex waste, far edge and AA

Area: render-3d
Where: src/unbound/render/ TerrainRenderer::render; TerrainChunk; render/terrain_mesh.cpp; terrain rendering; renderer, maps

Terrain rendering and mesh quality in render3d. Done when each item below is fixed, measured-and-declined, or decided.

- [ ] (a) [src/unbound/render/ TerrainRenderer] No distance levels: every chunk in view is drawn at full detail. Add LOD (clipmaps/CDLOD) when maps grow further.
- [ ] (b) [render/terrain_mesh.cpp] Culled quads leave their vertices in the buffer (a few percent of a layer's vertex buffer on a map with a converging rim). Compacting needs a second pass; measure before bothering.
- [ ] (c) [terrain rendering] The terrain far edge is a hard notched sawtooth against the sky, with no haze.
- [ ] (d) [renderer, maps] No anti-aliasing; lateral map edges show void under structures ending at y = +-40 m (pre-existing). At 720p the skatepark canyon wall's orange grid turns into strong moire (`tools/scene_viewer/scenes/map_b_skatepark_canyon_rim.sh`, `rim_straight`), and the one-pixel orange lip seen from inside the canyon breaks into dashes where it runs nearly horizontal (`--map ubd_skatepark --camera free --camera-frame world --camera-at 129000,30000,42000 --look-at 129000,10000,48000 --at 100`).
- [ ] (e) [render/terrain_chunk_cull.cpp, terrain_renderer.cpp] Nits: `terrain_chunk_cull.cpp` includes `camera3d.hpp` (and depends on `:camera3d`) though `view_cull.hpp` already brings `Vec3`; the rewritten comment near `terrain_renderer.cpp` line 342 ("Four passes, one") is not re-wrapped; `camera3d` does not state which way yaw 0 faces.
