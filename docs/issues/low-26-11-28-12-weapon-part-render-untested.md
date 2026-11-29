# Weapon part rendering has no test seam

Area: render
Where: `src/unbound/render/entity_effects.cpp` (`addWeaponPart`, `addWeaponBoxes`), `src/unbound/render/renderer.cpp` (`drawWeaponPartRect`, `drawWeaponBoxes`)

- [ ] (a) Three documented behaviours have no test because no test can record what the 3D or 2D renderer draws: a dark part drawn in the weapon colour scaled by `k_weapon_part_dark_scale`; a dark part drawing nothing in 2D; a side arm's seated magazine or drum hidden while its loose reload parts are drawn and shown again from progress 0.8. The pieces below them are tested (`withoutSeatedReloadPart`, `looseReloadParts`), and the reviewer found no hole in the call sites.
Done when the render path has a recording seam and these cases are tested.
