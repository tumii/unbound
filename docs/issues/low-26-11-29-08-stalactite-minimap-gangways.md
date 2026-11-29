# ubd_stalactite minimap: gangways merge into the wall ring

Area: world/render (overview shade)
Where: `src/unbound/world/overview_terrain_build.hpp` (`buildOverviewTerrain`), `maps/ubd_stalactite_source/gen_stalactite.py`

At 48 overview cells (about 19 m per cell) the 10 m gangways at 275 m shade like the 310 m rock around them, so the bases' gangways read as part of the wall, not as a path. The level III bowls alias into a dark chequerboard. The red crystal markers cluster around the centre pool where the team-0 stand is drawn.

Done when the gangways read as a band distinct from the wall on the minimap at 720p (finer grid, different shade scale, or a terrain paint), or the developer accepts it.
