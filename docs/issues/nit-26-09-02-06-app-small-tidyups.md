# App tidy-up: fold the spawn helper

Area: config/front-end
Where: app/session.hpp:makeSpawnStateOnSurface

Small cleanup in `app/`; done when the item below is resolved.

- [ ] (b) `makeSpawnStateOnSurface` in `session.hpp` is still used by `makeSpawnState` and `session_test.cc`; fold it into `makeSpawnState` if it has no separate purpose.
