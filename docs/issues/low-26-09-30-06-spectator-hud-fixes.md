# Spectator HUD lists, config menu errors and hit-test size

Area: hud/ui
Where: drawConfigMenu, hud_layout.errors; spectator HUD lists; spectator list; spectator HUD hit test

One unit of work: spectator HUD lists, config menu errors and hit-test size. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **In-game config menu reports 0 errors while spectator lines are broken; no player/spectator switch**: The in-game config menu passes only `hud_layout.errors` to `drawConfigMenu`: it reports '0 errors' while spectator lines are broken, and lists 128 hud rows with no player/spectator switch.
- [ ] (b) **Spectator HUD polish: name clipping, bar ladder, no speed unit, dial buttons**: Names clipped at 16 characters without an ellipsis; bar triples of neighbouring rows blend into one ladder; no speed unit; lists keep full height with few rows; dial buttons about 2 px off the transport's centre and a tiny '-'; colours use the canonical team hue (a future colour-override hook); HUD is 1:1 pixels at 1080p.
- [ ] (c) **8 rows fit only at the default font 16; larger font drops rows**: 8 rows fit only at the default font 16 (230 of 240 px); a larger `font=` drops rows (the '+N' hint shows it).
- [ ] (d) **Hit test uses ImGui's DisplaySize, drawing the renderer's size; press gate omits connecting**: Hit test uses ImGui's DisplaySize, drawing the renderer's size; they could differ on resize. The press gate does not exclude `connecting`, while drawing does. `HudState::spectator_layout` is only read by the score gate.
