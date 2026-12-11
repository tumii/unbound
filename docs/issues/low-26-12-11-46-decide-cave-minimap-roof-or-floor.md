# Decide: Should `ubd_cave`'s minimap show its roof or its cave floor?
Area: maps, presentation
Where: `maps/ubd_cave_source/ubd_cave.json` and `gen_cave.py` (`overview_layer`); `world/overview_surface.hpp` `overviewSurfaceHeight`

A player fighting inside `ubd_cave` sees a minimap of the roof: a light field with five dark shaft holes, none of the floor's relief they are moving over.
The minimap and map-select overview shade the manifest's `overview_layer`; `ubd_cave` names layer 2, its roof, while `ubd_stalactite` names its cave floor (layer 0) (docs/status/maps.md, "Layer keys"). The spawn fills and markers already sit on the cave floor. ISSUE 26-11-30-15 covers the floor's low contrast in the overview.
Options: (1) keep the roof; (2) set `overview_layer` to 0 as `ubd_stalactite` does, so the minimap shows the floor (recommended: the precedent on the other cave map, and the player plays on the floor).
