# Developer decisions: sidearm slots, grenade refill, own mines, committed throw

Area: weapons
Where: weaponCategoryFitsInventoryCategory table in physics/loadout.hpp; grenade pouch refill; stepMine (src/unbound/physics); src/unbound/physics/physics_world.cpp arm block; isOvercharged

Developer decisions: sidearm slots, grenade refill, own mines, committed throw. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Decide: sidearms fit every non-melee slot (a medium may carry three pistols): Sidearm weapons fit every non-melee slot (one capacity ladder), so a medium may carry three pistols. If that is not wanted, the ladder is one table in `physics/loadout.hpp`.
- [ ] (b) Decide: grenade refill timer starts once when the pouch goes short: The grenade refill timer starts once when the pouch first goes short, not per throw (header-documented): a rapid triple throw refills ~10 s after the first, not the last. Developer to decide whether per-throw is wanted.
- [ ] (c) Decide: no friend-or-foe, so your own mine alerts and detonates on its placer: Your own mine blinks at you whenever you stand inside its 4.8 m radius, and both throw variants land 2-4 m from the thrower, inside it: the mine arms already alerted and detonates when the placer walks away. Developer call: exempt the placer (and teammates?), or accept.
- [ ] (d) Decide: refund a throw committed when overcharge starts: A throw already committed (in its ~60 ms swing) when overcharge starts is suppressed and its grenade / mine / turret slot is NOT refunded; the cooldown runs out on schedule. This is punitive for rare arm items. The developer decides: refund the slot or keep the behaviour. Document the outcome in `isOvercharged`.
