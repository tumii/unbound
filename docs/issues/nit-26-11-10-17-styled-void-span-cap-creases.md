# A styled void z-span region would draw creases across its floor and ceiling

Area: render
Where: `src/unbound/render/styled_region_wall_mesh.cpp` (`on_triangle`: slot 0 is the distance to edge 1-2 of a cap triangle)

Slot 0 of a cap triangle is the crease along its edge 1-2. For a solid fan that is the loop boundary; for a void z-span floor or ceiling the corners are any three points of the cap, so edge 1-2 can be a cell edge, a terrain diagonal or a level-line cut, and a styled region would draw a crease along each. No shipped map has a styled void z-span region and structure carves are unstyled; the header states the behaviour. Done when void z-span caps crease only on edges along the loop, or styled void z-span regions are rejected by the bake.
