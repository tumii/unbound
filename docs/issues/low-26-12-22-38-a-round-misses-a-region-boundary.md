# A round can miss or meet the wrong region boundary

Area: physics
Where: `src/unbound/physics/projectile.cpp`

By reading, not reproduced:
- After a crossing without a wall at that height a non-convex region is left out for the rest of the tick, so a later wall of the same region is not met. This matters for slugs and bullets.
- A round that slides along the wall of one region can stop for the rest of a tick where it crosses the open boundary of another, because the test looks at every push at that point.
- A region wall touched at the start of a tick is left out of the sweep, so a fast round into a thin one is caught only by the push at the end.
Done when each has a test and a wall of any region stops a round.
