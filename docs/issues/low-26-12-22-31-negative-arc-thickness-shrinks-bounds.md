# A concave arc with a negative thickness has bounds that are too low

Area: maps
Where: `src/unbound/world/structure_bounds.cpp` (`halfHeightMm`), `src/unbound/world/map_compile_lib.cpp` (the arc's `thickness_mm`)

The map parser refuses a negative `thickness_mm` on a bend but not on an arc. Containment, footprint and contacts treat it as 0, `halfHeightMm` adds it as it is, so the box is too short at the top and the bottom by that amount. The structure grid files the arc under that box, so a small query (a round, a rope leg) there can miss a pipe that it hits without the grid. By reading; no map in `maps/` has a negative thickness.
Done when the parser refuses it on an arc, or the bounds treat it as 0 like the rest, with a test.
