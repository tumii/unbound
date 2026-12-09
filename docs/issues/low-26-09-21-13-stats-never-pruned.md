# GameServer::m_stats is never pruned

Area: server/modes
Where: GameServer::m_stats (src/unbound/server/game_server.cpp)

`m_stats` is kept for all agent ids ever seen, plus one archived row per uid-bearing player that has disconnected; a long-lived dedicated server with many distinct players accumulates entries forever. Bound both maps.

Decided: drop departed rows at the next match reset (they stay for the current scoreboard).
