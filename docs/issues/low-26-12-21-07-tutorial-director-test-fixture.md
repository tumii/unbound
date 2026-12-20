# No test fixture runs the tutorial director in local play

Area: testing (session)
Where: `src/unbound/session/local_session.hpp` `runPhysicsThread`; `src/unbound/testing/`

The death respawn's tutorial exception (a tutorial death gets no death respawn) is untested: a `TutorialDirector` on `maps/ubd_tutorial.map.ubd` gave the ego no body within 2 s, and without `app_in` the thread dereferences a null default. Also untested through `runPhysicsThread`: the remembered spawn request kept across `/map` and `/restart`. Done when a fixture in `src/unbound/testing/` runs local play with the tutorial director, and both cases are tested.
