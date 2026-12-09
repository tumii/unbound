# Promises with thin margins (reach, proportions, body motion)

Area: arms/animation
Where: hand pose inner-reach promise; large draw; heavy outgoing-gun inner reach; heavy flag pull-in; BodyMotionPromisesTest

Widen or re-measure margins; done when each promise has a documented margin.
- [ ] (a) Inner-reach promise has 0.01 degrees of margin: The 15.5-degree inner-reach promise has 0.01 degrees of margin over its measurement, rests on first-value hand ratios, and was measured before the cradle target moved; blended steady targets are checked only for the in-plane turn. Re-measure and widen.
- [ ] (b) Human-proportions rules hold with thin margins: Large draw to head 1.0 mm (heavy, mortar, pitch -45; `k_large_draw_bow_mm` 80 -> 100 buys room), heavy outgoing-gun inner reach 2.2 mm (400/325 split, inner 75), heavy flag pull-in 6.3 mm. Later pose changes will likely cross them; widen them.
- [ ] (c) Body-motion promises have thin margins: Standing margin is 2.1 mm (light side-arm thumper at +71), skiing 1.0 mm (light crouch).

Decided: document each promise's current margin (in its Doxygen or test) and leave the values; re-tuning belongs to a later planned pose pass.
