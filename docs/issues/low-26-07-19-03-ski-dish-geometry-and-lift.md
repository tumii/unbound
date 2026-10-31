# Fix ski dish geometry and terrain lift

Area: render-3d
Where: ski dish lift; resolveBodyMotions, lift_mm, ski dish fade

The ski dish/bowl indicator and its terrain lift (resolveBodyMotions, lift_mm). Done when each item below is fixed.

- [ ] (b) [ski dish lift] The terrain lift for the dish: on flat ground the dish floats 30 mm; in a trough steeper than the dish the cap is hit and the terrain cuts the rim; between samples terrain may still poke through.
- [ ] (d) [lock board on a concave face] A flat lens cannot follow a pipe: promise G (`animation/body_motion_drive.hpp`) holds for a plane face only. A steered lock's tips cut a bore more than a level lock's: up to 92 mm through a 6 m bore (heavy, 62 degrees from the bottom, 45 degree tilt), 22 mm medium, about 25 to 35 mm light, level tilt 0 to 35 mm. Not visible in the 720p shots except perhaps a blunt tip on the heavy. A steered ride past the 60 degree contour ends in the unlocked flat disc cutting the concave surface as in (b): both long flanks straight at a steep angle.
- [ ] (e) [disc plane at a lock's end] `skiDiscLeanOf` drops the lean on the unlock tick, so the disc steps about 15 degrees onto the cushion plane at the 60 degree contour. The same size at every tilt; steering makes it easier to reach. Fix: a lean blend across the exit in the renderer.
- [ ] (c) [resolveBodyMotions, lift_mm, ski dish fade] The lift also runs during the dish fade after skiing ends (feet of an airborne body lifted briefly). The 2D lens is drawn raised by `lift_mm` while the capsule is not. The body-motion-off lift removal sits in file-local `resolveBodyMotions` with no public seam (untested). Fix the three and add a seam.
