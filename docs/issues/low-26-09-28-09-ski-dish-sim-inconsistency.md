# Ski dish follows start-of-tick body.skiing, not end-of-tick grounded

Area: physics
Where: physics/ski_step.cpp `skiTickStart` (engagement) and `skiTickEnd` (`skiing`); the body fields `step()` writes from them in physics/physics_world.cpp

The dish follows `body.skiing`, which comes from the start-of-tick contact while `grounded` is end-of-tick, so the sim says skiing is missing on every landing tick and present one tick after take-off; on rolling terrain it blinks over crests (the presentation is patched by a render-side hold). Options: accept; a presentation flag (ski held and grounded at end of tick, wire and kernel hash).

Decided (plan-sized): add a sim presentation flag "ski held and grounded at end of tick" (wire and kernel hash change).
