# Ground or ceiling presses a body into a solid

Area: physics
Where: `src/unbound/physics/body_contacts.cpp` `resolveBodyContacts`, steps (4) and (6)

Step (4) keeps the body out of solids; the ground and ceiling clamps after it move it without a look at them. Between rising ground and the underside of a solid, or under a falling ceiling, a body is pressed into the solid: single ticks up to 634 mm at about 90 m/s, and up to 380 mm for many ticks where it is held there.
Seen in: `probes/agent-path-1` `run.cc` (`arx_novena_ta`, mode 2, iteration 25); `probes/agent-path-coder` (`arx_novena_ta` jet 471, `ubdev_pipe_park` flag 190, `ubd_rabbit_hole` inside 14670, `ubd_cave` slice 901).
Done when a body between ground and a solid stops where it no longer fits, with these cases as tests.
