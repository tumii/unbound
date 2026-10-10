# HUD layout and crosshair editor postponed work and nits

Area: hud/ui
Where: render/hud_layout.hpp; browser preview; render/hud_layout.hpp HudColor; browser preview circle; browser panel; ImGui settings menu

One unit of work: hUD layout and crosshair editor postponed work and nits. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **HUD layout postponed features**: Postponed HUD layout work: font type per element; artificial horizon; inheritance indicator; curved bars; crosshair import from file; in-game drag (today only the browser preview drags); preview resize handles rewriting `size=`; unique-name validation across lines (names are labels today); scaling an element's contents beyond font size. Nameplates, spawn markers, attach indicator, hit marker, scoreboard, match banner, join prompt and spawn dialogs are not layout elements and keep their old code paths.
- [ ] (b) **HudColor operator== lost [[nodiscard]]; circle border=0 stroke**: `HudColor`'s defaulted `operator==` lost the `[[nodiscard]]` the old free operators had. The browser preview strokes a `circle` even at `border=0` (1 px, cosmetic).
- [ ] (c) **Crosshair editing: in-game ImGui editor and parse-error line**: Add in-game ImGui crosshair editing and an in-game error line for crosshair parse errors (currently only the browser panel edits crosshairs).
