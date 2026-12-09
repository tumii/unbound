# The frame assembly's interim shape

Area: shell / frame assembly (phase 9 aggregate)
Where: src/unbound/shell/frame_assembly.hpp; src/unbound/shell/shell.hpp; src/unbound/shell/routing.hpp; src/unbound/app/main.cpp (pieces still assembled there)

- [ ] (b) Still assembled in main: the match HUD view (banners `matchBannerFor` and the team colours from SDL-bound `render/visuals.hpp`; main fills `hud.match` and `overlays.match` into the shell's frame) and the hit marker (`k_hitmarker_duration_ns` lives in the ImGui-bound `render:hud_overlay_tuning`). The chat overlay's lines and window stay with the ImGui drawing. Most of the match HUD block (phase name, queue position, front label, flag status, banner fade) is SDL-free and could move; only the team colours need the SDL palette. Also left in main: the trajectory-preview and ballistic-tilt caches (`preview_cache`, `ballistic_tilt_cache`, `ballistic_tilt_epoch`; they need physics), the launch-time mouselook entry (it builds a `CameraContext` by hand, duplicating the shell's), and the `skiLockFaceNear` fill of `FrameInputs` (physics). AC2 allows only `buildHudState`/`buildFrameScene`/`drawFrame` plus panels in main.
- [ ] (c) The death-zoom pose is computed in the assembly, while the plan has the cameras own every camera override (see 26-10-17-13).
- [ ] (e) `frame_assembly_test` has no case for `updateHudPointer`'s 1 px display clamp (each side of the hit-test size at least 1 px).
- [ ] (f) `routing.hpp`'s `routeEvents` (the frozen-context batch form) has no production caller: only `routing_test` and `app/screen_function_keys_test.cc` use it. Delete it (moving those tests onto `stepShell`/`routeEventStep`) or accept it as a test seam.
