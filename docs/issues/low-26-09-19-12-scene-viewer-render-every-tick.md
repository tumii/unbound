# Scene viewer: render every tick

Area: tools
Where: tools/scene_viewer; scene viewer (--at, --weapons, --menu loadout)

Fix scene viewer frame timing; done when it renders every tick (capturing only at `--at` times).

- [ ] (a) The viewer renders only at `--at` times and a rail slug lives one tick, so a scene must list the fire ms in `--at` or no beam is ever cached. Fix viewer-side: render every tick, capture at `--at`. Also `jet:<ms>` does not lift the agent in scene_viewer or scene_trace (z stays 0 for 1800 ms; not root-caused).
- [ ] (b) `--weapons` never reaches `--menu loadout` (it opens the config's own loadouts), so the g_loadout_focus shots are byte-identical to the unfocused ones.
- [ ] (c) The scene viewer renders only at shot times, so a scene where something vanishes must render the frame before it (the first debris scene started one frame late and drew no debris); rendering every tick without saving would remove the trap. The far camera stays inside the map bounds (a 60 m view came out at ~25 m; --distance 3500 vs 6000 and 20000 vs 50000 rendered byte-identical frames).
