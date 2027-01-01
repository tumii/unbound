# A delayed spectator without the server's new map sees the wrong terrain and no message

Area: network
Where: `src/unbound/session/client_session.cpp` (`adopt_session_info`, the delayed branch), `src/unbound/app/main.cpp` (the announced map load)

By reading; `client_delay_test` pins that the client stays. At a map change `GameHost::changeMap` sends a delayed joiner only the session info, and while delayed the client loads nothing from it. When the delayed picture reaches the new map, the window tries the load once, prints to the console and then draws the new map's players over the old map's terrain until the spectator is live again; only then does it leave with the box that names the map.

Options:
- Leave with `k_map_missing` as soon as a session info received while delayed names a map that does not load, without touching the map in play. Smallest; the spectator loses the last seconds of the old match.
- Leave when the delayed picture arrives at the new map.

Done when a delayed spectator never sees one map's players on another map's terrain and the box names the missing map, with `AMissingMapEndsTheSessionOnceTheClientIsLiveAgain` changed to match.
