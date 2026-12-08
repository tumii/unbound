# Torso armour contract and tests loose off the shipped layouts

Area: render-3d
Where: `src/unbound/render/suit_mesh.hpp` (`buildSuitMeshes`, chest cascade span and lip band clauses), `src/unbound/render/suit_mesh_test.cc`

Contract and test gaps in the torso armour. Every shipped layout is covered; these matter once layouts are tuned. Done when each item is stated and tested or accepted.

- [ ] (a) [chest cascade span] Containment inside the breastplate's span holds on the shipped layouts only; when it fails (a valid `chest_chevron_span_percent` near 100), whether the chevron overhangs or is dropped is not stated as a function of the layout and is untested.
- [ ] (b) [lip band] The `h/3` branch of the lip band `b = min(6 mm, h / 3)` is reached by no shipped layout and untested; `buildSuitMeshes` reads `armorLayout(suit)` with no seam for a constructed layout.
- [ ] (e) [lap relation] The relation between a chevron's top edge and the one above (the lap rule) is untested.
