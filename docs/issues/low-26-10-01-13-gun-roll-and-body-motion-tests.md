# Body-motion and gun-roll test gaps

Area: arms/animation
Where: reload-under-motion test; BodyMotionPromisesTest; crouchDrop; armReady, firing pose roll

Missing tests; done when covered.
- [ ] (a) Body-motion test gaps: The reload-under-motion test cannot catch a return to the rest shoulder (the solve clamps either way); the promises' 1 km target rests on a probe (tests use 10 m); the promise comment's "a larger carrier" could be read to include the large carrier; the steadying ranges are literals in the test; the minimality grid of `crouchDrop` is unstated.
- [ ] (b) Roll of the held gun near -89 is untested for continuity: The merged firing pose rolls the held gun up to about 130 degrees about its barrel between -75 and -89 (light: 6.5 at -75, 30 at -85, 74 at -88); the ready reproduces it as a roll about the barrel. Roll continuity across aim near -89 is untested (only the barrel direction is checked).
