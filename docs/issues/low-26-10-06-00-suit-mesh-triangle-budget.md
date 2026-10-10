# Chest base and pack exceed the undersuit triangle budget

Area: render-3d
Where: k_suit_mesh_vertex_max, k_undersuit_suit_triangle_max, chest base

`k_suit_mesh_vertex_max` was raised 24000 -> 32000 (heavy chest base 28782 vertices). Anatomy bases total 71456 (medium) / 80996 (heavy) triangles against `k_undersuit_suit_triangle_max` 60000, whose test counts only the undersuit meshes, not the drawn chest base (the plan's `min(chest, pack)` cell). Bring the chest base under budget or coarsen the pack cell, and make the test count the drawn chest base.
