# Idle agent moves below the floor on the first tick

Area: physics
Where: `src/unbound/physics/world_step.cpp` (`resolveAgentCollisions` and the steps before it); a two-agent `stepWorld` on `flatFloor`

Seen by the tester while writing a two-agent smoke, not chased: agent 1 placed at (0, 5000, 0) mm with an idle input is at (0, 0, -300) after the first tick. The y move is the default CLAMPED slice constraint (not a defect); the z = -300 on a floor at z = 0 is unexplained. With the other agent at the origin, the overlap then pushed it up 300 mm per tick until it hovered at about 1.8 m. Not checked on main yet. Done when the z move is explained and either fixed or documented.
