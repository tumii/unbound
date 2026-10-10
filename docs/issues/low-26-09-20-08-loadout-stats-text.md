# Loadout stat text, labels, rounding and blade card lines

Area: hud/ui
Where: loadout block / form; loadout labels, weapon table melee name; meleeStatLines (src/unbound/game/loadout_stats.cpp); game/loadout_stats.cpp (classRank, capacityPipCount, grenadePayloadDescription); native loadout panel formatting, serve/config_server.cpp JS; game/loadout_stats.cpp, loadout panels;...

One unit of work: loadout stat text, labels, rounding and blade card lines. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **Loadout block prints rate 0.56/s and dps 667 (two decimals hide cadence); form layout ragged**: The loadout block prints rate 0.56/s and dps 667 although 0.56 x 1200 = 672: two decimals hide the 1.8 s cadence (print the cooldown or a third decimal). The loadout form has a ragged value column and the panel does not scale with resolution.
- [ ] (b) **Default melee weapon is named "Melee" ("Melee: Melee")**: The default melee weapon is named "Melee", so the combo reads "Melee: Melee" next to "Shock Lance". Give the blade a distinct name.
- [ ] (c) **meleeStatLines is empty for the blade**: `meleeStatLines` is empty for the blade: the loadout weapon card is titled but has no lines when the melee slot is focused. Add lines (damage, range, cost).
- [ ] (d) **Loadout pips naming/taste nits**: "Ground_mine" (combo, arm line) beside "Ground mine:" (description) on one panel, from the `capitalized` underscore. `grenadePayloadDescription`'s Doxygen says "formatted like `meleeStatLines`" but not the exact "<pct> %" / "<s> s" forms the test pins. "-" for a free row reads like a list bullet; nothing links the focused slot to its pip row; "Weapon slots N" repeats the row count. `classRank` in `loadout_stats.cpp` is `capacityPipCount` under another name, and the two new anonymous helpers carry no doc comment.
- [ ] (e) **Native "dps"/"speed" use %.0f while the browser uses Math.round**: Native "dps" and "speed" still format with "%.0f" (round half to even) while the browser uses Math.round, so an exact .5 differs between the two panels. Use one rule in both.
- [ ] (f) **Loadout stat card wording and layout taste**: The "·" is drawn as a heavy bullet ("N•s"); knockback repeats "per hit" on most cards (only splash/penetrating weapons differ); the blast line sits as prose after the grenade description instead of as stat lines; the lance card mixes lower-case new lines with capitalised old ones and "(armor)" appears only on melee. Developer to judge.
- [ ] (g) **Doubled labels in loadout UI ("Arm: Railgun", "Arm: 5 shots • Railgun")**: "Arm: Railgun" and "Arm: 5 shots • Railgun" double the label. Show it once.
