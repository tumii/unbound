# Fix structure outline, thin-structure and grid style issues

Area: render-3d
Where: render3d structure pass, overview camera; render3d structure pass; structure outline union

Structure pass rendering. Done when each item below is fixed or decided.

- [ ] (a) [render3d structure pass, overview camera] In the map-select overview, structures thinner than about 5 m (the rolling_hills arc rails) rasterise into disconnected fragments: the grey fill drops out between samples and the crease outline turns the object into a dotted trail. Decks of 10 m and wider read fine. Fix with coverage in the overview camera (MSAA or a minimum-width pass), not a shader change in the structure pass. Done when a rolling_hills rail reads as a continuous object in the overview.
- [ ] (b) [render3d structure pass] Taste items for the structure style, to be judged in play: (1) the world x/y grid draws two families of arcs on cylindrical surfaces, overlapping into a chain-link pattern on the rolling_hills rails, the busiest element on the main traversal surface; (2) at a grazing angle a 0.6 m deck face is filled edge to edge by its own outlines; (3) walls carry vertical grid lines only, so a wall's height has no reference and a metre-aligned small box shows no line at all on its faces (the cost of dropping the z-lines; developer decision).
- [ ] (c) [structure outline union] Partial suppression along an edge is not expressible (an edge half covered keeps its whole line); arc shells as coplanar partners are not handled (a box meeting a pipe wall keeps its edges); outlines against terrain are untouched. Since a buried coplanar face no longer continues a crease, a third structure resting on one of an edge's three samples (midpoint or inset ends) brings back the whole seam line between two touching coplanar structures, including the uncovered part; not measured on the shipped maps.
- [ ] (d) [structure grid shader] At a grazing angle the grid on a face seen almost edge-on (the inner wall of the DC T2 flag tunnel from 25 m on its axis) breaks into vertical streaks.
