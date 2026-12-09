# Slice-wars map: featureless sight line, dark low-contrast grid, no play bounds

Area: maps/world
Where: slice-wars map layer

The duel sight line across the valley (spawn to spawn, 80 m) is a featureless olive plane with a straight horizon (add a landmark in view from the middle slice or contour lines that survive the grazing angle). The layer's authored grid (alpha 0.25 over a 0.5 olive fill) is the darkest, lowest-contrast surface and the only depth cue. The world ends in straight silhouettes 60 m from every spawn (no `play_bounds`).

Decided: add `play_bounds` just inside the terrain edge.
