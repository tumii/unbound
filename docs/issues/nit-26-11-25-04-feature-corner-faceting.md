# Rounded feature corners are faceted at close range

Area: render-3d (feature meshes)
Where: `src/unbound/render/feature_mesh.hpp` `k_feature_edge_round_mm`, `k_feature_cell_mm`

The 150 mm edge rounding spans about one 150 mm mesh cell, so inside about 2.5 m a rounded corner shows straight segments and small tabs (altar top east corner, `generated/sv/unstructured-meshes/r2/altar_low`, x 1058-1090, y 246-272).
Done when rounded corners read smooth within 2 m, or the developer accepts it.
