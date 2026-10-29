# A local-play respawn restarts the match

Area: app, rules
Where: `src/unbound/app/session.cpp` (local-play respawn: a new `GameServer` plus `setModeRules`); related issue 26-08-04-12

In local play (`./play` without `--host`/`--connect`) every ego respawn rebuilds the world and the server and calls `setModeRules`, which puts the match back to warmup and refills `team_scores` from the starting scores. In TDM every death of the ego refills both teams' lives and restarts warmup, so the "no lives left" refusal practically never fires locally; bots are re-bodied too. Kills scoring was reset the same way before team lives existed. Team-lives playtests run under `--host` until this is fixed.

Done when a local-play respawn keeps the match (phase, clock, scores, lives, ladder) and only re-bodies the ego.
