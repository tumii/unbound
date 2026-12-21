# The 2D bird's-eye view draws a corner bend as its bounding square

Area: render (2D)
Where: `src/unbound/render/renderer2d_impl.cpp` (structure footprints in the bird's-eye view)

The HUD minimap draws a corner bend (`k_bend` with `bend_radius_mm > 0`) as ring segments (`overviewQuads`), but the 2D bird's-eye view still fills the bend's bounding quad, so on `ubd_cave` it shows the highway as a black square of about ±108 m over the bowl. Done when the bird's-eye draws bends through `overviewQuads` (or the same ring rule).
