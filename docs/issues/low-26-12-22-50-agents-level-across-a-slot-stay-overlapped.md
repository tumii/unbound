# Two idle agents level across a slot can stay overlapped

Area: physics
Where: `src/unbound/physics/physics_world.cpp` `resolveAgentCollisions`

Two agents that both touch opposite walls of a slot too narrow for them, and are level along it to about 1 mm, are pushed only into the walls: the share along the slot rounds to 0 and they stay overlapped until one moves. Pairs offset by 5 mm or more come apart. By reading, a clamped pair whose normal is square to its slice can stick the same way.
A push along the level direction square to the normal, when more than 1 mm is left after the third move, would part them; that is a rule the design does not have.
Done when an idle pair in such a slot comes apart, as a test, or the developer accepts it.
