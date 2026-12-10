# Torso armour contract and tests loose off the shipped layouts

Area: render-3d
Where: `src/unbound/render/suit_mesh.hpp` (`buildSuitMeshes`, chest cascade span and lip band clauses), `src/unbound/render/suit_mesh_test.cc`

Contract and test gaps in the torso armour. Every shipped layout is covered; these matter once layouts are tuned. Done when each item is stated and tested or accepted.

- [ ] (b) [lip band] The `h/3` branch of the lip band `b = min(6 mm, h / 3)` is reached by no shipped layout and untested; `buildSuitMeshes` reads `armorLayout(suit)`; only the chest's plates have a seam for a constructed layout (`chestArmour`).
