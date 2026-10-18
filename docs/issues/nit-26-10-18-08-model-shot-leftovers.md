# Model shot: framing and overlay switch leftovers

Area: app, serve
Where: `src/unbound/app/model_shot.cpp` `runModelShot` (`hud.modal_open = true`); the model tab presets in `src/unbound/serve/config_server.cpp`

Done when each item is fixed or accepted.

- [ ] (a) In the back and three-quarter presets a carried flag's cloth touches or crosses the top edge (the flag is nearer the camera from behind); the front default fits it.
- [ ] (b) The shot hides nameplate, health bar and flag markers by drawing its HUD state as `modal_open`, a flag documented as "a modal window sits over the game"; a later change that dims the world under a modal would silently change model shots. A named "no overlays" switch would make the intent explicit and testable (today only the rendered frame shows it).
- [ ] (c) The spec has no team field, so the suit cannot be previewed in its team colours (CORE, DEEP); its "body colour" is the player colour, which only tints accents, so the field reads as promising more than it does. A team field (and labelling the colour field as the player colour) would show the suit as it plays.
