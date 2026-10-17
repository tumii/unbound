# The cameras module still has several entry points

Area: shell / cameras (phases 6 and 9)
Where: src/unbound/shell/cameras.hpp; src/unbound/app/main.cpp (camera call sites, `deathZoomPose`)

The plan's camera API is one `updateCameras(...) -> CameraOutput` (`relative_mouse`, `reset_map_view`, `request_backend_swap`, `listener`, `camera_override`) with `CameraRequest` kinds for the death zoom. Because the camera code still sits between main's death, funnel and controls code, it runs as `applyBackendSwap`, `beginCameraFrame`, `applyCameraCommands`, `updateCameraLook`, `updateWatching`, `updateListener` and `stepSpectatorCamera` at their old points in the frame; `pending_backend_swap` and `pending_spectator_commands` are state fields, the death-zoom start is `startDeathZoomCamera`, and the death-zoom pose is still built in main.

- [ ] Collapse the entry points into `updateCameras` with the plan's outputs once death, funnel and scene have moved, and write its test contract (plan, phase 5 tests).
- [ ] `controls`' `ControlsContext` takes `view_mode`, `look` and the slice yaw as fields; take `CameraState` instead.
- [ ] `server_main` links `shell:view_policy`; consider whether `sliceViewAllowedByClamp` belongs outside the client shell.
