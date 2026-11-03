# A downward melee hit pushes a grounded target into the floor

Area: physics
Where: melee knockback (`resolveMeleeHits`, and `resolveSpeedLanceHits`, which pushes along the lance)

A downward melee hit pushes a grounded target into the floor; the horizontal part of the knockback is small. Decide and implement a horizontal component for grounded targets.
