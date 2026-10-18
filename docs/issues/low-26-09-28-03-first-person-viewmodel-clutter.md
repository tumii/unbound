# Reduce first-person viewmodel and overlay clutter

Area: render-3d
Where: first-person grapple launcher; flag reach, first person; heavy mortar/arm panel in first-person view (renderer.cpp); first-person weapon draw, hud

Large solid held-item boxes in the first-person view. Done when each item below is fixed or decided, judged by scene pictures.

- [ ] (a) [first-person grapple launcher] Pre-existing: the first-person grapple launcher is a large opaque slab in the grapple colour in the upper right, the same colour as the aim orb (art critic should-fix).
- [ ] (b) [flag reach, first person] The reaching arm and flag pole rise through the middle of the first-person view within about 2.5 m of a flag. Developer to decide.
- [ ] (c) [heavy mortar/arm panel in first-person view (renderer.cpp)] The heavy's mortar box cuts into the first-person view top-left as a flat green quad; with the laser tilt at 60 m it is a slanted ~400x430 px slab at 1080p. The same flat-green rectangle shows in the heavy's first-person held-marker shots, and the heavy's laser box is loud in first person (about 250x130 px of flat cyan at 1080p). Done when the held mortar/marker/laser box no longer dominates the first-person view (smaller, culled, or shaded).
- [ ] (d) [first-person weapon draw, hud] Key-hint boxes and the translucent weapon panel are drawn over the first-person weapon. A white blade-like part sits under the heavy's Shield/Health panel in first person. S/M/L chaingun viewmodels are nearly identical. The own nameplate and health bar float over the shoulder gun in third person.
- [ ] (e) [first-person weapon draw] The held Disc Launcher M is a flat, unlit blue quad over about a fifth of the first-person view at the bottom centre; it reads as a painted floor patch and hides a heavy at 60 m on `katabatic_t2`. It keeps its weapon colour (not a team role).
