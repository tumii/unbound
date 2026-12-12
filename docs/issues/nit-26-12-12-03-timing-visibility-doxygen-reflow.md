# Input-timing Doxygen reflowed badly; stress harness uses its own tick length

Severity: nit. Area: server, session, tests (input timing).

- `GameHost::takeJoinerInputTimings` (`src/unbound/server/game_host.hpp`) and `GameServer::lateCoastedTicks` (`game_server.hpp`): the formatter left single words alone on comment lines inside bullet lists.
- `runDedicatedServer` (`src/unbound/session/dedicated_server.hpp`): the added sentence re-wrapped the rest of the paragraph and left a short orphan line.
- `tests/stress/stress_harness.cpp`, the "Input timing:" line converts ticks to ms with the harness's own `k_tick_ns` rather than `k_physics_tick_ns`.
