# The CORE head is 50 to 100 times heavier than the other helmets

Area: render-3d, performance
Where: `src/unbound/render/helmet_style_mesh.hpp` `k_core_shell_cell_mm`

The `k_twin_domes` shell meshes at a uniform 3 mm cell so the socket rim reads clean: 58,564 / 80,708 / 110,276 triangles (light / medium / heavy) against 1,224 / 1,108 / 972 for `k_compound_optics`. It is drawn for every CORE agent every frame and on head debris. Measured on the mesh; frame time not measured. For scale, a suit's undersuit base is 79k to 133k triangles, so the head about doubles the mesh a CORE suit draws. One viewer launch went from 9.4 s to 9.8 s.

Options: a coarse cell of 10 to 13 mm with 3 mm near the sockets only, about 5k to 8k per head by estimate, which needs an adaptive mesher or a refinement step with a closed seam; or a uniform 6 mm cell, about 15k to 28k, which risks the crease and the non-manifold rim coming back.

Done when a frame with a full CORE team holds its budget, measured, or the count falls near the other helmets.
