# A player out of team lives gets a body by rejoining or switching team

Area: server, rules
Where: `src/unbound/server/game_host.cpp` (first `k_spawn_request` path, `addAgent`), `assignTeam`

The team-lives refusal applies only to a respawn: a first spawn is never refused, by design for mid-match joiners. A player whose team is at 0 lives can disconnect and reconnect (a new agent id, so a first spawn) or switch to a team with lives and spawn there, which lets one player keep playing after the team is out or move lives between teams.

Done when a rejoining uid inherits its team's lives state and a team switch in live onto another team does not escape the rule, or the developer accepts the loophole.
