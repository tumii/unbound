# Surface nets: ambiguous faces can open a mesh

Area: render-3d
Where: `src/unbound/render/surface_nets.hpp` `buildSurfaceNets`

A cell face with a diagonal inside/outside sign pattern has four sign-changing grid edges, so four quads share one edge between two cell vertices. Closure of a surface-nets mesh is therefore a grid coincidence wherever a thin or concave feature meets the grid that way. The CORE head no longer has the socketed eyes that hit it (it is tested closed at both mesh qualities, `helmet_style_mesh_test` `TheShellIsClosed`), but any new SDF feature can reopen it.

Done when the mesher resolves the ambiguous faces and closure holds by construction.
