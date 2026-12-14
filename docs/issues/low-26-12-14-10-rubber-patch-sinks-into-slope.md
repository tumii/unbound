# A rubber patch on a slope sinks half under the terrain

Area: render-3d
Where: `src/unbound/render/terrain_renderer.cpp` `TerrainRenderer::render` (rubber patch uniforms)

The rubber patch is drawn as a flat disc, so on a slope its uphill half lies under the terrain and from about raw 2500 only the near half-ellipse shows (video 09 `c2d_tp` raw 1000–3700, art critic).
Done when a patch on a slope shows as a whole disc on the ground, judged on a recapture of `c2d_tp`.
