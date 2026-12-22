# A delayed player's client can keep an old team

Area: network
Where: `src/unbound/server/game_host.cpp` (`resetTeamsForNewMode`, `applyTeamRequest`)

By reading. (1) A mode change that drops the team of a delayed player (ctf to roam, four teams to two) tells its client nothing; the client publishes the old team until its next team request, a body or a new Hello, so colours, HUD and side filter are wrong meanwhile. (2) A joiner without an agent id that picks two teams, or a team and then Auto, within one round trip can keep the first answer's team until its body.
Done when the client's team follows in each case, with a client test.
