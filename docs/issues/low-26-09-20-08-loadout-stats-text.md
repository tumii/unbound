# Loadout stat text, labels and card wording

Area: hud/ui
Where: loadout block / form; native loadout panel (app/loadout_panel_model.cpp, app/loadout_screen.cpp); game/loadout_stats.cpp (arm_line, capacityPipRows); serve/config_page/config_page.html loadout panel

One unit of work: loadout stat text, labels and card wording. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **Loadout block prints rate 0.56/s and dps 667 (two decimals hide cadence); form layout ragged**: The loadout block prints rate 0.56/s and dps 667 although 0.56 x 1200 = 672: two decimals hide the 1.8 s cadence (print the cooldown or a third decimal). The loadout form has a ragged value column and the panel does not scale with resolution. Decided: add "cooldown 1.8 s" to the block and keep the rate at two decimals.
- [ ] (d) **Loadout pips taste nits**: "-" for a free row reads like a list bullet; nothing links the focused slot to its pip row; "Weapon slots N" repeats the row count. Developer call.
- [ ] (f) **Loadout stat card wording and layout taste**: The "·" is drawn as a heavy bullet ("N•s"); knockback repeats "per hit" on most cards (only splash/penetrating weapons differ); the blast line sits as prose after the grenade description instead of as stat lines; the shock baton card mixes lower-case new lines with capitalised old ones and "(armor)" appears only on melee. Developer to judge.
- [ ] (g) **Doubled labels in loadout UI ("Arm: Railgun", "Arm: 5 shots • Railgun")**: "Arm: Railgun" and "Arm: 5 shots • Railgun" double the label. Show it once.
- [ ] (h) **Grenade arm heading differs from the display name**: the heading "3 x Mine Rubber" differs from the display name "Mine (Rubber)". Decided: the grenade arm line uses `weapon::describe(w).display_name` (and the browser panel mirrors it).
