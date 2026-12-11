# Decide: Are the lock steer's 30 degree tilt and the unrolled camera right?
Area: physics/ski_field, render/camera
Where: `src/unbound/physics/constants.hpp` (lock steer tilt and rate); the first-person camera (`src/unbound/render/view_cameras.hpp`)

A player riding a wall or a pipe steers with the side keys: the lock line tilts up to 30 degrees and back, and the first-person view stays level instead of rolling with the steer.
The steer tilts the lock line by at most 30 degrees, easing in and out; the camera follows the head without roll. P-MOV-20 and P-MOV-22 ride it.
Options: (1) keep both; (2) change the maximum tilt or its rate; (3) roll the first-person camera with the steer.
