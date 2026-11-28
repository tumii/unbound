# Floating or buried structures and minimap terrain glitches

Area: maps/world
Where: rolling_hills terrain, dc bridge slab; maps/ubdev_rolling_hills_source; maps/t2_dangerous_crossing_source

Fix visible map glitches; done when each picture below is clean.

- [ ] (a) Pre-existing: rolling_hills' procedural terrain shows a repeating diamond lattice now that the contour lines no longer mask it; a dc bridge slab floats with a corner in the sky (`inplay_minimap_dc_1080`); a flat blue rectangle clips into the top-right corner behind the ping/fps text in first person.
- [ ] (b) The rolling_hills arc rails sink into the hillside. The burial is map authoring: raise the rails clear of the terrain.
- [ ] (c) A grey structure on `dangerous_crossing_t2` appears to float with sky showing under one corner (medium confidence; crop `f_slab.png`). Check and ground it.
