# Panel queries take two round trips

Area: serve, net
Where: `src/unbound/serve/config_server.cpp` (`queryGameServer`, `queryOutOfBand`, the shared `awaitQueryReply`)

Every browser-panel query opens a fresh UdpChannel on a fresh port, so it pays the token challenge first: two round trips per /query, /overview and /overview_terrain, and the watch view's /overview budget is 400 ms against a 500 ms poll. On a slow link the watch can miss polls.

Done when the panel keeps one channel (and its learned token) per watched server address, so a query takes one round trip, or the developer accepts the two.
