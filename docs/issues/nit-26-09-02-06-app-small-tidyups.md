# App tidy-ups: placement of helpers, spawn helper

Area: config/front-end
Where: app/main.cpp:nearestFacingNormal, physicsCapsuleForSuit; egoContextFrom; app/session.hpp:makeSpawnStateOnSurface

Small cleanups in `app/`; done when each item below is resolved.

- [ ] (a) `nearestFacingNormal` and `physicsCapsuleForSuit` sit in `app/main.cpp` with `//` comments. Move them next to `egoContextFrom` once `shell:ego_context` may depend on `physics:sim`, and give them `///` docs.
- [ ] (b) `makeSpawnStateOnSurface` in `session.hpp` is still used by `makeSpawnState` and `session_test.cc`; fold it into `makeSpawnState` if it has no separate purpose.
