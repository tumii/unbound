# Look rig limits, eye margins, tests

Area: arms/animation
Where: look rig limits (neck 49, bend 25); light eye point; look_rig_test

Done when fixed or pinned.
- [ ] (a) Below -74 degrees the eyes still swivel up to 15 degrees inside the head: Below -74 degrees pitch the eyes still swivel up to 15 degrees inside the head, given the neck (49) and bend (25) limits. Raise the limits or move the viewport with pitch.
- [ ] (b) Light's eye-forward margin to its capsule is only 15 mm: The light's forward eye offset leaves a margin of only 15 mm to its capsule (285 vs 300). Widen or document.
- [ ] (d) Look rig: tester's own continuity bound: The continuity bound in `look_rig_test` (< 2 mm per 0.01 degree) is the tester's own, not a promise.
