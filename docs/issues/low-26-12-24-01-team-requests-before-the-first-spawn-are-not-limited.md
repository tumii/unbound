# Team requests before the first spawn are not rate limited

Area: server
Where: `src/unbound/server/game_host.cpp` (`GameHost::handleDatagram`, the `k_team_request` case; `applyTeamRequest`)

A joiner with an agent id takes a token from `team_bucket` for each team request; one without an id is served at once, every time.
While no player place is free, each such request queues two reliable messages (`k_players_full_line` and a forced `k_team_assigned`) to that same joiner, so a client that repeats it fills its own reliable outbox.
Nobody else is affected. By reading.
Related: 26-12-22-36, 26-12-22-09.
Done when requests without an id go through the same limit, with a test.
