# A flag grabbed in warmup and carried into live earns no carrier credit

Area: rules, stats
Where: `src/unbound/rules/match_stats.cpp` (`foldGrab`), the fold gate in `GameServer::tick` (`src/unbound/server/game_server.cpp`)

The match-stats fold runs only on steps that begin in the live phase, and warmup to live does not reset flags. A CTF flag grabbed during warmup and still carried when the match goes live never sets the carrier's `carried_flag` life record, so killing that carrier in live credits no `carrier_kills` and no `carrier_assists`, and damage dealt to them counts as ordinary damage.

Done when a flag carried across warmup to live is known to the fold as carried (seeded from the world's flags when a live phase begins), or flags reset at that transition.
