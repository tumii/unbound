# Flag arm release written twice

Area: physics, server
Where: `src/unbound/physics/flag_step.cpp` (`releaseFlagArm`, anonymous namespace) and `src/unbound/server/game_server.cpp` (`applyEdits`, the `ResetFlags` branch)

Releasing a carrier's arm (own arm item back, `items_ready` 0, `refill_remaining_ns` 0) is written in both places: the sim's flag step and the `ResetFlags` edit's contract. A change to one can drift from the other.

Done when both call one shared leaf (e.g. `releaseFlagArm` moved into a header both depend on).
