# The stalactite back-wall wedge reads as a stone pillar, not as part of the cave wall

Area: maps, render-structures
Where: `maps/ubd_stalactite_source/gen_stalactite.py` `wedge()`; feature looks in `src/unbound/world/map_compile_lib.cpp` and `src/unbound/render/shaders/structure.frag`

The wedge behind each bastion is a box rock feature in the ceiling's faded tone, but it keeps the blotchy rock texture and sharp edges from floor to ceiling against the smooth gridded terrain wall, so it reads as a square column placed in front of the wall (stills `generated/sv/stalactite-improvements/wedge_front/`, `r2/wedge_skier/`). A feature's look is only `rock`, `cliff` or `crystal`; none uses the terrain's shading. The 5 m deflecting face itself reads clearly at a skier's eye.
Done when the wedge reads as a fold of the cave wall: a feature look that uses the terrain shading, a rounded or blended wedge form, or another way that does not stair-step on the 1 m grid.
