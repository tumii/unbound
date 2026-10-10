# Ballistic aim nits: data placement, tolerances, Doxygen pointer

Area: docs
Where: src/unbound/physics/ballistic_aim.hpp, ballistic_aim_test.cc

`BallisticFlight` data sits beside the algorithms in `ballistic_aim.hpp`; the tolerances (1 degree, 0.5 %, max(1.5 m, 5 %)) have no header anchor; the `stepWorld` Doxygen pointer names `physics_world.hpp` but it lives in `world_state.hpp`; `wideFlatFloor()` is local to `ballistic_aim_test.cc` and reaches into `map_fixtures_detail` (move to a shared fixture).
