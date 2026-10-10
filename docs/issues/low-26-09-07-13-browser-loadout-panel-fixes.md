# Browser loadout panel: live refresh, tables, sanitising, cards

Area: config/front-end
Where: src/unbound/serve/config_server.cpp; src/unbound/serve/config_server.cpp (loadoutCapacityPipRows pipCount, loadoutCapacityHolds / capacityHolds); src/unbound/serve/config_server.cpp grenade description; config browser loadout panel

Make the browser loadout panel (`serve/config_server.cpp`) agree with the native panel and the C++ rules; done when each item below is resolved.

- [ ] (a) The browser panel does not re-read loadouts live. Make it refresh when loadouts change.
- [ ] (b) The browser JS restates the pip counts (`loadoutCapacityPipRows` `pipCount`) beside `capacityPipCount`, and `loadoutCapacityHolds`/`capacityHolds` restates the class rank from `physics/loadout.hpp` (hand-kept in sync), against GUIDELINES "never duplicated". Carry the counts and ranks in `/loadout_tables`. The browser tab also has no automated check beyond `/loadout_tables`.
- [ ] (c) After heavy->light the hidden positions 3/4 still show as pip rows in the browser (same for `loadoutCapacityHolds`), so the "panels never disagree" goal holds only for saved loadouts. Sanitize on suit change.
- [ ] (d) An unknown grenade token on disk gives an empty browser description line where C++ falls back to bouncy/explosive. Make the browser fall back identically.
- [ ] (e) The browser loadout panel shows no railgun arm card; the native panel does. Add the card.
- [ ] (f) The in-game save canonicalises unused keys (chassis/payload to bouncy/explosive when the arm is not a throwable, `arm_weapon` to none when it is not Weapon) while the browser keeps remembered values. The browser's shown chassis falls back to the first option (impact) when the key is missing, but the game's default is bouncy. A file pairing a deployable with a suit that cannot carry it shows the disabled option selected until a suit change. Align these.
