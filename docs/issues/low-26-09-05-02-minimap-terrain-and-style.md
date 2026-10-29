# Fix minimap terrain, aspect, structure contrast and heading

Area: hud/ui
Where: minimap terrain, ego marker; world/overview_terrain, render/hud.cpp drawMinimapElement, OverviewTerrain; minimap; minimap structure footprints, StructureStyle; map-select terrain shader (90 % greyscale constant); overview/overview.hpp; HUD-config minimap size

One unit of work: fix minimap terrain, aspect, structure contrast and heading. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **Minimap terrain is a blurred checkerboard and the white ego marker vanishes on bright patches**: Minimap terrain is a blurred checkerboard and the white ego marker vanishes on bright patches.
- [ ] (b) **Overview/minimap min-max normalisation crushes bimodal terrain**: On `tutorial` about 45 % of the 48x48 samples sit at -44..-39 m and the rest at +9..+23 m, so the first half of the course is near-white and the valley near-black in the minimap and the map-select preview (the right 45 % of the minimap is black). A percentile clip does not help; a rank/equalised mapping does but breaks `overview_terrain_test`'s min->0/max->255 contract across three consumers. Needs its own plan (contour/legend redesign of `world/overview_terrain`). Backlog candidate for the developer.
- [ ] (c) **In-play minimap letterboxes the 2:5 map into a square**: The in-play minimap letterboxes the 2:5 map into a square: two thirds black bars. Use a matching aspect.
- [ ] (d) **Minimap structure footprints depend on map StructureStyle fill**: Minimap structure footprints take the map's `StructureStyle` fill, so figure/ground depends on map authoring (dc: 3 px grey squares barely off the terrain; rolling_hills: saturated magenta lines under the viewer). Wanted: a fixed subdued contrast under the agents on every map. The flat overviews now draw each rim as the darkened fill, so a near-black fill (tutorial) has no visible edge and skatepark's grey ramps sit at the ground's value; a rim that contrasts with its fill would hold on dark terrain.
- [ ] (e) **Map-select terrain lost all hue; no longer matches the HUD minimap**: The map-select terrain lost all hue with the contour lines (90 % greyscale shader constant) and no longer matches the green/tan HUD minimap of the same map.
- [ ] (f) **Minimap remote heading uses velocity proxy instead of view_yaw**: The minimap's remote heading still uses the velocity proxy; switch to `view_yaw` (one-line change).
- [ ] (g) **Minimap stays 180 px at 1080p so glyphs are relatively half size**: The minimap stays 180 px at 1080p so every glyph is relatively half the size (HUD-config design). See also the absolute-pixel HUD item.
