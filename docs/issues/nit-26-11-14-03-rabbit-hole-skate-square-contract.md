# Rabbit Hole's contract does not say where a skate square sits or what it is made of

Area: maps
Where: `maps/ubd_rabbit_hole_source/gen_rabbit_hole.py` (`halfpipe_square`, module docstring), `src/unbound/world/rabbit_hole_map_test.cc` (`EveryCellWithATunnelCornerLiesInsideOnePaint`)

The docstring says each skate square is `halfpipe_square(c, LIFT_M - 3)` and that its pit is built about (c ± 3, c ± 3), but never that c is the skate pad centre (±95, ±41) m, and `halfpipe_square` has no docstring: the 14 primitives per square (2 boxes, 4 frustums, 4 arcs, 4 bends) and their reach are readable only from the code, while the world tests identify a square as the 14 non-sphere primitives within 15 m of its pit centre. Separately, the test named `...LiesInsideOnePaint` checks that each tunnel cell lies inside the union of the paints (a cell where a cross paint meets the W-E paint is covered by both together), which is what the docstring states; the name says otherwise.
Done when the docstring states each square's centre and parts, and the test's name says "the paints".
