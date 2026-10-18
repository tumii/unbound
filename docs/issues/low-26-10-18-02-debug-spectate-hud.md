# Debug spectate: no aim HUD while driving your own body

Area: shell, hud
Where: `src/unbound/shell/frame_assembly.cpp` `assembleFrame` (debug spectate sets `scene.ego_has_body = false`); `src/unbound/render/renderer3d_impl.cpp` `aim_hud`/`crosshair_hud`, F3 overlay, attach indicator, flag markers, minimap heading

In debug spectate (F5 in play) the ego is drawn as an agent through `ego_has_body = false`, which also switches off every ego-only HUD piece. Done when each item below is fixed or decided by the developer.

- [ ] (a) In a third-person follow of yourself (body route full: you still move and fire) the crosshair and aim HUD are hidden; only a first-person follow shows the crosshair. A centre crosshair would also not match the body's aim, which runs along the eye ray (`ownLookAim`), not the chase camera's.
- [ ] (b) Side effects nobody chose: the F3 debug overlay and the attach indicator are not drawn; in free fly, top view and flights the gameplay HUD is off; flag CAPTURE/RETURN markers follow the spectator rule (agent 0 on `k_spectator_team`); the minimap heading override drops.
