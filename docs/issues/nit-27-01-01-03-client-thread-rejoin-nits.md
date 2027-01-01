# Client thread: leftovers of the rejoin review

Area: network
Where: `src/unbound/session/client_session.hpp` (`runClientThread`), `src/unbound/replay/stream_memory.hpp`

- No test shows that a map-wait re-Hello answered without an agent id renews the mode change baseline, or that a match state received during that wait is shown but not counted. Both run through the code of the tested outage case.
- The recording paragraph of `runClientThread` does not say that the recorder skips `k_roster_batch`, `k_spawn_markers_batch` and `k_stats_batch` and that a completed set is recorded as the whole table.
- `stream_memory.hpp` calls `k_roster`, `k_spawn_markers` and `k_stats` types the host restates; on the wire the host sends their batches.

Done when the two texts are right and the test exists or is dropped on purpose.
