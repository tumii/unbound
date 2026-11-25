# Thruster firing positions redone with the seat form and the final roots

Area: render-3d, animation, suits
Where: `src/unbound/render/seat_form.hpp` (`k_seat_column_overlap_mm`), `src/unbound/render/suit_mesh.hpp` (`buildSuitMeshes` clearance clauses), `src/unbound/animation/thruster_firing.hpp`

Developer decision: the mains fire through the seat form for now; firing positions are redone together with their animation once the body form and the final root positions (ISSUE 26-11-16-01) are in. Until then a pelvis base vertex of the seat form may lie up to `k_seat_column_overlap_mm` inside a firable rest column.

Measured at bulge share 0.5, width share 0.85 (deepest pelvis base vertex inside a firable rest column; positive = inside, vertex count in brackets):

| Suit | MERC | CORE | DEEP |
|---|---|---|---|
| Light | 9.43 mm (42) | 9.45 mm (46) | 9.43 mm (42) |
| Medium | 12.0 mm in the opposite upper main's cell column (default style; factions not measured separately) | | |
| Heavy | clear by 4.9 mm | clear by 4.8 mm | clear by 4.9 mm |

On the light the column is the opposite inner main's (pod 0, `k_main_lower`, jet `(0.95, 0.29, 0.15)`), crossing the cheek near `(±101..108, -100..-113, 965)`; the 20 mm flame itself cuts about 3.4 mm into the cheek at that jet. Done when the firing positions keep every pelvis vertex outside every firable column and the exception is gone.
