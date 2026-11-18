# Spawn zone tint leftovers

Severity: low
Area: render-3d

The map-select spawn zones multiply the overview by `spawnZoneTint` and carry a 1 px outline in `spawnZoneOutlineColor` (`render/visuals.hpp`). Art critic findings on the merged picture (`generated/sv/spawn-zone-tint/`):

- [ ] (a) The foreign outline is a fixed mid-tone (about 168,157,132) that vanishes on bright ground: skatepark's corner hills, slice_valley's bright hill disc. Serving outlines read everywhere.
- [ ] (b) Legibility follows the effect colour's brightness: a dark effect over dark ground goes near black (tutorial corner disc on its pad, about 65,10,15; serving teal over katabatic's valley about 15,50,45), a pale or white effect leaves only the outline. Relevant to colour overrides.
- [ ] (c) Outline pixels: some rectangle corners miss their corner pixel (rabbit_hole, katabatic_t2), circles carry a 1 px nub at one pole (slice_valley), outlines sit 1 px outside the map border where a zone touches it. Invisible at 1x.
