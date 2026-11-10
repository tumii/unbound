# Purple outline on a shaft's inner rim breaks into segments

Area: render-3d
Where: not located yet (the terrain line drawing in `src/unbound/render/shaders/terrain.frag` is the first suspect; no code link until it is found)

An art critic found the purple outline along the inner rim of a skatepark shaft drawn in short segments on the left and right walls instead of one line: `tools/scene_viewer/scenes/map_a_skatepark_towers.sh` shot `up/100.png`, around x 455 and 825, y 200-520. The same shot also shows isolated single white pixels in the grey sky seen through the shaft (also in `map_b_skatepark_canyon_rim.sh` `rim_straight/100.png`); they may be stars. Both look the same with and without the ceiling cull, so the cull is not the cause. Done when the rim outline draws continuously in that shot, and the white pixels are identified as stars or removed.
