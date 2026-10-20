# Hold measure: core layer, coarse sampling, standing body only

Area: tools, arms/animation
Where: `tools/arm_layout/hold_search.cpp` `gunBodyClips`, `measureHold`; `src/unbound/animation/arm_layout.cpp` `partSamples`

Done when each item is fixed or accepted.

- [ ] (a) Hand-held guns (side arm, small, medium) are tested only against `buildCoreBody`, a full inflation smaller at the helmet (heavy 60 mm) than the drawn body that `firingWeaponPose`'s clearance and the body-motion promises use; the search accepts rows the runtime tests reject, which is why hold keys had to be moved by hand after the search. The side-arm model (`sidearmViolations`) measures against the core body too.
- [ ] (b) The drawn-body check samples each box face on a 5x5 grid (about 65 mm along an L half-limb, a quarter of the spine), so a long part can enter a convex drawn solid by tens of mm between samples.
- [ ] (c) Large guns are only checked against the standing body; no test or promise covers the large carrier against a leaning body (airborne lean, ski, walk) at negative pitches.
