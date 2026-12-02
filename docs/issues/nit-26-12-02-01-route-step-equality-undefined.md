# Route stepper: "equal results and next runs" has no checkable meaning

Area: tools
Where: `src/unbound/route/route_follow.hpp` (`stepRouteRun`, `RouteStepResult`, `RouteRun`), `tools/route_search/route_follow_test.cc` (determinism test)

`stepRouteRun` promises that equal runs give equal results and equal next runs, but `RouteStepResult`, `RouteRun`, `WorldState`, `PlayerState` and `WorldStepEvents` have no `operator==`. The determinism test therefore compares a hand-picked subset (positions, velocities, energy, shield, armor, flags, controls, event counts); arm, grapple, melee, projectile contents and the other event vectors are unchecked.

Done when the claim names what "equal" covers (or a whole-state comparison exists) and the test pins it.
