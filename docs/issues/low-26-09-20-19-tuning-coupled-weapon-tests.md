# Weapon tests coupled to tuning

Area: weapons
Where: Explosion::impulse_percent, kineticImpulsePercent, blast-push smoke test; weapon tests; flag unearth test, self-hit test (physics tests); RestitutionIsThreeQuartersOfTheEarlierValueInBothPlaces; mortar smoke

Weapon tests coupled to tuning. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Kinetic blast: missing lower-bound test, fragile offset, scattered docs: The "more than the old explosive blast" lower bound has no test. The blast-push smoke test's 1500 mm offset leans on today's radii for margin. The weapon/payload to `Explosion::impulse_percent` mapping is documented across three headers; make one the home.
- [ ] (c) Tests coupled to weapon tuning (unearth threshold, self-hit): The exact-threshold unearth test needs some weak weapon's push to divide T exactly (guarded, fails loudly on a retune). The self-hit test assumes `k_owner_collision_grace` (not public) is shorter than the mortar's arm delay. Make both independent of tuning (derive from the tables or expose the constant).
- [ ] (d) Mortar arming tests pin plan constants: `RestitutionIsThreeQuartersOfTheEarlierValueInBothPlaces` pins 0.15 through the plan-mandated 0.2 (a retune deletes it); the smoke asserts "at least one blast at or after arm_delay", not "at the first ground contact after 1 s"; no lower-rebound behaviour test; `WeaponsWithoutAnArmDelayAreArmedAtLaunch` pins that the disc launcher has no fuse; the smoke needs a wide map (the rebound left `smokeMap()` and faded silently).
