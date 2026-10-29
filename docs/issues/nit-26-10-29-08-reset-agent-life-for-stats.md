# GameServer::resetAgent: no promise whether an in-place reset keeps the life for match stats

Area: server, rules
Where: `src/unbound/server/game_server.hpp` (`resetAgent` Doxygen), `src/unbound/server/laser_spotting_smoke_test.cc`

The match-stats fold ends a life only when the agent is absent from a step's `after`, so a `resetAgent` on a living agent keeps its `LifeRecord` (spotters, carrier credit). No header says so; `laser_spotting_smoke_test` teleports a marked carrier with `resetAgent` and relies on it, as does `game_server_test`'s capture test.

Done when `resetAgent`'s Doxygen states whether an in-place reset continues the life for stats (one sentence), or the smoke tests stop depending on it.
