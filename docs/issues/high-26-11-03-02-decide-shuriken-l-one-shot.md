# Decide: shuriken L one-shots a fresh light at almost any closing speed

Area: weapons
Where: `unbound/common/weapon/weapons.hpp` `k_shuriken_launcher_l`, `unbound/game/direct_hit.hpp` `directImpactHitpoints`

The numbers keep shuriken L's direct hit below a light's pool only at launch speed: `hit_impulse` 998 deals 998 there, against 500 shield, 500 armor and a reduction of 1, so a demand of 1001 kills. A direct hit scales with relative speed, and rounds inherit the shooter's velocity, so about 0.35 m/s of closing speed at 138.9 m/s is enough. At the rate-of-fire target the old 750 needed about 47 m/s. Derived from the code, not run in the sim. The weapons sheet's header line says no one-shotting, a few exceptions apart. `NoShotOfAnyRowButTheMortarKillsAFreshLightInOneHit` holds only at launch speed.

Options: lower shuriken L below its 1496 rating target (the tolerance allows about 850 hp, or a lower cap by speed), cap a direct hit at some multiple of the row's launch value, or accept it as an exception (a deviation file).

Done when the developer has chosen and the test covers closing speed, or the exception is recorded.
