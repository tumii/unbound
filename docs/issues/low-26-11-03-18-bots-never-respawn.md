# Bots never respawn

Area: server, app
Where: `src/unbound/session/local_session.cpp` (local thread) and `src/unbound/session/host_session.cpp` (host thread): only the ego's respawn request is served, `GameServer`

A killed bot gets no new body until the map restarts, locally and on the host; a `k_lives` team of bots is never out while it has lives. Local play now respawns the ego in place (`session/local_respawn.hpp`), which makes this visible in local team-lives matches too: the killed bot stays down.

Done when bots respawn through the same spawn gate as humans, or the developer accepts it.
