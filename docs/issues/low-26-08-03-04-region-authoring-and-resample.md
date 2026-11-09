# Region freeform path and straight-segment height resampling

Area: maps/world
Where: world/region.hpp; world/volume_sample.cpp, regionBoundaryLoop, gen_cave.py

Improve region authoring and carving fidelity; done when each item below is resolved.

- [ ] (a) A region is a circle, a thick line segment, or a hand-entered polygon; there is no tool path from a painted vertical-outline mask to a fitted polyline region. Deferred until a map wants a freeform cave wall a hand-picked polygon cannot approximate.
- [ ] (b) Straight segments (wall flat sides, polygon edges) are resolved only at the two endpoints, but the vertical span can swing between them on an undulating floor (`gen_cave.py`'s ~60 m wall/divider runs), leaving a residual few-hundred-mm deviation from the true mid-span floor. Resample straight segments by height curvature in `world/volume_sample.cpp`. Visible on `skatepark`'s canyon (void `k_layer_gap` polygon, vertices about 10 m apart): the terrain's cut edge follows the ragged ceiling across every lattice line while the wall foot runs straight between loop vertices, so a thin slit (sky from inside the canyon, the wall's back from below) or a dashed dark band opens between ceiling and the orange lip (`tools/scene_viewer/scenes/map_b_skatepark_canyon_rim.sh`, shots `rim_straight`, `rim_diagonal`; inside view `--map skatepark --camera free --camera-frame world --camera-at 129000,30000,42000 --look-at 129000,10000,48000 --at 100`). Correct once fixed: the ceiling meets the lip with no gap. The terrain cut also has no vertex at a collinear loop vertex, so wall rim and terrain edge meet in a T-junction there; resampling should put loop and terrain vertices in the same places.
