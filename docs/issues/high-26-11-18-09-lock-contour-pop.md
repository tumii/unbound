# Wall lock pops at the 60 degree contour

Area: physics/ski_field
Where: src/unbound/physics/constants.hpp `k_ski_lock_max_up_cos`; the lock and face resolution that split at it

A curved face (a half pipe's wall, a pipe) crosses the 60 degree line where a face stops taking a lock. Riding across that line is discontinuous: a small pop when the lock re-forms going up and when a rider leaves a lock downward. Done when the response is continuous across the contour (a physics change: kernel hash, every map) or the developer accepts the pop after playtest P-MOV-20.

- [ ] Pop on re-lock going up the wall.
- [ ] Pop on leaving a lock downward.
