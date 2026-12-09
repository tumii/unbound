# ubd_cave: map-select overview is a flat dark square

Severity: low. Area: maps, presentation.

With the ceiling cutaway, `ubd_cave`'s map-select view shows the cut floor correctly, but it reads as one flat dark grey square: only the two flag triangles stand out, the central wall bar is a faint line, and the terrain relief and the circular region footprints are barely distinguishable even when brightened. The floor palette is just as dark in game; the overview's no-shadow lighting removes what little contrast is left. Seen in the scene viewer at 1280x720 (`--menu map-select --map bazel-bin/maps/ubd_cave.map.ubd`); `ubd_stalactite`'s overview, by contrast, reads clearly.

Fix: lighten or add contrast to `ubd_cave`'s floor and wall styling in `maps/ubd_cave_source/gen_cave.py` (regenerate the source), or give the map-select overview a lighting floor for dark maps; judge by the same map-select shot showing relief, structures and footprints as distinct tones.
