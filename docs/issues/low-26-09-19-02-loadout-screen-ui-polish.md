# Loadout screen focus marker, card polish and combo dirty guard

Area: hud/ui
Where: src/unbound/app/loadout_screen.cpp; app/loadout_screen.cpp weapon cards; loadout weapon card deltas; loadout preview; render/hud.cpp; src/unbound/serve/config_page/config_page.html

One unit of work: loadout screen focus marker, card polish and combo dirty guard. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **Nothing marks the focused slot in the loadout screen left column**: Nothing marks the focused slot in the left column; the link between the picked combo and the weapon block is only in the player's head. Highlight the focused slot and link it to its pip row.
- [ ] (b) **Loadout screen taste: casings, shared red, 94% opaque panels, ragged labels**: Three casings in one column; INVALID tag and flag warning share one red; no suit/weapon preview (backlog idea, developer's). Menu panels are 94 % opaque so the world grid reads through the number column; picker label widths are ragged.
- [ ] (c) **Loadout weapon cards: menu polish**: Card titles share colour and size with their stat lines; numbers are not in a column; the sword card ("Melee: Sword") has no lines and looks like a placeholder; "Arm: N x Bouncy Explosive" below the cards looks like a malformed card; the left column says "Slot 1", cards say "1:", capacity rows "1 sidearm". Unify.
- [ ] (d) **Weapon card deltas rely on red/green besides the sign**: Deltas are distinguished by red/green apart from the sign: a colour-blind and colour-override risk. Add a non-colour cue (arrow or word).
- [ ] (e) **Preview title colour is a copied literal of hud.cpp's amber**: The preview title colour is a copied literal of `render/hud.cpp`'s amber; name it in a palette constant. Also the `serve/config_page/config_page.html` comment on `loadoutFocusSlot` still says the browser weapon block mirrors `focused_slot`.
- [ ] (f) **Loadout payload combo marks the row dirty when re-picking the current payload**: The "!selected" no-dirty guard is on the category, chassis and deployable combos but not on the payload combo, so re-picking the current payload marks the row dirty. Done when the guard covers the payload combo, with a test.
- [ ] (g) **Loadout name field cuts a long name without an ellipsis**: the name input under the list shows "Extraordinarily Long Loadout Na" with no ellipsis, while the list row above shows the whole name (scene viewer `--loadout 1 --menu loadout` with a long `loadout_1_name`, 720p and 1080p). Done when a long name is either shown whole or visibly truncated.
