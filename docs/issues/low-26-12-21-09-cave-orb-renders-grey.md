# The cave's white orb renders light grey

Area: render (structures, lighting), maps (ubd_cave)
Where: `src/unbound/render/` structure fragment shader (`k_ambient`); `maps/ubd_cave_source/gen_cave.py` (sun ambient, the orb's record)

The orb's record is white (fill 1, grid 0.93) with a black outline, but under the cave's ceiling it gets only the ambient term, the shader's 0.65 times the map's sun ambient 0.65. It renders at about 105 of 255, barely brighter than the 0.8-grey walls (about 80); its black outline vanishes where the orb sits over the black hole disc (art critic, `generated/sv/cave-orb/r1/orb_plaza`). Decide: let a structure opt out of the shadowed ambient, raise the cave's light, or accept the grey. Done when the orb is the brightest solid surface in the cave from the plaza, or the developer accepts it.
