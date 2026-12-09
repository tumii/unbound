# A fixed-camera replay capture switches HUD layout at a kill

Area: replay capture, hud
Where: `src/unbound/app/main.cpp` (capture HUD set applied through `applyCaptureHud`); the layout choice per frame in `src/unbound/render/hud.cpp`

Capturing drop replay 212413, 1283200–1283600, with `tools/capture/advent/03/gameplay_fast.track.ubd` (a fixed `pose` camera), the HUD changes between frames 32 and 34, at the kill: the score panel loses its grey box, the kill-feed text grows larger and the name plates disappear. The pose camera follows no player, so the layout should not depend on who is alive.
Done when a capture through a fixed pose camera keeps one HUD layout across a kill, checked on that range.
