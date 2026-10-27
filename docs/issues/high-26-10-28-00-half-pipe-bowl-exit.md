# Half-pipe bowl exit goes vertical

Area: maps/tutorial, physics
Where: `maps/tutorial_source/gen_tutorial.py` (`half_pipe`, `bowl_floor`), `src/unbound/world/map_compile_lib.hpp` (`bowlEndsFor`), `src/unbound/tutorial/map_test.cc` (`EverySuitSkisUpEachLaneEndBowl...`)

Skiing along a half-pipe lane into either tunnel end, a suit meets the bowl and turns vertical: light suit, north lane, at y ~207.2 the horizontal speed falls from 7.2 to 1.7 m/s in one tick while vz rises to ~11.7 m/s; the rider flies near-vertically and lands on the tunnel's end line (y 208.0 / -18.0), losing most of its speed again. Total speed is kept until the feet rise, which is all the committed test checks. Wanted: ride up a rounded bowl and out over its lip onto the floor with forward speed (no tick's horizontal speed below a third of the previous one before the feet rise above the floor).

Cause (reviewer, high confidence it is geometric): `bowlEndsFor` builds the bowl from the groove's own section (R 2 m, 180 degrees centred below the axis), so the lip is vertical at floor height; past 60 degrees the face is a ski lock face (`k_ski_lock_max_up_cos` 0.5) and the layer spring (`k_ski_layer_max_accel` g/2) cannot hold a 1.7 m curve at 7 m/s. No bowl whose lip is vertical at floor height can meet the wanted exit. Needs a plan: a larger or shallower end bowl (or a ramped end) than `bowlEndsFor` can build.

Unverified second cause (low confidence): the one-tick snap at about 60 degrees may be a sim discontinuity at the lock-face threshold, worth checking whatever the map does.

Done when every suit skiing into either lane end leaves over the lip with forward speed and the test checks horizontal speed.
