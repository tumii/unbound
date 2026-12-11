# Decide: do the DEEP medium's spine chevrons read too squat?
Area: render-3d, suits
Where: `src/unbound/render/suit_mesh.hpp` (the spine chevron clause of `buildSuitMeshes`, `k_spine_chevron_socket_gap_mm`); `src/unbound/render/spine_foot.hpp` `tubeRootSockets`

Seen from behind, a DEEP medium wears three chevrons down its spine under the block where the medium-slot tubes leave the back. They hang under that block, so on the medium they are short, wider than tall.
The stack's top is the lower of the ridge's whole-section top and `k_spine_chevron_socket_gap_mm` (4 mm) below the socket's lowest box; its lowest point is fixed at 3/4 of the ridge's depth range below the top, so a lower top squeezes the three rows (`suit_mesh.hpp`, spine chevron clause).
Options: (1) keep the three short chevrons; (2) two chevrons on the medium, each taller; (3) let the stack run lower on the medium. Judged at P-REN-141.
