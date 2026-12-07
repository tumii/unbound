# The scene viewer cannot show colour-scheme or side tints

Area: tools, render
Where: `tools/scene_viewer/scene_viewer.cpp` (palette built from `ColorSettings{}` with a spectator `ColorViewer`), `tools/scene_viewer/scene_runner.cpp` `loadSceneConfig`

The viewer ignores the colour keys of `UNBOUND_CONFIG_DIR`'s game.cfg and views as a spectator, so every round falls in the neutral relation: shots at 0 %, 50 % and 100 % own/enemy projectile override are byte-identical (`generated/sv/projectile-team-tint/`). No art review of side tints is possible.
Done when the viewer builds its palette from the loaded config and the ego's agent and team, and a 50 % override shot differs from the default.
