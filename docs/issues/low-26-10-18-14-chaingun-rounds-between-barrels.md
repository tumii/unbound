# Chaingun rounds spawn between barrels

Area: weapons
Where: `unbound/modelling/weapon/weapon_geometry.hpp` `weaponMuzzleSet`; round spawn point

Rounds spawn at the barrel ring's topmost point, independent of spin, so with 5 barrels the trace usually starts between two barrels. Done when the round leaves from a drawn barrel's muzzle.
