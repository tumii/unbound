# Reduce first-person viewmodel and overlay clutter

Area: render-3d
Where: first-person grapple launcher; heavy mortar/arm panel in first-person view (renderer.cpp); first-person weapon draw, hud

Large solid held-item boxes in the first-person view. Done when each item below is fixed or decided, judged by scene pictures.

- [ ] (a) [first-person grapple launcher] Pre-existing: the first-person grapple launcher is a large opaque slab in the grapple colour in the upper right, the same colour as the aim orb (art critic should-fix).
- [ ] (c) [heavy marker/laser box in first-person view (renderer.cpp)] The heavy's first-person held-marker shots show a flat-green rectangle, and the heavy's laser box is loud in first person (about 250x130 px of flat cyan at 1080p). Done when the held marker/laser box no longer dominates the first-person view (smaller, culled, or shaded).
- [ ] (d) [first-person weapon draw, hud] Key-hint boxes and the translucent weapon panel are drawn over the first-person weapon. A white blade-like part sits under the heavy's Shield/Health panel in first person. S/M/L chaingun viewmodels are nearly identical. The own nameplate and health bar float over the shoulder gun in third person.
- [ ] (e) [first-person weapon draw] The held Disc Launcher M is a flat, unlit blue quad over about a fifth of the first-person view at the bottom centre; it reads as a painted floor patch and hides a heavy at 60 m on `katabatic_t2`. It keeps its weapon colour (not a team role).
- [ ] (f) [first-person switch paths] Pre-existing: a tube gun being put away sweeps through the eye in first person and fills half the view (medium, `--weapons sword,chaingun_s,impaler_m,pistol --do look:0,-35@0,switch:1@0,switch:2@1000,switch:3@1050`, first person 1010-1050).
- [ ] (g) [arm weapon in first person] A weapon on the over-shoulder utility arm (chaingun S, guided grenade launcher S) never shows in first person: the view shows a forearm with a small block, chaingun tracers enter from the top of the frame like a beam from the sky, and a launched grenade appears at the upper right while its laser leaves the forearm at the lower left (art critic on the video 08 3a/3b captures, 1536x1080, dangerous_crossing_t1).

The first-person disc launcher draws as a huge flat blue slab over the lower right and the weapon HUD (`tools/scene_viewer/scenes/hurt_ring_a_left_chaingun.sh` at 1000 ms, `hurt_ring_c_view_turned_top.sh` at 510 ms).

Also the arm-slot railgun: in first person (video 08's `c3c_pov`) it is a giant flat teal cone entering from the right edge and filling the upper-right quarter once the view lifts, with no readable muzzle; it hides the flag during the pass (art critic).
