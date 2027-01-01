# A spectating joiner's spawn refused for its suit still reserves a spot

Area: server
Where: `src/unbound/server/game_host.cpp` (`GameHost::placeSpawnRequest`)

In a mode without teams with a suit cap, a joiner without an agent id whose last team request was to spectate sends a non-reserve spawn request, and the full cap refuses its suit. It gets no body, but its spawn marker is recorded and keeps every player away from that spot. A later reserve-only request does not move the marker. It goes at the next spectate request, a refused player place, a map or mode change or a disconnect.
The `ffa` and `roam` presets set no suit cap, so it needs a server with a cap of its own. The header documents the behaviour and `game_host_places_test` pins it.

Done when a joiner that spectates and has no body holds no spawn marker, or the behaviour is accepted.
