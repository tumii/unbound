# Loadout readout leftovers

Area: ui, serve
Where: `src/unbound/serve/config_page/config_page.html` `loadoutArmWeaponOptions`, `src/unbound/app/loadout_panel_model.cpp`

- [ ] (a) The browser's arm picker offers only small guns, so the railgun cannot be chosen there; its stat lines show only when the value is already set. Read from the code; `slotCategoryToken` was not read.
- [ ] (b) The card's speed line rounds with `%.0f`, the sign and the page half up, so a tie can differ.
- [ ] (c) Card and sign gate `dps` and `splash dps` on the exact value, browser and info page on the whole number, so a value below 0.5 would show `dps 0` on two and no line on the others. No row is near it.

Done when every item is fixed or accepted.
