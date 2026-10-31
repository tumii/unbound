# Browser loadout mirrors and the info page slot sentence have no test

Area: serve, config
Where: `src/unbound/serve/config_page/config_page.html` (`loadoutCapacityHolds`, `loadoutArmWeaponOptions`), `src/unbound/serve/info_page/info_page.html` (card `equipment-stat-slots`), `src/unbound/app/loadout_config_test.cc`

The JS mirrors of `capacityHolds` and `fitsArmSlot` can drift from `unbound/game/loadout.hpp` unnoticed: no test names them, only P-CFG-31 checks them by hand. The slots sentence on the info page is not asserted either. The config tests set `GameConfig` directly, so a config file's `arm_weapon = pistol`, which the enum parser rejects before `setArmChoices`, has no test of its own. A file holding two side arms keeps both tokens in the browser tab until edited, and the second select shows `none`; the game repairs it on load.

Done when a test ties the two JS rules to the C++ rule, or the mirrors are generated from it, and the file route is covered.
