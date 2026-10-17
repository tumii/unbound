# Renderer aim wiring has no unit seam; weaponAimForLook placement

Area: physics
Where: weaponAimForLook (unbound/kinematics/weapon_pose.hpp)

The renderer wiring has no unit seam; the steep off-ray equivalence to `weaponAim` is untested; `weaponAimForLook` lives in `unbound/kinematics/weapon_pose.hpp` though only renderers call it.
