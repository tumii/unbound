# Decide: Do a remote player's turns snap above 120° per snapshot and ease with a 20 ms time constant?
Area: session, netcode
Where: `src/unbound/session/correction_smoother.hpp` `RemoteLookSmoother` (`k_time_constant_ns`, `k_snap_rad`), applied by `SessionViewBuilder::setWorld` (`session/render_smoothing.hpp`)

A joined player watches another player flick, turn around or look up and down: the other's head, gun and wrist laser follow its aim, either as a quick sweep or, for a large turn, as an instant snap.
The joiner draws every other player's look easing toward the newest replicated look by the shortest arc with a 20 ms time constant (`k_time_constant_ns = 20'000'000`), once per published tick; a yaw or pitch gap above 120° (`k_snap_rad = 2π/3`) is shown at once (`correction_smoother.hpp:170-189`). So at the 20 Hz snapshot rate a 180° turn within one snapshot snaps and a slower one sweeps. P-NET-18 shows it.
Options: (1) keep the 120° snap and 20 ms time constant; (2) a longer time constant (smoother, but the drawn aim trails further behind the shots); (3) a different snap threshold (lower: more snaps, less sweeping through a turn the player did not see; higher: 180° turns sweep the long way less often but show as a whip).
