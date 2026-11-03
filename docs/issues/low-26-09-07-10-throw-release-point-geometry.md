# Throw release point and arm swing envelope geometry

Area: arms/animation
Where: `throwOrigin` in unbound/kinematics/weapon_pose.hpp; `throwOffset` / `derivedThrowOffset` in unbound/modelling/suit/suit_geometry.hpp; heavy suit arm root

All concern where the throw leaves the arm (`throwOrigin`, `throwOffset`, arm root); done when the swing envelope and the heavy's throw port are decided.
- [ ] (a) Decide: active arm swing lateral envelope is 2.05x suit radius: The active arm swing's lateral envelope is 2.05 x suit radius (geometry: `throwOrigin` is far from the new root). Developer to judge from a back-camera swing picture whether it is acceptable or to shrink it.
- [ ] (b) Heavy's throw port is 0.7 m out in open air; silhouette widens to 1.6 body widths: The throw port is 0.7 m out in open air on the heavy (`throwOffset(k_heavy).right`) - the throw reads as a sideways fling and the silhouette widens to 1.6 body widths at release (taste).
