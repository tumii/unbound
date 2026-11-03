# Loadout and weapon test literals and coverage

Area: build/hygiene
Where: unbound/game/loadout_stats_test.cc; weapon_test.cc; armCapacity; unbound/common:arm_weapon_test; unbound/common/weapon/weapon_token_test.cc; loadout_test.cc

Done when tests derive from tables and the coverage gaps below are filled.

- [ ] (a) `loadout_stats_test.cc` pins catalogue literals (magazine 4, reload 2.0, splash 4.5) beside the table-derived assertions; they break on tuning. Derive them from the tables.
- [ ] (b) `weapon_test.cc` lost its `weaponFitsSlot` suite with the function; `armCapacity` and the other `weapon.hpp` functions naming `k_arm` have thin coverage. Add tests. Also: `unbound/game/loadout_stats_test.cc` still says "sidearm"/"large slot" in prose comments (nit).
- [ ] (c) `//unbound/common:arm_weapon_test` lives in `weapon/arm_weapons_test.cc` beside `weapons.test.cpp`; merge the two. `unbound/common/weapon/weapon_token_test.cc` tests only common functions and duplicates `WeaponFromNameTest`. The sticky-grenade and thumper-vs-disc tests were relaxed to orderings.
- [ ] (d) Two trailing inline comments in `loadout_test.cc`; `EveryOtherCarrierAndEmptySlotTakesTheSuitDuration` requires the default loadouts to cover every carrier class; the grenade/disc ratio band 0.5 +- 0.075 comes from a plan while the headers allow ~0.37-0.68; no test holds the thumper to half the side-arm target (the per-row test covers it).
