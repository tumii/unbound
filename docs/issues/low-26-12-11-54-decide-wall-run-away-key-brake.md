# Decide: Should the away key brake a rider at the bottom of a wall lock?
Area: physics/ski_field, movement
Where: `src/unbound/physics/constants.hpp` (lock steering); the wall-lock steer in the ski field

A player riding low on a wall holds the side key away from it at the lock line: instead of dropping off or descending further, they brake along the bottom of the wall.
The away key tilts the lock line downward and descends; at the lock line's bottom there is no lower line to go to, and the steer turns into braking along it. P-MOV-05 shows it.
Options: (1) keep the brake; (2) release the lock at the bottom so the rider drops off; (3) keep the speed and ride level, ignoring the away key there.
