# Decide: should a held gun turn toward a near aim point?
Area: arms/animation, weapons
Where: `unbound/kinematics/weapon_pose.hpp` (`WeaponAim`, rounds converging on the aim point); `unbound/modelling/suit/hold_table.hpp` (holds per pitch)

In third person, a player who sweeps the crosshair from a wall 2 m away to the open sky sees the held gun turn a few degrees: toward the wall point while it is near, back to the view line when the aim point is far. The turn can read as the gun wobbling.
One `WeaponAim` serves sim and both renderers, and rounds converge on the aim point, so the drawn barrel turns to point from its muzzle at that point; near points need the largest turn.
Options: (1) keep the turn (the drawn barrel always points where the round goes); (2) ease the drawn turn over a few frames when the aim point jumps; (3) hold the drawn gun on the view line inside a minimum distance and let only the round converge. Judged at P-WPN-11.
