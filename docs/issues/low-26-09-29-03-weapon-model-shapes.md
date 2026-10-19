# Fix weapon model shapes and code nits

Area: render-3d
Where: weapon models; mortar model (renderer.cpp, weapon part shapes); sidearm models (pistol); renderer.cpp

Weapon part shapes. Done when each item below is fixed or decided.

- [ ] (a) [weapon models] At 40 mm tall the pistol and shotgun read as near-identical sticks from the side; the heavy's fist dwarfs them; impalers are drawn close to the suit's pink; folded impaler limbs show seams on the spine. Taste items.
- [ ] (b) [mortar model (weapon part shapes)] The mortar is a box with rounded long edges; under the laser-aim tilt it still reads as a box turned a bit rather than a raised barrel. Done when its tilt is readable.
- [ ] (d) [sidearm models (pistol)] The pistol is still a plain bar. Done when it reads as its weapon in scene_viewer pictures.
- [ ] (f) [src/unbound/render/renderer.cpp] `renderer.cpp` names `WeaponPartShape` without including `weapon_part.hpp`; it adds a new mp-units `Length`; AC4's "smaller than before" has no header anchor. Done when the include is direct and the mp-units use follows the guidelines.
