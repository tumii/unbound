# The client's frame at the snapshot tick can differ from the server's history entry after host edits between ticks

Area: netcode
Where: `src/unbound/server/game_server.cpp` `GameServer::tick` (history record at the end of the tick), `src/unbound/session/game_host.cpp` (spawn-on-promotion, `resetAgent`, teleports after `m_server.tick`), `src/unbound/client/game_client.cpp` `applySnapshot` (the `judge` frame at S)

The server records its history entry at the end of `GameServer::tick`, while the host may change the world between ticks: it spawns or resets agents, adds and removes bodies, and teleports. A snapshot built after such a change carries the changed world, so the client judges a late round's catch-up step at S against agents the server's frame at S holds elsewhere or not at all. A late round's verdict can then differ between client and server at tick S, for agents changed between ticks, until the next snapshot corrects it. Not confirmed where the host builds snapshots relative to these edits.

Done when the snapshot of tick S and the server's history entry at S hold the same agents (the host's between-tick edits recorded into the history entry or snapshotted after the next tick), with a test of a late round whose catch-up meets an agent the host reset between ticks, judged alike on server and client.
