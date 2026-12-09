# Spectator HUD lists, config menu errors and hit-test size

Area: hud/ui
Where: drawConfigMenu; spectator HUD lists; spectator list

One unit of work: spectator HUD lists, config menu errors and hit-test size. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **No player/spectator switch in the config menu**: The in-game config menu lists 128 hud rows with no player/spectator switch.
- [ ] (b) **Spectator HUD polish: name clipping, bar ladder, no speed unit, dial buttons**: Names clipped at 16 characters without an ellipsis; bar triples of neighbouring rows blend into one ladder; no speed unit; lists keep full height with few rows; dial buttons about 2 px off the transport's centre and a tiny '-'; colours use the canonical team hue (a future colour-override hook).
- [ ] (c) **8 rows fit only at the default font 16; larger font drops rows**: 8 rows fit only at the default font 16 (230 of 240 px); a larger `font=` drops rows (the '+N' hint shows it).
