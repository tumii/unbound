# Decide: terrain grid and height lines in high free and top views

Area: render
Where: `src/unbound/render/shaders/terrain.frag` (grid and height line terms, which map select zeroes)

Without distance fog, high free cameras and the end of the death zoom-out show the full terrain grid and height lines (`raindance_t1` from 400 m and 600 m: dashed horizontal lines and rectangular loops over the T1 terraces). Map select draws neither, so the cut from the zoom's end pose to map select now steps in content though no longer in brightness. At that height the lines read as noise rather than information.

Decide: keep the lines in high views, or fade them out with height as map select does. Done when the developer has decided and the views match.

Decided: fade the grid and height lines out with camera height, as map select does.
