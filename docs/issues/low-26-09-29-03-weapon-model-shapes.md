# Fix weapon model shapes and code nits

Area: render-3d
Where: weapon models; mortar model (renderer.cpp, weapon part shapes); ball launcher model (renderer.cpp, weapon geometry); sidearm models (ball launcher cone, pistol, thumper); weapon geometry (thumper),...

Weapon part shapes. Done when each item below is fixed or decided.

- [ ] (a) [weapon models] At 40 mm tall the pistol and shotgun read as near-identical sticks from the side; the heavy's fist dwarfs them; impalers are drawn close to the suit's pink; folded impaler limbs show seams on the spine. Taste items.
- [ ] (b) [mortar model (renderer.cpp, weapon part shapes)] The mortar is a cube, so the laser-aim tilt reads as a box turned a bit rather than a raised barrel. Done when the mortar has a barrel-like shape whose tilt is readable.
- [ ] (c) [ball launcher model (renderer.cpp, weapon geometry)] On the light suit at 720p the ball launcher's 28 cm muzzle disc comes within ~10-20 px of the screen centre in first person. Done when the muzzle disc stays clear of the centre by an agreed margin.
- [ ] (d) [sidearm models (ball launcher cone, pistol, thumper)] The launcher cone reads as a megaphone/bell (solid lit muzzle disc; a darker bore disc would read as a launcher). As the arm weapon it stands near-vertical behind the head like a traffic cone and hides the light/medium silhouette from the chase camera. The pistol is still a plain bar. The heavy thumper fills the lower right in first person. Done when each reads as its weapon in scene_viewer pictures.
- [ ] (e) [weapon geometry (thumper), carrier pair lengths, forearm rest] Decide: keep the thumper exception to the class-length rule (header promises exactly 130 mm forward), or re-derive the carrier pair lengths and forearm rest so the thumper can grow (a suit-geometry plan).
- [ ] (f) [src/unbound/render/renderer.cpp] `renderer.cpp` names `WeaponPartShape` without including `weapon_part.hpp`; it adds a new mp-units `Length`; AC4's "smaller than before" has no header anchor. Done when the include is direct and the mp-units use follows the guidelines.
