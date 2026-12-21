# The cave minimap's four wall bars run across the bowl to the centre mark

Area: HUD (minimap), maps (ubd_cave)
Where: `src/unbound/overview/overview_structure_levels.cpp` `buildOverviewStructureLevels` (each wall box is one footprint quad on level 0)

With the bend's bounding square gone, the four axis walls of `ubd_cave` draw as full bars across the crater bowl and nearly touch the centre mark (the east bar leaves a 1 px gap, the west bar touches). In the world their inner ends are arches overhead from the bowl's edge into the ceiling, and players pass under them; on the minimap they read as four walls cutting the bowl into quadrants. Shots: `generated/sv/cave-minimap/r2/floor/100.png` (scene script `generated/sv/cave-minimap/shots.sh`). Done when the bars end at the bowl's edge, or draw lighter or thinner where a player can pass beneath them.
