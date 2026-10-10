# Region freeform path and straight-segment height resampling

Area: maps/world
Where: world/region.hpp; world/volume_sample.cpp, regionBoundaryLoop, gen_cave.py

Improve region authoring and carving fidelity; done when each item below is resolved.

- [ ] (a) A region is a circle, a thick line segment, or a hand-entered polygon; there is no tool path from a painted vertical-outline mask to a fitted polyline region. Deferred until a map wants a freeform cave wall a hand-picked polygon cannot approximate.
- [ ] (b) Straight segments (wall flat sides, polygon edges) are resolved only at the two endpoints, but the vertical span can swing between them on an undulating floor (`gen_cave.py`'s ~60 m wall/divider runs), leaving a residual few-hundred-mm deviation from the true mid-span floor. Resample straight segments by height curvature in `world/volume_sample.cpp`.
