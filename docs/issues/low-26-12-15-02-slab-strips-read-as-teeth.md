# Slab strips: curved rims and ramps read as teeth and hatching

Area: maps (classic import)
Where: `maps/tools/interior_slabs.py` (`pool_slabs`, strip shape and `_merged`)

Faces that are neither rectangles nor simple tapers become `SLAB_STRIP_M` (0.5 m) strips, and every slab boundary draws an outline.
On `t2_riverdance` the parapet edges either side of the central tower's flag window are rows of small teeth, the tower's foot is a comb of thin vertical boxes (structures 1351-1362 and their team-2 twins 3086-3097), and two sloped pieces (left foot of the tower, upper-left of the flag window) show dense parallel outlines instead of one sloped face (scene viewer, world frame, `--camera-at 47385,449874,151227 --look-at 31973,525949,116227`).
The base carries many short outline fragments on arch jambs and the stacked lobe boxes; in competitive mode, with outlines in a player colour, this hides the large shapes. The flag-room floor shows a grid seam between two coplanar floor boxes under the stand, and the Scarabrae plinth slopes show faint banding.
Merging coplanar slabs across faces and coarser strips (the slab route's count reduction) is the intended fix.

Done when a curved rim reads as a few facets or one frustum, each ramp face as one outlined quad, and coplanar floors show one continuous grid.
