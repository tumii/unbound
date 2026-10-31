# Half-pipe bowl exit goes vertical

Area: maps/tutorial, physics
Where: `maps/tutorial_source/gen_tutorial.py` (`half_pipe`, `bowl_floor`), `src/unbound/world/map_compile_lib.hpp` (`bowlEndsFor`), `src/unbound/tutorial/map_test.cc` (`EverySuitSkisUpEachLaneEndBowl...`)

Skiing along a half-pipe lane into either tunnel end, a suit meets the bowl and turns vertical: light suit, north lane, at y ~207.2 the horizontal speed falls from 7.2 to 1.7 m/s in one tick while vz rises to ~11.7 m/s; the rider flies near-vertically and lands on the tunnel's end line (y 208.0 / -18.0), losing most of its speed again. Total speed is kept until the feet rise, which is all the committed test checks. Wanted: ride up a rounded bowl and out over its lip onto the floor with forward speed (no tick's horizontal speed below a third of the previous one before the feet rise above the floor).

Cause (reviewer, high confidence it is geometric): `bowlEndsFor` builds the bowl from the groove's own section (R 2 m, 180 degrees centred below the axis), so the lip is vertical at floor height; past 60 degrees the face is a ski lock face (`k_ski_lock_max_up_cos` 0.5) and the layer spring (`k_ski_layer_max_accel` g/2) cannot hold a 1.7 m curve at 7 m/s. No bowl whose lip is vertical at floor height can meet the wanted exit. Needs a plan: a larger or shallower end bowl (or a ramped end) than `bowlEndsFor` can build.

Second cause: a sim discontinuity at the 60 degree contour. `resolve_against_face` (`physics_world.cpp`) splits at `k_structure_wall_max_normal_z` 0.5, the same number as `k_ski_lock_max_up_cos`. Just past it the wall branch projects horizontal velocity only: on `ski_board_e_lock_steer.sh` a rider re-entering the far wall, unlocked and with no key, changes velocity by 4.7 m/s in one tick and loses 0.49 m/s against a true normal speed of about 0.23 m/s (4410 ms, checked by hand, high confidence). Leaving a lock downward, normal speed the capped layer spring could not hold is resolved at once by the ground branch: 2.3 m/s in one tick with no speed loss (3530 ms, inferred, not instrumented). Felt as a pop on the way down a pipe wall and on the re-lock.

Done when every suit skiing into either lane end leaves over the lip with forward speed and the test checks horizontal speed.
