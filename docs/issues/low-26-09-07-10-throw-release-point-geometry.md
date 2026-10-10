# Throw release point and arm swing envelope geometry

Area: arms/animation
Where: `throwOrigin`, `armPose` in src/unbound/physics; k_throw_origin_right_mm, suitOffsetScale; heavy suit arm root / throw origin (pose, `throwOrigin`)

All concern where the throw leaves the arm (`throwOrigin`, `k_throw_origin_right_mm`, arm root); done when the offset is a named constant with a test or Doxygen line and the swing envelope is decided.
- [ ] (a) Decide: active arm swing lateral envelope is 2.05x suit radius: The active arm swing's lateral envelope is 2.05 x suit radius (geometry: `throwOrigin` is far from the new root). Developer to judge from a back-camera swing picture whether it is acceptable or to shrink it.
- [ ] (b) Heavy's throw port is 0.7 m out in open air; silhouette widens to 1.6 body widths: The throw port is 0.7 m out in open air on the heavy (`k_throw_origin_right_mm` x scale) - the throw reads as a sideways fling and the silhouette widens to 1.6 body widths at release (taste).
- [ ] (c) Heavy throw release point offset is documented only in prose: The heavy's throw/placeable release point moved 165 mm right with the arm root; the in-view frame ratios are prose only. Done when the offset is a named constant with a test or a Doxygen line.
