# Renderer aim wiring has no unit seam; weaponAimForLook placement

Area: physics
Where: weaponAimForLook (unbound/kinematics/weapon_pose.hpp)

The renderer wiring has no unit seam; `weaponAimForLook` lives in `unbound/kinematics/weapon_pose.hpp` though only renderers call it.
