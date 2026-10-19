# Scene scripts on the viewer stage

Area: tools
Where: `tools/scene_viewer/scene_map.hpp` (`resolveSceneMap`), `tools/scene_viewer/scenes/*.sh`

On the default map the ego stands on the 1 m pillar while other agents stand on the hills, so scripts that compare agents side by side or aim at a nearby agent no longer show what their header says (read from the scripts, not run).

- [ ] (a) Height lineups: `body_a_three_suits.sh`, `mannequin_a_lineup.sh`, `suit_mesh_a_three_suits.sh`, `deep_plates_b_lineup.sh`, `anatomy_a_undersuit.sh`, `suit_shading_b_flying.sh`. Pass `--map flat` or place the agents on the stage.
- [ ] (b) Ego aims or throws at a nearby agent: `shock_lance_a.sh`, `boom_blaster_a_fire.sh`, `color_b/c/d`, `hurt_ring_a`-`d`, `shield_flash_a`-`d`, `trace_*`, `death_debris_a`, `suit_mesh_d_death`, `hover_mine_d`, `marker_fix_a`. Check each and pass `--map flat` where the pillar breaks it.
- [ ] (c) Nit: `tools/scene_viewer/scene_map_test.cc` has an inline comment in a test body.

Done when every listed script shows what its header says.
