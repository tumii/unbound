# Run log: match scoring series (2026-10-28)

Next: D25, O5

Plans: match-stats, then mode-scoring -> suit-limits beside clearance-skip -> laser-mark (laser-mark parked once, re-planned mid-run).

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
- D10: The developer's new `PLAN-clearance-skip.md` and revised `PLAN-laser-mark.md` (now ready after clearance-skip, cherry-picking the parked branch) were committed with the match-stats doc commit, as found on disk. The parked laser branch is kept for that cherry-pick.
- D11: clearance-skip runs in the second slot beside mode-scoring (its plan states disjoint files); laser-mark follows clearance-skip, suit-limits follows mode-scoring.
- D12: clearance-skip's first bench was noise (base vs base differed 40-70 % while the mode-scoring coder built); rerun on a quiet machine with every other agent held, the tables in an empty follow-up commit rather than an amended step-2 message (no history rewrite).
- D13 (developer's word): clearance-skip merged although criterion 4 failed on the quiet bench (`overlays.parts` flat, `knowledge.step` mean -5 to -6 %); laser-mark follows and measures its own sim gate; issue 26-10-28-04 notes that the overlays cost is not in the solid march.
- D14: Mode-scoring forfeit with only two ladder entrants is refused (nobody waits to take the slot); the plan's "accepted iff duelist" let it merely swap the duelists.
- D15: Mode-scoring's local-play match reset on every ego respawn (pre-existing: the local respawn rebuilds the server and `setModeRules` restarts warmup) becomes an issue; the TDM lives playtest runs under `--host`. A decisive kill on the map clock's expiry tick ends the round as a draw (the plan's clock-first order), kept.
- D16: Laser-mark parked a second time without stopping the run (nothing else in the series depends on it); branch `worktree-agent-a4748a854db21e08a` kept, its plan back to draft.
- D17: No art-critic pass on suit-limits: the greyed " full" loadouts are drawn only in the funnel panel, which the scene viewer shows with every suit open; the label is a playtest step, unphotographed.
- D18: Suit-limits client gate mirrors the server exactly: it adds 1 for the local player unless that player is already counted in the announced team population (the plan's `local_team == team` rule under-counted an auto-joined joiner and greyed suits the server allows).
- D19: `k_suit_full` applies only to teams the mode plays (1..team_count, or 0 when teamless), never to spectators or team 0 in a team mode, so refusal lines never read "MERC (0 of 0)" or "team 255".
- D20: Suit-limits round 2 (the last): the client gate also skips teams the mode does not play, matching the server after D19; without it duel greyed light and heavy for a player with no team pick.
- D21: Suit-limits round 2 was the reviewer's own one-line fix plus a doc line; merged after the tester pinned it, without another review pass.
- D22 (developer's word): laser-mark's numbers regenerated on an idle machine, then the findings handed to the planner session "yap" for investigation and re-planning; the branch and worktree stay until its plan is ready.
- D23: The planner's `PLAN-region-skip` (ready) and revised laser-mark (ready after it, on the kept branch) run serially and alone: both carry quiet-machine bench criteria, and laser-mark depends on region-skip.
- D24: Laser-mark resumed with its original coder on the kept branch (context kept) right after region-skip merged; region-skip's doc update ran beside it (docs only, no build load).

## Open points for the developer

- O1: Your uncommitted `docs/backlog/game-modes-and-scoring.md` edit is yours to commit.

- O2: Laser-mark needs a revised plan: the 16-agent `skatepark_laser` bench went from sim p99 2.9 ms to 29.4 ms per tick (bound 0.5 ms), because a fixed-step 1 km march (~4000 samples) per lasering agent moved from the knowledge worker to the sim thread. Recommended: an adaptive or broad-phase solid march in `castLaserRay`/`clearanceAlong` first (it also speeds marker turrets, ballistic aim and issue 26-10-28-04 (b)). Branch `worktree-agent-a961058b3eccf32be` keeps steps 1-2, green; bench tables in its `.handover/`.
- O3: The teamless score limit counts all players' kills together (issue high-26-10-28-12, pre-existing); arena matches end early. Needs a plan or a fix.
- O4: Laser-mark's sim gate failed again after the clearance skip: sim p99 +6.9 and +24.2 ms on `skatepark_laser` (bound 0.5 ms; load 7-23, but the marker pass alone went from ~1 us to 12-25 ms). Each landing laser still marches ~150 m in 250 mm samples. Options: a cell-stepping (DDA) or analytic ray against the terrain and structures for the mark (cf. issue 26-09-28-20), a resolve cadence, or a looser gate. Recommended: the cell-stepping march, planned; the kept branch has steps 1-2. Idle-machine rerun: sim p99 +6.3 ms (2.9 -> 9.3 ms, noise 0.06 ms), the cost in `clearanceAlong`'s structure plan-shape tests; handed to the planner (D22).

## Plans

### laser-mark

Parked before review: steps 1-2 implemented and green, the bench bound failed (see O2). Not merged.

### match-stats

Server-recorded match and map stats with awards and the `k_match_summary` message landed, with continuous match ends announcing `k_match_end` and a MATCH DRAW banner; wrist-laser spotting is left out. One fix round (accuracy eligibility, teamless winner, life memory, `PlayerStats` equality, Doxygen gaps) closed the review; the tester covered the contract in three passes.
MERGED fd4c4ba, 498 tests + 2 smoke.
Checklist: STATUS touched: Game modes (match end, match stats, scoring), Netcode (reliable stream), trims to stay under 45 KB; issues touched: filed 26-10-28-12 (FFA score limit), -13 (warmup-carried flag), -14 (doc and name nits), all linked, -11 now linked; PLAYTEST touched: P-MOD-29, P-MOD-30; KEYS unchanged: no binding; MAP touched: rules `match_stats`/`awards`, state `match_stats`; plan deleted; worktree and branch removed; journals: none.

### clearance-skip

`clearanceAlong` skips column tests in clear squares and structure tests off the ray, bit-identical to the full march (reference tests over eight classes and three real maps); the bench aims from the eye. No fix round; the reviewer found nits only. Criterion 4 failed on a quiet machine (`overlays.parts` flat) and the developer chose to merge.
MERGED 0fcbd8e, 498 tests + 2 smoke.
Checklist: STATUS touched: Maps and tools (bench broad phases); issues touched: 26-10-28-04 (b) amended; PLAYTEST unchanged: bit-identical results; KEYS unchanged: no binding; MAP touched: `structure_bounds` wording; plan deleted; worktree and branch removed; journals: none (`.handover/bench*` in the removed worktree).

### mode-scoring

Warmup scores reset at go-live with flags sent home; duels are sets with a map level (set count or clock, `k_map_end`, MAP WON / MAP OVER) and a warmup forfeit; TDM is 50 team lives with a respawn refusal at 0. One fix round (preset doc, `game_host.hpp` contract, the joining client's watching state, two-entrant forfeit refused) plus the tester's wire tests; the re-review found nits only. No art-critic pass: the new visible pieces are banner and funnel text the scene viewer cannot show (P-MOD-31..33).
MERGED 4986ce0, 499 tests + 2 smoke.
Checklist: STATUS touched: Game modes (presets, keys, match, duel ladder, match stats), plus trims to stay under 45 KB; issues touched: filed 26-10-29-00 (local respawn restarts the match), -01 (lives without teams), -02 (rejoin loophole), all linked; 26-10-17-06 closed by the coder; PLAYTEST touched: P-MOD-31..33 (TDM under `--host`); KEYS touched: F8 forfeit; MAP touched: rules `spawn_gate`; plan deleted; worktree and branch removed; journals: none.

### suit-limits

Per-mode suit caps (duel medium only, TDM thirds {3,2,1}, config keys) refused on the server with a private line, carried in `k_match_state` and greyed in the funnel by the same rule. Two fix rounds: the client's player count and played-team rule now mirror the server exactly (D18-D20), plus Doxygen; the tester covered the contract in three passes.
MERGED 007c1bf, 500 tests + 2 smoke.
Checklist: STATUS touched: Suits and loadouts (caps), trims to stay under 45 KB; issues touched: filed 26-10-29-03 (initial and team-0 bodies skip the caps), linked; PLAYTEST touched: P-MOD-34, P-MOD-35 (panel labels unphotographed); KEYS unchanged: no binding; MAP touched: game `suit_cap`; plan deleted; worktree and branch removed; journals: none.

### region-skip

The region index lists a region at an interior vertex only where its shape reaches, and clear squares tolerate regions by their z span; results bit-identical (kernel hash unchanged). On `skatepark_laser` `pointInPlanShape` fell from 19.3 % self to under 0.6 %; means sim 2.6 -> 1.2 ms, knowledge 6.3 -> 0.2 ms, overlays 42 -> 14 ms; bake 2.4 s. No fix round; reviewer nits only.
MERGED 3369e31, 500 tests + 2 smoke.
Checklist: STATUS touched: Maps and tools (bench numbers, broad phases); issues touched: 26-10-28-04 (b) resolved in place, filed nit 26-10-29-04 (test gaps, `nearestBoundaries` candidates), linked; PLAYTEST unchanged: bit-identical; KEYS unchanged; MAP touched: `buildRegionIndex`; plan deleted; worktree and branch removed; journals: none.

### laser-mark

Parked twice on its sim cost gate; not merged. The second attempt (cherry-picked steps, `laserRayAgent` with capsule-first test) still costs 12-25 ms per tick in the marker pass. See O4.

## Points of attention

- Bench gates need a quiet machine: clearance-skip's first bench was noise because a second coder was building, and laser-mark's second bench ran beside a reviewer (load 7-23). Plans with a bench criterion should run in a slot of their own, or the orchestrator holds other agents while the bench runs.
- Plan formulas were taken literally and contradicted their own examples three times (accuracy by payload left out every bullet weapon; a teamless continuous end always read MATCH DRAW; the TDM "four joiners, two heavies" smoke cannot happen as players join one by one). The planner should check each rule against its acceptance examples and the weapon table.
- A client mirror of a server rule (the suit gate) drifted twice within one plan; such plans should name the server function the client mirrors and ask for one shared predicate.
- STATUS sits at its 45 KB cap: every merge cost several hundred bytes of trimming elsewhere. Consider moving per-area detail into MAP or headers.
- The scene viewer cannot show match banners or the funnel with a full suit, so three visible changes went without an art-critic pass; scene options for both would close that.
- `SendMessage` to a coder fails while the orchestrator stands in that coder's worktree: exit the worktree first. Worktree removal works only outside the sandbox. Stage files by path: `git add -A docs` swept the developer's own plan edits into a doc commit once.
