# Slab faces: coplanar floors show a grid seam

Area: maps (classic import)
Where: `maps/tools/interior_slabs.py` (`pool_slabs`, `_merged`)

Every slab boundary draws an outline. On `t2_riverdance` the flag-room floor shows a grid seam between two coplanar floor boxes under the stand, and the base carries short outline fragments on arch jambs and the stacked lobe boxes; in competitive mode, with outlines in a player colour, this hides the large shapes.
Merging coplanar slabs across faces is the intended fix.

Done when coplanar floors show one continuous grid and a base reads as its large shapes with outlines on.
