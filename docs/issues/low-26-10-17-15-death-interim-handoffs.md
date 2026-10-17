# The death module's interim hand-offs to main

Area: shell / death (phase 7 funnel, phase 9 aggregate)
Where: src/unbound/shell/death.hpp; src/unbound/app/main.cpp (`publish_respawn`, `apply_death_effects`)

Until the funnel module exists, death reaches main through three interim pieces the plan does not define:
- [ ] (a) `HeldRespawnPublisher` (`std::function<bool()>`) calls main's `publish_respawn`; GUIDELINES allow runtime polymorphism only when strictly necessary. Replace it with the funnel module (or a template parameter), which also makes "issues one held RespawnRequest at the remembered spot" testable in `death_test`.
- [ ] (b) `DeathEffects` asks main to change the funnel's pick state (`have_live_pick`, `map_pan_active`, `map_edit_mode`, map view reset, spawn-exit nag) and `DeathContext` carries camera values (`death_point_mm`, `death_yaw_rad`); retire both for `FunnelState`/`CameraState` parameters.
- [ ] (c) The plan's single `updateDeath(... span<ShellCommand const> ...)` is split into `beginDeathFrame`, `applyDeathCommand`, `killcamCameraRequest` and `updateDeath`, and `DeathState` carries this frame's `killcam_on`/`killcam_skip_allowed`; fold them with the aggregate.
- [ ] (d) A latched release followed by SpawnNow / KillCamSpawnNow / a ready KillCamSkipAndRelease leaves `spawn_release_latched` set (`releaseSpawn` does not clear it), so a still-held, ready next view could fire a second `SpawnReleaseRequest`. Behaviour is as before the move; not reproduced.
- [ ] (e) `death_test`: no test for a waiting crater zoom handed over by a kill-cam ending on its own or dropped by a dismissal, the zoom-out ending, KillCamSkip/KillCamSkipAndRelease with no kill-cam, a death edge during a kill-cam, the after-death clock clearing; `KillCamSessionWaitsOutTheGraceThenLands` does not observe the land.
