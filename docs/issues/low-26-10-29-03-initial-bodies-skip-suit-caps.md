# Initial and team-0 bodies skip the suit caps

Area: server, rules
Where: `src/unbound/server/game_host.cpp` (constructor: the listen host's initial ego body), `GameHost` first-spawn path for a joiner without a team pick, `setAgentWeapons`

The suit caps gate respawns, first spawns on a played team and ladder promotions. Three bodies pass ungated: the listen host's initial ego body and any pre-composed world body (a duel host can start in light); a duel joiner with no team pick, whose first body lands on team 0 (not a played team) in any suit before `joinQueue` sends it to spectators (its promotion is refused, so it never plays a round in it); and suit changes through `setAgentWeapons` (tutorial). Bots are added through `addAgent` and never refused, but they count toward the caps.

Done when the initial ego body follows the mode's caps, and the team-0 first body cannot carry a capped suit (or the developer accepts both).
