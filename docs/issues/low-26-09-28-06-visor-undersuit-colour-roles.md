# Give visor and undersuit colours their own roles

Area: render-3d
Where: suit visor colour (effect_color); suit mesh mode undersuit

Visor and undersuit tones should not depend on team tint. Done when each item below is fixed or decided.

- [ ] (a) [suit visor colour (effect_color)] The visor takes `effect_color` (grey for bots, blue for team 2), so the facing of other players is unreadable at 9 m and beyond and would break under an all-enemies-one-colour override. Give the visor a contrasting colour independent of the team tint.
- [ ] (b) [suit mesh mode undersuit] The undersuit in mesh mode reads darker than the body colour, also on the first-person forearms. The tone belongs to the colour plan (`add-advanced-customizable-color-handling`).
