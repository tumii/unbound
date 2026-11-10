# Ski dish is drawn against layer 0 on stacked maps

Area: render-3d
Where: `src/unbound/render/ski_dish.cpp` (`dishUp`, `skiDiscOverGround` and the two rim samplers further down, all through `sampleGround`)

The ski dish takes its ground height and normal from `sampleGround`, which is layer 0. On a stacked map layer 0 is often buried (skatepark: the 14 m pit floor under the 20 m lower floor; tutorial: 0.5 m to 5.5 m under the surface near the tunnel), so the "ground near" test against `k_ski_dish_ground_tolerance_mm` (500 mm) fails or flips sample to sample against the quantised gap, and the dish neither tilts to the floor the body is over nor sits on it. Display only; the ski lock itself measures the column's solid intervals.

Done when the dish reads the surface under the body (the column's solid intervals, as the ski lock does) and sits on and tilts to that floor on every level of a stacked map.
