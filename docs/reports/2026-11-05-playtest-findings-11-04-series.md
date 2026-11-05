Next: D4, O2

# Playtest findings 11-04 series

Plans: PLAN-unique-round-ids, PLAN-settled-mine-linger (lane A, in that order); PLAN-go-live-respawn, PLAN-ego-round-winner, PLAN-rebuild-restarts-recording (lane B).

## Decisions (D)

- D1: All five plans run in the order above, two lanes at once; settled-mine-linger waits for unique-round-ids as its Sequencing asks.
- D2: No art critic in this series: none of the five plans changes render, HUD, menus, maps, models or effects.
- D3: Rebuild-restarts-recording merged with a smoke that does not tell the rebuilt buffer from the mixed one (issue 26-11-05-12); the host_commands and client tests guard the regression.

## Open points (O)

- O1: Issue 26-11-05-11: answered by the developer: go-live clears everything warmup produced (deployables, scores, stats); the issue now carries that decision for a plan.

## Plans

### PLAN-unique-round-ids
GameServer remembers each agent's round counter (fire events, living bodies) and seeds every resetAgent body past it, so a respawned agent's round ids never repeat; reviewer_low: mergeable with two nits (a `//` member comment in game_server.hpp, loose "was removed" wording in the plan's criterion). No fix round.
MERGED b0a9ffc, 601 unit + 2 smoke.
Checklist: touched STATUS (remote rounds bullet); unchanged issues (none opened or closed); touched PLAYTEST (P-NET-35); unchanged KEYS (no bindings); unchanged MAP (no header added or moved); plan deleted; worktree and branch removed; no journals.

### PLAN-go-live-respawn
On a hosted game, going live from warmup respawns every body in its spawn hold at its last request, a joiner gets a Welcome, and a promoted duelist gets one too. Reviewer: mergeable, four nits: the pouch criterion overstated (filed as 26-11-05-11); the tick() Doxygen silent on a refused agent's marker; armor and shield values unasserted; a literal winner team in the smoke. No fix round; main merged into the branch first, suite green.
MERGED 9515992, 601 unit + 2 smoke.
Checklist: touched STATUS (match flow bullet); touched issues (26-11-05-11 filed, code link in game_host.cpp); touched PLAYTEST (P-MOD-56 added, P-MOD-01 and P-MOD-13 reworded); unchanged KEYS (no bindings); unchanged MAP (game_host.hpp changed in place only); plan deleted; worktree and branch removed; no journals.

### PLAN-ego-round-winner
Round, set and map winners are optional in the match state, so the listen host's ego wins duel rounds, sets and maps; the wire and display part stays in issue 26-11-03-23. reviewer_low: mergeable, two nits (the smoke pins team scores 1 and 0 from the rules header; two new test deps). No fix round; main merged into the branch first, suite green.
MERGED 73e6618, 601 unit + 2 smoke.
Checklist: touched STATUS (match flow bullet); touched issues (26-11-03-23 narrowed to wire and display); touched PLAYTEST (P-MOD-55); unchanged KEYS (no bindings); unchanged MAP (match headers changed in place, no module moved); plan deleted; worktree and branch removed; no journals.

### PLAN-settled-mine-linger
The joiner's reconstructor drops a settled hover mine 1 s after it settled when no despawn arrives, with the settle rule shared with the server as `settledHoverMine`; kernel hash unchanged. reviewer_low: mergeable, one nit (a settled round keeps being stepped on the client up to the linger, pre-existing); the smoke stands in a spectator reconstructor for the plan's second joiner. No fix round; main merged into the branch first, suite green.
MERGED 367e8c3, 602 unit + 2 smoke.
Checklist: touched STATUS (remote rounds bullet); unchanged issues (none opened or closed); touched PLAYTEST (P-NET-36); unchanged KEYS (no bindings); unchanged MAP (headers changed in place); plan deleted; worktree and branch removed; no journals.

### PLAN-rebuild-restarts-recording
Every same-map world rebuild (restart, mode change, change to the current map) restarts the recording and the live buffer on the host, and a joiner's same-name map-change Welcome does the same, so highlights and rewind never mix two worlds. Reviewer: must-fix was a missing test of the client half; one contract round (client_session.hpp Doxygen restated, two client tests, smoke lengthened) closed it and did not count against the budget. The smoke still passes without the fix (issue 26-11-05-12, nit).
MERGED a64a5cb, 603 unit + 2 smoke.
Checklist: touched STATUS (replay bullet); touched issues (26-11-05-12 filed, link in the smoke test); touched PLAYTEST (P-HUD-35); unchanged KEYS (no bindings); touched MAP (recording_session, session_replay); plan deleted; worktree and branch removed; no journals.

## Points of attention

- Plans' test contracts left out cases their acceptance criteria name (the joiner half of rebuild-restarts-recording); the reviewer caught it, but the planner's ready checklist could cross-check criteria against the contract.
- Two plan smokes named subjects the code cannot provide (the ego after a bodiless rebuild, a second joiner on one LoopbackLink); testers substituted equivalents. Smoke text in plans should be checked against the harness.
- Agent smokes are rarely shown to fail without the fix (the tester cannot revert `.cpp` files); a smoke written to discriminate still did not. A plan could name the discriminating condition explicitly.
- Testers serialize behind each other because only one non-isolated agent runs at a time; with five small plans, the tester/reviewer queue, not the coders, set the pace.
