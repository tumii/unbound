# Renderer aim wiring has no unit seam; weaponAimForLook placement

Area: physics
Where: weaponAimForLook (physics/weapon_pose.hpp)

The renderer wiring has no unit seam; the steep off-ray equivalence to `weaponAim` is untested; `weaponAimForLook` lives in `physics/weapon_pose.hpp` though only renderers call it.
