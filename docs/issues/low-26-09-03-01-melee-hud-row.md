# Melee HUD row: look, cooldown and energy-cost cue

Area: hud/ui
Where: render/hud.cpp weapon rows; render/hud.cpp; render/hud.cpp melee row, energy bar

One unit of work: melee HUD row: look, cooldown and energy-cost cue. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **Weapon HUD: melee and grenade rows look different from the guns**: The user wants the melee and grenade rows to look different from the gun rows; today the arm row is a plain extra row. Ask the developer for specifics, then implement.
- [ ] (b) **No HUD cooldown indicator for melee**: There is no HUD cooldown indicator for melee. Add one to the melee row.
- [ ] (c) **Dimmed melee row keeps a full-white name; no cue below energy cost**: The dimmed melee row keeps a full-white name; a press below the energy cost gives no cue near the crosshair, and the energy bar has no mark at the cost. Dim the name and mark the cost on the bar.
