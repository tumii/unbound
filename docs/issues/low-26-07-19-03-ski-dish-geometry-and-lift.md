# Fix ski dish geometry and terrain lift

Area: render-3d
Where: EntityRenderer; ski dish lift; resolveBodyMotions, lift_mm, ski dish fade

The ski dish/bowl indicator and its terrain lift (resolveBodyMotions, lift_mm). Done when each item below is fixed.

- [ ] (a) [EntityRenderer] Consider: replace or augment the bottom-cap ski glow with a shallow bowl under the model, round for omnidirectional sliding, ellipsoid stretched along the steering axis for directional skiing, for clarity of ski mode and direction for observer and self. EntityRenderer is uniform-scale only (normals), so an ellipsoid needs a new mesh or shader path.
- [ ] (b) [ski dish lift] The terrain lift for the dish: on flat ground the dish floats 30 mm; in a trough steeper than the dish the cap is hit and the terrain cuts the rim; between samples terrain may still poke through.
- [ ] (c) [resolveBodyMotions, lift_mm, ski dish fade] The lift also runs during the dish fade after skiing ends (feet of an airborne body lifted briefly). The 2D lens is drawn raised by `lift_mm` while the capsule is not. The body-motion-off lift removal sits in file-local `resolveBodyMotions` with no public seam (untested). Fix the three and add a seam.
