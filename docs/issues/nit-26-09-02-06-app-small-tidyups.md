# App tidy-ups: unused spawn helper, placement of helpers, named constants

Area: config/front-end
Where: app/main.cpp:nearestFacingNormal, physicsCapsuleForSuit; egoContextFrom; app/tutorial_director.cpp:389; boss test; app/session.hpp:makeSpawnStateOnSurface

Small cleanups in `app/`; done when each item below is resolved.

- [ ] (a) `nearestFacingNormal` and `physicsCapsuleForSuit` sit in `app/main.cpp` with `//` comments. Move them next to `egoContextFrom` once `app:ego_context` may depend on `physics:sim`, and give them `///` docs.
- [ ] (b) `tutorial_director.cpp:389` converts the respawn delay with a bare `* 100.0`; the boss test uses an unstated `k_boss_launch_ticks + 1000` cycle. Give both named constants.
- [ ] (c) `makeSpawnStateOnSurface` in `session.hpp` has no tutorial caller any more; remove it if it has no other user.
