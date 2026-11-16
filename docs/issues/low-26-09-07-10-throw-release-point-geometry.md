# Throw release point and arm swing envelope geometry

Area: arms/animation
Where: `throwOrigin` in unbound/kinematics/weapon_pose.hpp; `throwOffset` in unbound/modelling/suit/suit_geometry.hpp; heavy suit arm root

All concern where the throw leaves the arm (`throwOrigin`, `throwOffset`, arm root); done when the swing envelope and the heavy's throw port are decided.
- [ ] (a) Decide: active arm swing lateral envelope is 2.05x suit radius: The active arm swing's lateral envelope is 2.05 x suit radius (geometry: `throwOrigin` is far from the new root). Developer to judge from a back-camera swing picture whether it is acceptable or to shrink it.
