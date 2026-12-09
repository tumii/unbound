# Move session tuning constants into GameConfig

Area: config/front-end
Where: src/unbound/session/local_session.cpp (k_simulated_ping_ms; `k_client_lead_ticks` in the local session loop), session/session_tuning.hpp (k_snapshot_hz), src/unbound/session/client_session.cpp (the client constants), interp delay, correction-smoother knobs (session/correction_smoother.hpp)

Move the compile-time session tuning constants into `GameConfig`; done when they are configurable at run time (one issue reported twice, details unioned).

- [ ] (a) `k_simulated_ping_ms`, `k_snapshot_hz` and `k_client_lead_ticks` are compile-time constants in `session/local_session.cpp`, `session/session_tuning.hpp` and `session/client_session.cpp`. Move them into `GameConfig` with the keybindings/resolution/map path. The lead should eventually come from a measured RTT. Done when they are configurable at run time. Decided: only `k_simulated_ping_ms` becomes a run-time `GameConfig` field now; `k_snapshot_hz`, `k_client_lead_ticks`, the interpolation delay and the smoother knobs stay compile-time until a player needs them.
