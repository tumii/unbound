# Lit overview shows the terrain triangles as diamond facets

Area: render
Where: terrain mesh normals / `src/unbound/render/shaders/terrain.frag` lambert term

Seen top-down under directional light in the map-select overview, the terrain shows diagonal creases along its triangles, a quilted diamond pattern across the whole map (`raindance_t1`, visible at 1080p). The former grey overview masked it. Far free cameras also show blocky brighter and darker patches on hillsides, possibly shadow-map aliasing.

Done when the overview shows smooth hill shading without triangle-diagonal lines, checked in P-REN-121 step 2.
