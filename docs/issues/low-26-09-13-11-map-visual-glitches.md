# Floating or buried structures and minimap terrain glitches

Area: maps/world
Where: rolling_hills terrain, dc bridge slab; maps/rolling_hills_source, crease outline pass; maps/t2_dangerous_crossing_source

Fix visible map glitches; done when each picture below is clean.

- [ ] (a) Pre-existing: rolling_hills' procedural terrain shows a repeating diamond lattice now that the contour lines no longer mask it; a dc bridge slab floats with a corner in the sky (`inplay_minimap_dc_1080`); a flat blue rectangle clips into the top-right corner behind the ping/fps text in first person.
- [ ] (b) The rolling_hills arc rails sink into the hillside; the crease outline traces the intersection as a dotted purple fringe with dark scalloped fragments that read like depth fighting a few metres from the player. The burial is map authoring; the conspicuous outline is a rendering side effect. Raise the rails clear of the terrain or suppress/soften the crease outline at structure-terrain intersections.
- [ ] (c) A grey structure on `dangerous_crossing_t2` appears to float with sky showing under one corner (medium confidence; crop `f_slab.png`). Check and ground it.
