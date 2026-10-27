# Spawn zone glow: a brighter fill, not a halo

Area: render-3d
Where: `src/unbound/render/spawn_zone_renderer.cpp` (`usableZoneGlow`, `flatTopLight`), `src/unbound/render/spawn_zone_renderer.hpp` (`SpawnZoneRenderer::render` Doxygen)

One unit of work: the usable-zone glow on the map-select screen. Done when every item below is fixed or explicitly decided.

- [ ] (a) **No halo, near-grey zones turn white**: the glow is emissive added onto the fill itself, and bloom only comes from pixels above 1, so nothing reaches past the disc edge. The tutorial's near-grey zones (164,164,182 at glow 0) read pure white at glow 100 on light-grey structure tops (scene viewer `--map tutorial --menu map-select --glow-percent 100`). The plan asked for "a soft halo". A separate halo draw around usable zones is the likely fix; with glow off there is no always-on cue in 3D either (zone 164 on a 191 pillar top).
- [ ] (b) **Glow sized for a level fill only**: `usableZoneGlow` assumes an upward normal (`flatTopLight`), but zone fills take the terrain normals; on a slope facing the light a lower channel can pass 1 by about 8 % of its value. The header promises no lower channel clips. Weaken the Doxygen to level fills, or size the glow for ambient + full diffuse.
- [ ] (c) **Copied light direction**: `flatTopLight` repeats the shaders' key light `(0.4, 0.5, 0.75)` (also in `entity.frag`, `terrain.frag`, `structure.frag`); nothing catches a drift. One shared constant, or a "keep in sync" note in `entity.frag` naming this file.
