# Gait follow-ups

Area: arms/animation
Where: `src/unbound/animation/gait.hpp`, `src/unbound/app/gait_smoke_test.cc`

Small edges of the foot-plant gait, each to fix or accept.

- [ ] (a) `plant_flight` stays set where no lift finds the other foot swinging (double stance, the gate), so one later swing is cut once: by hand at most about 80 ms short at 5 m/s, 30 ms at top speed.
- [ ] (b) Nothing through `stepWorld` asserts the old-side foot planted at each sign change. The settled case is in `gait_test.cc`; on unsettled strafes the foot lands up to one frame after the crossing (400 ms legs 2 of 111, 300 ms legs 9, 5, 2 of 149). `AfterAReversalAFootIsDownWithinThePlantFlight` could carry the check.
- [ ] (c) After arbitrary direction changes a steady sample keeps alternating but tracks `steadyFootStep` only to about 87 mm; the cause is unknown. The contract promises 5 mm only from a `settledGait` start.
- [ ] (d) A probe once saw a swinging foot move 23 mm in a 1 ms step against a bound of about 20 mm; not reproduced since.
- [ ] (e) A test failed once in an intermediate full run, 444 of 445, and passed on rerun; its name was lost.
- [ ] (f) The reversal promise holds from 60 fps; at 30 fps it is marginal and at 20 fps it misses, because a frame straddles the 30 ms mark.
