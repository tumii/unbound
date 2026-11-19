# A late round's launch is cleared from the produced tick's body

Area: physics (launch clearance)
Where: `src/unbound/physics/world_step.cpp` (both `clearLaunchStart` calls), `src/unbound/physics/launch_clearance.hpp` (`\pre`)

For a late authored fire or throw (up to `k_action_late_window_ticks` = 20), `basis.origin` is the client's muzzle at `action.tick`, but `launchSafePoint` reads `agent.live.body.prev_position` at the produced tick. A shooter that moved metres in between gets its hops checked along a path that has nothing to do with the shot: an unrelated wall can block it (the round then starts on the current axis, metres from where it was fired, and is caught up from there), and a really blocked shot can pass. The client predicted the shot from its own tick-start feet, so client and server can disagree near walls. Replay determinism and decide/apply equivalence hold.

Done when a late round is cleared from the author's body at `action.tick` (or the catch-up path otherwise matches what the client predicted), with a test of a shooter that moved past a wall within the late window.
