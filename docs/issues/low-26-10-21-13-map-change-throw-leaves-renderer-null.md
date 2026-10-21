# Map change: a throw after the renderer reset leaves it null

Area: app
Where: `src/unbound/app/main.cpp` (server map change: `renderer.reset()`, `buildOverviewTerrain`, `buildOverviewStructures`, `flagStandObjectives`, `maxTerrainHeightMm`, `make_renderer`)

- [ ] On a server map change the renderer is reset before the map is replaced (so no renderer worker outlives its map), then the overview builders and `make_renderer` run. If any of them throws, the catch logs and `renderer` stays null, and every later use of `renderer` is unguarded: a crash. A failed `loadMap` is safe (it runs before the reset). Either build everything that can throw before the reset, or recreate a renderer (or leave the session) in the catch.
