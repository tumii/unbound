# A clamped session's point-blank direct hit deals less than the table

Area: physics, weapons
Where: `src/unbound/physics/projectile.cpp` (`projectOntoSlice` in the free-round step)

In a session with a slice clamp, the round is projected onto the slice every tick, which drops the sideways part of the launch velocity that comes from the muzzle sitting off the slice. Relative speed at impact is then below `launch_speed`, so impact damage falls short of `weapon_ttk.hpp`'s `impact_hp`: a point-blank Impaler L hit dealt 804 against 811 (about 1 %). The info page's numbers assume a free-heading world and say so in `weapon_ttk.hpp`.

Decide: accept (clamped mode is a slightly weaker variant) or launch from the muzzle's slice projection so a clamped round keeps its full speed along the slice.

Done when the decision is recorded, and if fixed, a physics test fires a point-blank direct hit in a clamped world and gets `impact_hp`.
