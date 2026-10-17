# Camera override ownership and camera leftovers

Area: shell / cameras
Where: src/unbound/shell/cameras.hpp; src/unbound/shell/frame_assembly.cpp (death-zoom pose); src/unbound/shell/controls.hpp (`ControlsContext`); src/unbound/app/BUILD.bazel (`server_main`)

The cameras keep per-step entry points behind `shell::stepShell` (the accepted module shape). What remains of the plan's camera design:
- [ ] (a) The death-zoom pose is computed in the frame assembly from `DeathState::death_zoom`, while the plan has the cameras own every camera override (a camera-owned `zoom_start` with a `k_end_death_zoom` request); two `CameraRequest`s reach the cameras per frame (the kill-cam one before death, the zoom start after it).
- [ ] (b) `ControlsContext` takes `view_mode`, `look` and the slice yaw as fields; take `CameraState` instead.
- [ ] (c) `server_main` links `shell:view_policy`; consider whether `sliceViewAllowedByClamp` belongs outside the client shell.
