# Fix railgun colour and model readability

Area: render-3d
Where: railgun colour; idle railgun, held pose; railgun colour (33,157,166), side camera yaw; large weapon rail, claws, impaler L colour

Railgun model/colour and teal stacking. Done when each item below is fixed or decided.

- [ ] (a) [railgun colour] The railgun body is the same cyan as the team plate, the visor/hand emissive and the slug's effect colour; at nameplate height it reads as UI and would not survive a colour override.
- [ ] (b) [idle railgun, held pose] The idle railgun is a thin bar in the beam's own cyan and may read as a beam fragment at range (no shot beyond 4 m); `--camera top` shows only the crown of the head at this distance; no byte-identity pin for the held pose; parameter named `aim_dir` instead of `heading`. Taste: HUD fps/ms counters sit on the held railgun in first person; orange ammo pips on a cyan weapon.
- [ ] (c) [railgun colour (33,157,166), side camera yaw] The held railgun model, nameplate bar and beam are three teal shapes stacked at head height (weapon and beam share RGB (33,157,166)); the critic also reads the held railgun as drawn above the helmet instead of in the hand in `--camera side` (side forces the rendered yaw, so pose and shot disagree by 90 degrees there - check in game first). Taste: constant screen-space beam width gives no range cue; from behind the shooter the beam is about 50 px.
- [ ] (d) [large weapon rail, claws, impaler L colour] Art direction (developer): the rail does not read as its own part (weapon tone, 20 mm under a 240 mm envelope) and the claws read as a narrow U-fork about a third of the gun's width, not 'broader'; impaler L's suit-like colour hides the clamp completely.
