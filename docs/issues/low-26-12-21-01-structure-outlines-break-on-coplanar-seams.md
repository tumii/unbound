# Structure outlines break up along coplanar seams

Area: render (structures)
Where: `src/unbound/render/structure_renderer.hpp` (outline pass)

On `ubd_cave` the houses' quadrant-coloured outlines turn dashed or white where two structure faces meet coplanar (wall seams, the house's back on the wall); seen by the art critic in the scene viewer (`generated/sv/cave-dressing/shots.sh`, house shots). Done when an outline along a coplanar seam is one continuous line in its colour.
