# Muzzle, pellet and folding-weapon test gaps

Area: docs
Where: weaponMuzzleOffset insets; MuzzleAlignmentSweepTest; reload smoke, bit-identical rests; EveryPelletOfOneShotLeavesFromTheSameMuzzle; pelletsPerShot

Done when each promise below is test-checked or softened.

- [ ] (a) The Doxygen promise 'each inset is the smallest multiple of 10 mm that clears' is not test-checked (the plan forbids pinning inset values). Add a minimality check or soften the promise.
- [ ] (b) A three-line comment inside the loop of `MuzzleAlignmentSweepTest`; chaingun L barrels cross one side of the heavy's visor head-on (taste); rounds are 1-2 px olive tracers close to the weapon colour, faint in first person (colour-override work); the heavy's chaingun L sits on the left shoulder while S/M sit on the hand side (table, pre-existing).
- [ ] (c) 'Bit-identical rests for non-folding weapons' is not expressible from the headers, and the reload smoke assumes an empty magazine reloads by itself (sim behaviour, not in these headers).
- [ ] (d) `EveryPelletOfOneShotLeavesFromTheSameMuzzle` has no guard that any weapon has more than one pellet; `AgreesWithEveryWeaponsProjectileKind` asserts which launchers fire `k_disc`, a fact of the weapon table; the `pelletsPerShot` test helper has no comment block.
