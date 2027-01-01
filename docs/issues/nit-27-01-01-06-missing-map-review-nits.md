# Leftovers of the missing-map review

Area: network
Where: `tests/loopback/loopback_harness.hpp` (`HostSpec::map_name`), `src/unbound/shell/connect_progress.hpp` (`ConnectProgress::connected`)

- The harness default `"test"` makes a client leave after a `/mode`, since the host then announces `maps/test.map.ubd`. Default to the path form and adjust the comment; `HostModeCommandReachesAClient` can then drop its own name.
- When the handshake's own Welcome names the missing map, the client leaves with `connected` false although a Welcome arrived. The header says "a Welcome has arrived at least once". Nothing shows it; one sentence fixes it.
- If only the window's load fails while the session thread's succeeds, the window keeps the old map with just a console line.

Done when the first two are fixed and the third is fixed or accepted.
