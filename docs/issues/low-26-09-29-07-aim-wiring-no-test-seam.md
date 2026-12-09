# Renderer aim wiring has no unit seam

Area: physics
Where: weaponAimForLook (unbound/kinematics/weapon_pose.hpp)

The renderer wiring has no unit seam. `weaponAimForLook` stays in `unbound/kinematics/weapon_pose.hpp` as the shared aim API although only renderers call it.
