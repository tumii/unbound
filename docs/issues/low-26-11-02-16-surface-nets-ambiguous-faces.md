# Surface nets: ambiguous faces open the CORE head

Area: render-3d
Where: `src/unbound/render/surface_nets.hpp` `buildSurfaceNets`, `src/unbound/render/helmet_style_mesh.hpp` `k_core_socket_rim_mm`

A cell face with a diagonal inside/outside sign pattern has four sign-changing grid edges, so four quads share one edge between two cell vertices. Closure of CORE's head is therefore a grid coincidence: with the eyes as shipped, a sweep of the socket rim gave 4 bad edges per failing suit at 4, 5, 5.25, 6, 6.5, 7 and 7.5, none at 4.5, 5.5, 5.75 or 7.75 to 8.5. The rim is 8.25, the only clear stretch; any change to the eyes can reopen it, and `TheShellIsClosedAtTheShippedRimAndCell` reports where.

Done when the mesher resolves the ambiguous faces and closure holds by construction.
