# The advent still-frame speed rule underestimates slowed captures by about 80 ms

Area: capture
Where: `tools/capture/advent/05/GAMEPLAY.md`, "Stills" (the rule d / ((a + b) / 2) per ramp)

Raw captures with a 25 % or 50 % ramp run about 80 ms longer than the rule gives (advent 05 scripted and real shot 1; 17 ms for a 50 % ramp in real shot 2), so a still computed by the rule lands about 5 frames before its event; a linear ramp accounts for about 50 ms of it.
Done when the rule matches the measured lengths to a frame, or the stills are taken from measured frames.
