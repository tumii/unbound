# The death module's interim hand-offs to main

Area: shell / death (phase 7 funnel, phase 9 aggregate)
Where: src/unbound/shell/death.hpp; src/unbound/shell/funnel_state.hpp (`FunnelContext::make_body`); src/unbound/app/main.cpp

Interim pieces of the death module the plan does not define:
- [ ] (d) A latched release followed by SpawnNow / KillCamSpawnNow / a ready KillCamSkipAndRelease leaves `spawn_release_latched` set (`releaseSpawn` does not clear it), so a still-held, ready next view could fire a second `SpawnReleaseRequest`. Behaviour is as before the move; not reproduced.
- [ ] (e) `death_test`: no test for a waiting crater zoom handed over by a kill-cam ending on its own or dropped by a dismissal, the zoom-out ending, KillCamSkip/KillCamSkipAndRelease with no kill-cam, a death edge during a kill-cam, the after-death clock clearing; `KillCamSessionWaitsOutTheGraceThenLands` does not observe the land.
- [ ] (f) A published spawn's body comes from `FunnelContext::make_body` (from `FrameInputs::make_body`), a function pointer main fills with `makeSpawnState`; GUIDELINES allow runtime polymorphism only when strictly necessary. `makeSpawnState` lives in `src/unbound/rules/spawn_state.hpp`, which the shell may reach (`shell -> rules`): call it from the shell, or complete the request in app at publish time.
