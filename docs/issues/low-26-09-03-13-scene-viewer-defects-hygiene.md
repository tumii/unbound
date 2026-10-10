# Scene viewer: debug panel, depth line, config reads, trace

Area: tools
Where: tools/scene_viewer; scene_script.cpp; scene_viewer.cpp; FrameSceneInput; tools/scene_viewer --loadout; tools/scene_viewer front camera; tools/scene_viewer --trace

Fix scene viewer defects and hygiene; done when each item below is resolved.

- [ ] (a) An ImGui 'Player Debug / spectating: free fly' panel is drawn in every frame at t > 0 and never at t = 0; some debug overlay toggles on after the first tick. The viewer should draw no debug UI unless asked.
- [ ] (b) `k_tick_ms` is derived twice (`scene_script.cpp`, `scene_viewer.cpp`); share one. `FrameSceneInput`'s Doxygen does not state the roster `int` to `RenderColor` conversion.
- [ ] (c) `--loadout N` reads the real `configs/` and mints a `player_uid` on a fresh checkout exactly like a game launch. The viewer should not touch user configs.
- [ ] (d) Pre-existing: a yellow grid line is drawn over the suit and floor ignoring depth in the viewer's front camera (`e_kinetic_front_1080`).
- [ ] (e) The scene viewer fills no round ledger, so rounds that end between frames cannot be photographed. Feed it a ledger.
- [ ] (f) `--trace` wrote no file in the scene viewer for the critic's flight batch; cause unchecked. Reproduce and fix.
