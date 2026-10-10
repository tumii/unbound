# Scene viewer: spawn slot, spawn placement, ego and bot colours

Area: tools
Where: tools/scene_viewer; tools/scene_viewer/scene_runner.cpp; tools/scene_viewer/scene_runner.cpp `spawnOnSurface` (~120-133), scene_runner.hpp; tools/scene_viewer bots

Let scenes choose where and as whom agents spawn; done when each item below is resolved.

- [ ] (a) Spawn is always the origin, never the map's first spawn zone (`--ego-team`, `--flag-dropped` seed relative to it). Allow spawning at a map spawn zone.
- [ ] (b) Every agent spawns on `defaultSpawnSlot`, so `switch:<largest>@0` in heavy scenes is a no-op and shows no gate. Let scenes choose the spawn slot. (The aim target of `aimTargetFor` already starts at the eye.)
- [ ] (c) `spawnOnSurface` snaps to `classifyVolumeContact`, which sees only terrain layers and regions (`world/volume_sample.cpp` has no structures), so `--spawn-xy` onto a structure puts the suit on the terrain inside it. `scene_runner.hpp` wrongly claims it handles structures. Fix: snap through `spawnSurfaceHeight` like the game's `makeSpawnState`, and correct the header. Workaround: `--spawn air` plus a later `--at`.
- [ ] (d) The scene viewer has no team-0 ego (`--ego-team` accepts 1 or 2 only), the ego player colour is white (so seams glow white in every picture) and there is no head-centred camera. Add the missing options.
- [ ] (e) Scene-viewer bots have no team or player colour, so palettes cannot be compared in a lineup. Give bots team colours.
