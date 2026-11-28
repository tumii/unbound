# Tutorial tunnel port leftovers

Area: maps, render
Where: `maps/ubd_tutorial_source/gen_tutorial.py` (`tunnel_walls`), `src/unbound/render/tutorial_tunnel_roof_test.cc` (the constants at the top)

- (a) `tunnel_walls`'s docstring says the walls' last 3 m stand under the hill; with the tunnel a bounded pair that no longer describes where they end.
- (b) `tutorial_tunnel_roof_test.cc` copies the generator's constants (`k_tunnel_x`, `k_cavity_half_w`, `k_cell`) instead of reading them from the baked map, so a change to the generator leaves the test checking the old geometry.

Done when the docstring states where the walls end and the test derives the tunnel's rectangle from the map.
