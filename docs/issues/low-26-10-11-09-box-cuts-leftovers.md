# Box cuts: export, order and flag-tunnel readability

Area: world / render / maps
Where: src/unbound/world/map_compile_lib.cpp (`exportMap`, `expandBoxCuts`), src/unbound/render/structure_mesh.cpp (`creaseContinues`), maps/t2_dangerous_crossing_source

Leftovers after box cuts. Done when each is fixed, tested or decided by the developer.
- [ ] (a) `exportMap` writes cut pieces without `grid_offset_*` (the manifest has no key for it), so re-baking an exported cut map moves each piece's grid phase to its own centre: grid jumps at seams. Documented on `exportMap`.
- [ ] (b) The piece order when a second cut re-splits pieces of the first is documented but tested only by tiling.
- [ ] (c) An arc's straight end cap is checked against its own arc in `creaseContinues`; the arc is not convex, so the 10 mm sample could in principle land inside its own body (no realistic sweep comes that close).
- [ ] (d) Decide: on DC T2 (no outline colour set) the flag tunnel nearly disappears 30-40 deg off its axis: the inner wall has the outer face's tone and its grid lines up, so the 5 m opening reads as solid wall; from the two faces without an opening the tunnel is invisible. The Tribes 2 original frames the window and gives the interior a different value (`screenshots/reference/dangerous_crossing_t2/`). Options: an outline colour on the map, an interior tone, or accept.
