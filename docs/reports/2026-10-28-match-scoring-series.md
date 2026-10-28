# Run log: match scoring series (2026-10-28)

Next: D10, O4

Plans, in merge order: laser-mark, match-stats, mode-scoring, suit-limits (a strict chain; each names the previous as a prerequisite).

## Decisions taken without the developer

- D1: Serial order laser-mark, match-stats, mode-scoring, suit-limits, from the plans' sequencing sections; no second coder slot, since each plan needs its predecessor landed.
- D2: Committed the five new plan files to `main` so worktrees see them; the developer's uncommitted edit of `docs/backlog/game-modes-and-scoring.md` is left untouched, and merges proceed beside it (it is a backlog draft, not a playtest in progress).
- D3: No debt-critic run offered: the last one (2026-10-21) is within two weeks.
- D4 (developer's word): laser-mark parked over its sim cost; match-stats runs with marker-turret spotting only, wrist-laser spotting filed as issue low-26-10-28-11 for when a revised laser plan lands.
- D5: Match-stats accuracy eligibility: the plan's payload rule left out every bullet weapon (pistol, shotgun, ball launcher, chaingun have no payload) against its own criterion 3; the rule becomes "a damaging, non-melee, non-utility weapon", rubber grenade, boom blaster, grapple, flag throw, marker and protector still excluded, a shotgun per pellet.
- D6: Teamless (arena) continuous match end: the subject is the top scorer, MATCH DRAW only on a tied top score; the plan's literal text made every arena end read MATCH DRAW.
- D7: Match-stats life memory is cleared whenever a live phase begins, so a death in an unfolded phase cannot leave a stale assist or carrier credit.
- D8: No art-critic pass on match-stats: its only visible change is the MATCH DRAW banner text in the existing banner style, and the scene viewer cannot show match banners; the banner is P-MOD-29, unphotographed.
- D9: Accepted the coder's departures: the teamless winner is set by `GameServer` after `stepMatch` (`MatchState` has no per-player score); thrown mines do not count for accuracy (their blast carries no round id). The announced winner comes from the live match table, so it can differ from the scoreboard's SCORE column, which includes warmup (issue 26-10-17-06) and earlier matches on the map; a departed top scorer can be the subject.

## Open points for the developer

- O1: Your uncommitted `docs/backlog/game-modes-and-scoring.md` edit is yours to commit.

- O2: Laser-mark needs a revised plan: the 16-agent `skatepark_laser` bench went from sim p99 2.9 ms to 29.4 ms per tick (bound 0.5 ms), because a fixed-step 1 km march (~4000 samples) per lasering agent moved from the knowledge worker to the sim thread. Recommended: an adaptive or broad-phase solid march in `castLaserRay`/`clearanceAlong` first (it also speeds marker turrets, ballistic aim and issue 26-10-28-04 (b)). Branch `worktree-agent-a961058b3eccf32be` keeps steps 1-2, green; bench tables in its `.handover/`.
- O3: The teamless score limit counts all players' kills together (issue high-26-10-28-12, pre-existing); arena matches end early. Needs a plan or a fix.

## Plans

### laser-mark

Parked before review: steps 1-2 implemented and green, the bench bound failed (see O2). Not merged.

### match-stats

Server-recorded match and map stats with awards and the `k_match_summary` message landed, with continuous match ends announcing `k_match_end` and a MATCH DRAW banner; wrist-laser spotting is left out. One fix round (accuracy eligibility, teamless winner, life memory, `PlayerStats` equality, Doxygen gaps) closed the review; the tester covered the contract in three passes.
MERGED fd4c4ba, 498 tests + 2 smoke.
Checklist: STATUS touched: Game modes (match end, match stats, scoring), Netcode (reliable stream), trims to stay under 45 KB; issues touched: filed 26-10-28-12 (FFA score limit), -13 (warmup-carried flag), -14 (doc and name nits), all linked, -11 now linked; PLAYTEST touched: P-MOD-29, P-MOD-30; KEYS unchanged: no binding; MAP touched: rules `match_stats`/`awards`, state `match_stats`; plan deleted; worktree and branch removed; journals: none.
