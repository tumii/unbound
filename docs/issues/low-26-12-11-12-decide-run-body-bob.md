# Decide: should a running suit's body bob between landings?
Area: arms/animation
Where: `src/unbound/animation/gait.hpp` (cadence, flight between landings), `src/unbound/animation/body_motion_drive.hpp` `bodyMotionTarget` (drop rule), `src/unbound/animation/body_motion.hpp` `levelStanceDrop`

A suit running at 10 m/s on flat ground has both feet in the air between landings, but its body travels at a constant height, so the flight phase can read as floating rather than as a push-off and landing.
The gait moves only the legs: the body follows the simulated capsule, and the drawn pelvis drops only by `levelStanceDrop`, the least drop that keeps a planted foot within the leg's reach (`body_motion_drive.hpp`, the on-foot `drop` rule). There is no authored vertical motion per stride.
Options: (1) keep the body level (the run reads by the legs alone); (2) add a presentation-only bob per stride, low at mid-stance and high in flight, a few centimetres, scaled with speed and suit; (3) a bob in the drawn body only, leaving the first-person eye level. Judged at P-ARM-30.
