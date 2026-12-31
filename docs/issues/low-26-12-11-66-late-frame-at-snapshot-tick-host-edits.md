# The client's frame at the snapshot tick can differ from the server's history entry after host edits between ticks

Area: netcode
Where: `src/unbound/server/game_server.cpp` `GameServer::tick` (history record at the end of the tick), `src/unbound/server/game_host.cpp` `GameHost::tick` (`spawnPromoted`, `respawnForLive`, `respawnDead`, `respawnRoundEnd` after `m_server.tick`, then `makeSharedSnapshot`), `src/unbound/client/game_client.cpp` `applySnapshot` (the `judge` frame at S)

By reading, not seen in play. The server records its history entry at the end of `GameServer::tick`. After that call and before it cuts the snapshot of the same tick, `GameHost::tick` gives bodies to promoted, dead and round-start players through `GameServer::resetAgent`, which does not touch the history. So the snapshot of tick S holds these agents at their new places, while the server's history entry at S holds them at the old ones or not at all. The client judges a late round's catch-up step at S against the snapshot's agents, the server against its history. The verdict can then differ for these agents until the next snapshot corrects it.
Spawn requests handled in `GameHost::poll` are not affected: they come after the snapshot of S is cut, so both sides lack them at S.

Done when the snapshot of tick S and the server's history entry at S hold the same agents (the edits recorded into the history entry, or made before it is recorded), with a test of a late round whose catch-up meets an agent the host reset after the step, judged alike on server and client.
