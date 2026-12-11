# Browser loadout mirrors have no test

Area: serve, config
Where: `src/unbound/serve/config_page/config_page.html` (`loadoutCapacityHolds`, `loadoutArmWeaponOptions`)

The JS mirrors of `capacityHolds` and `fitsArmSlot` can drift from `unbound/game/loadout.hpp` unnoticed: no test names them, only P-CFG-37 checks them by hand. A file holding two side arms keeps both tokens in the browser tab until edited, and the second select shows `none`; the game repairs it on load.

Done when a test ties the two JS rules to the C++ rule, or the mirrors are generated from it.
