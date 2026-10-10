# Scene grammar: yaw, tokens, dash, aim, marker arm

Area: tools
Where: grenade= token helper, resolveLoadout; scene runner grammar (--agent yaw=, move:f, --grenade/grenade=); scene grammar (dash); aim_at (tools/scene_viewer); tools/scene_viewer/scene_script.cpp (~l.276)

Fix scene script grammar inconsistencies; done when each item below is resolved or documented.

- [ ] (a) `grenade=` tokens on `--agent` fall back silently to bouncy:explosive (the token helpers' contract), unlike `weapons=` which rejects unknown names. The ego's grenade still comes from `resolveLoadout` (saved config), scripted agents from `grenade=` - a latent asymmetry for `--loadout >= 1` scenes.
- [ ] (b) `--agent yaw=` sets the spawn facing only; `move:f` follows the input's view yaw (0 unless `look:`/`aim_at`), so a scripted agent with `yaw=180` walks into the wall behind it. An unknown `--grenade`/`grenade=` chassis token (`hover_mine`) silently becomes bouncy:explosive. Make yaw consistent and reject unknown tokens.
- [ ] (c) A bare `dash@<ms>` does nothing in the scene viewer; a dash needs a direction held (`move:f:60@480,dash@500`). Document in the scene grammar or make bare dash work.
- [ ] (d) The scene viewer cannot aim off the view ray (`aim_at` turns the view).
- [ ] (e) `--agent arm=` accepts grenade/protector/weapon/grapple but not `marker`, so two teams' markers cannot be compared in one shot. The back/third cameras follow the ego, so a sidestep after placing moves the deployable out of frame. Add `marker` to `arm=` and a fixed world camera (`--camera-at x,y,z,yaw,pitch`).
