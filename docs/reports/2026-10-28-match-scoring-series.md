# Run log: match scoring series (2026-10-28)

Next: D28, O5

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
- D25: Laser-mark passes its 0.5 ms sim gate on a quiet machine (+211 / +246 us p99); `compare.py`'s own 10 % / 50 us REGRESSED flag on `sim.step_world` is not the plan's criterion and is accepted.
- D26: Laser-mark round 1: a joined client carries every remote agent's `laser_mark` from the latest snapshot through predicted and replayed ticks (prediction steps remotes with empty controls, which cleared the mark); only the ego's own mark is predicted.
- D27: The first parked laser branch `worktree-agent-a961058b3eccf32be` deleted with `-D` after `git cherry` showed both its commits on main as equivalent patches.

## Open points for the developer

- O1: Your uncommitted `docs/backlog/game-modes-and-scoring.md` edit is yours to commit.

- O2: Laser-mark needs a revised plan: the 16-agent `skatepark_laser` bench went from sim p99 2.9 ms to 29.4 ms per tick (bound 0.5 ms), because a fixed-step 1 km march (~4000 samples) per lasering agent moved from the knowledge worker to the sim thread. Recommended: an adaptive or broad-phase solid march in `castLaserRay`/`clearanceAlong` first (it also speeds marker turrets, ballistic aim and issue 26-10-28-04 (b)). Branch `worktree-agent-a961058b3eccf32be` keeps steps 1-2, green; bench tables in its `.handover/`.
- O3: The teamless score limit counts all players' kills together (issue high-26-10-28-12, pre-existing); arena matches end early. Needs a plan or a fix.
- O4 (resolved: region-skip, then laser-mark merged): Laser-mark's sim gate failed again after the clearance skip: sim p99 +6.9 and +24.2 ms on `skatepark_laser` (bound 0.5 ms; load 7-23, but the marker pass alone went from ~1 us to 12-25 ms). Each landing laser still marches ~150 m in 250 mm samples. Options: a cell-stepping (DDA) or analytic ray against the terrain and structures for the mark (cf. issue 26-09-28-20), a resolve cadence, or a looser gate. Recommended: the cell-stepping march, planned; the kept branch has steps 1-2. Idle-machine rerun: sim p99 +6.3 ms (2.9 -> 9.3 ms, noise 0.06 ms), the cost in `clearanceAlong`'s structure plan-shape tests; handed to the planner (D22).

## Plans

### laser-mark

Each shown wrist laser's mark is resolved in `stepWorld`'s marker pass (`laserRayAgent`, capsule first), replicated in `AgentLook::laser_mark` (snapshot 69, new kernel hash) and read by knowledge without a ray; a joined client carries remote marks through prediction. Parked twice on its sim gate; after region-skip it adds +0.21 / +0.25 ms sim p99 (bound 0.5 ms). One fix round (remote marks wiped by client prediction) plus a doc-only pass.
MERGED 6858168, 501 tests + 2 smoke.
Checklist: STATUS touched: versions (snapshot 69, kernel hash), Enemy information; issues touched: 26-10-28-11 rewritten (laser_mark exists, the spotting fold still ignores it); PLAYTEST touched: P-VIS-10; KEYS unchanged; MAP touched: visibility edge and module text; plan deleted; worktrees and both laser branches removed; journals: none.

## Points of attention

- Bench gates need a quiet machine: clearance-skip's first bench was noise because a second coder was building, and laser-mark's second bench ran beside a reviewer (load 7-23). Plans with a bench criterion should run in a slot of their own, or the orchestrator holds other agents while the bench runs.
- Plan formulas were taken literally and contradicted their own examples three times (accuracy by payload left out every bullet weapon; a teamless continuous end always read MATCH DRAW; the TDM "four joiners, two heavies" smoke cannot happen as players join one by one). The planner should check each rule against its acceptance examples and the weapon table.
- A client mirror of a server rule (the suit gate) drifted twice within one plan; such plans should name the server function the client mirrors and ask for one shared predicate.
- STATUS sits at its 45 KB cap: every merge cost several hundred bytes of trimming elsewhere. Consider moving per-area detail into MAP or headers.
- The scene viewer cannot show match banners or the funnel with a full suit, so three visible changes went without an art-critic pass; scene options for both would close that.
- `SendMessage` to a coder fails while the orchestrator stands in that coder's worktree: exit the worktree first. Worktree removal works only outside the sandbox. Stage files by path: `git add -A docs` swept the developer's own plan edits into a doc commit once.
