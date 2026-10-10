# Scene runner ignores or mis-latches per-agent settings

Area: tools
Where: scene_runner; tools/scene_viewer --predict; scene viewer --laser

Fix scene runner / viewer semantics; done when each item below is resolved and the test strengthened.

- [ ] (a) `scene_runner` reads the ego's suit/weapons from the script's top level and silently ignores `agents[0].weapons`; the existing two-agent test sets it and passes only because its assertion is weak. Honour the field (or reject it) and strengthen the test.
- [ ] (b) The scene viewer's `--predict <agent>` also feeds that agent's aim target to the ego's grapple orb.
- [ ] (c) Scene viewer `--laser` decides `laser_held` from the pre-step slot: a first-tick switch to the large carrier would latch dumb fire. Decide from the post-step slot.
