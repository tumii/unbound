Next: D8, O4

# Shootout series

Plans: `PLAN-shootout-1-rules`, then `PLAN-shootout-2-server`, `PLAN-shootout-3-line-wire` and `PLAN-shootout-4-line-hud` (all Pair low; written by the developer while the series ran). Then `PLAN-shootout-5-round-gates` (Pair low) and `PLAN-shootout-6-waiting-view` (Pair normal).

## Decisions (D)

- D1. The developer amended shootout-1's `SkipFighter` sketch (an accepted skip also emits `RemoveBody{fighter}`) after its coder had started; the merged rules lack that edit. Shootout-2 relies on it (its step 3 and the "no stray warmup body" test), so the amendment rides in shootout-2's brief as a binding addendum (one rules change plus its test), not as a separate round on shootout-1.
- D2. `P-MOD-60` (shootout-1's playtest with the known gaps of a rules-only landing) is not written to `PLAYTEST.md` yet: shootout-2 closes those gaps right after, so its playtest replaces the gap list instead of a step that would be stale within hours.
- D3. The developer amended shootout-2 with Addendum B (a joiner's first spawn in a running shootout round is withdrawn) after its coder had finished; the orchestrator committed the amendment, merged `main` into the branch and sent Addendum B to the same coder as a second round before merging, instead of merging without it.
- D4. Shootout-2's tester turned bare `resetAgent(...)` calls in existing server tests into `EXPECT_TRUE`/`EXPECT_FALSE` for its new bool return; accepted as a strictly tighter check, although the plan said existing tests pass unchanged.
- D5. Shootout-4 changes the HUD but ran without pictures and without the art critic: the plan says "no scene shots", and the scene viewer cannot stage a shootout board or intermission strip (its `--match` view never sets a mode or phase, `sceneScoreRows` has no line positions). Its visible checks are P-MOD-62/63, at 720p and 1080p.
- D6. Shootout-4's reviewer confirmed two contract gaps that sit in drawing code with no header function ("-" for no line place and the blank LINE total in `hud_common.cpp`; strip rows only in a shootout intermission in `app/main.cpp`). Not sent to a round: closing them would add helpers the plan did not ask for; P-MOD-62 covers both. The orchestrator checked that `match_view` is rebuilt every frame, so the strip rows cannot pile up.
- D7. On the developer's word the orchestrator wrote `docs/backlog/scene-viewer-match-modes.md` (O3), an exception to backlog being human-owned.

## Open points (O)

- O1. `SkipFighter`'s header promises one `RemoveBody`, the shootout-2 test contract "exactly {RemoveBody}"; the code emits only that edit. Header wording or plan wording: a planner nit, not filed.
- O2. `session/session_feed.hpp` `makeMatchView` doc: "`round_based` from the mode's rules (`shootout_lines` included)" reads as if the lines came from the rules; they are copied from the state. Doc nit from shootout-3's review, not sent to a round.
- O3. The scene viewer cannot show a shootout scoreboard or strip (see D5); extending it (`--match` mode and phase, line positions in `sceneScoreRows`, `shootout_line_rows`) would let later HUD work in this mode have a critic. Filed as backlog item (D7).

## Plans

### PLAN-shootout-1-rules

Shootout runs in the pure match stepper as the sequential team duel of the CSV row: lines from a draw then from match stats, one fighter per team, survivor fights on, bout clock with armor drain, bots sit out; ladder rules now gate on `ladderRounds`. One fix round closed two header contract gaps and made a repeated `SkipFighter` queue one elimination; the reviewer was not rerun on that two-line change (judged by the orchestrator). The server does not yet apply it (shootout-2).

MERGED 49a30f5, 634 test targets + 2 smoke green.

- STATUS: touched "Game modes, match flow" (shootout in the presets, its rules, the server gaps, `ladderRounds`).
- issues: unchanged: 26-08-04-10 item (a) is trimmed when shootout-2 lands; nothing deferred.
- PLAYTEST: unchanged: D2.
- KEYS: unchanged: no binding.
- MAP: touched rules (`shootout.hpp`).
- plan: status done, kept for D1–D9, the API sketch and the shootout-3 follow-ups.
- worktree and branch: removed. Journals: none.

### PLAN-shootout-2-server

A hosted game now plays shootout: fresh fighter bodies at each call-up, a skip with body removal when a fighter cannot spawn, armor drain past the bout clock, stats-ordered lines, no bodies for waiting members or mid-round joiners, plain spectating. One review round fixed `spawnPromoted` reporting an old body as built (`resetAgent` now returns whether it stored the body) and pinned the timed hold; a second round implemented the developer's Addendum B. Nits: a `(void)` cast where the file uses `std::ignore`. No pictures: nothing on screen changed.

MERGED 2aff260, 634 test targets + 2 smoke green.

- STATUS: touched "Game modes, match flow" (the hosted shootout bullet replaces the server-gap sentence).
- issues: touched 26-08-04-10 (shootout removed from item a).
- PLAYTEST: touched MOD (P-MOD-60 rounds, P-MOD-61 drain, intermission and spectate).
- KEYS: unchanged: no binding. MAP: unchanged: no header added or moved.
- plan: shootout-2 deleted; shootout-1 kept (cited by shootout-3 and -4).
- worktree and branch: removed. Journals: none.

### PLAN-shootout-3-line-wire

Every client now receives each team's shootout line in `k_match_state` (live: the remaining line, fighter first; intermission: the next round's line), and the host sends it at once when a line changes; replay format 5 → 6. No fix round. Nits: O2, and the host computes the shown lines twice on a changed tick.

MERGED 0c06e94, 634 test targets + 2 smoke green.

- STATUS: touched replay version line (6) and "Game modes, match flow" (the line on the wire).
- issues: unchanged: nothing deferred. PLAYTEST: unchanged: the plan has no human-only check (shootout-4 covers the line).
- KEYS: unchanged. MAP: unchanged: no header added or moved.
- plan: shootout-3 deleted. Worktree and branch: removed. Journals: none.

### PLAN-shootout-4-line-hud

The scoreboard leads with a LINE column in shootout (also in the spawn screen's compact board), and the intermission strip lists each team's next-round line. No fix round. The tester replaced a column-count pin with an order check. Merged without pictures (D5). Nits: the table-order test asserts LINE first in the full table while the header promises only "k_score last".

MERGED f91ce0f, 635 test targets + 2 smoke green.

- STATUS: touched "Game modes, match flow" (LINE column, intermission strip).
- issues: unchanged: nothing deferred (D6 gaps covered by playtest).
- PLAYTEST: touched MOD (P-MOD-62, P-MOD-63).
- KEYS: unchanged: Tab already listed. MAP: touched ui (`shootout_line`).
- plan: shootout-4 deleted; shootout-1 kept for the waiting-view follow-ups. Worktree and branch: removed. Journals: none.

### PLAN-shootout-5-round-gates

A round's end now keeps only its survivor as a fighter (none after a draw), so losers stay bodiless through the intermission; clients ask for no body while a shootout round runs and read "spectate" in shootout, all from the shared `game/round_roster.hpp`. One contract-gap round (the `resetAgent` doc sentence, plus two tester closure tests: survivor gets a body, nobody after a draw); the reviewer was not rerun on that doc-only change. Nits: the coder added a mode line to one existing forfeit test; `isLocalDuelist` reads the mode's default life rule; one server test gives the next fighter a body itself if the server has not built it within 10 ticks.

MERGED ca7076d, 636 test targets + 2 smoke green.

- STATUS: touched "Game modes, match flow" (intermission survivor, `round_roster` client mirrors).
- issues: unchanged: nothing deferred.
- PLAYTEST: touched MOD (P-MOD-64).
- KEYS: unchanged: no binding. MAP: touched game (`round_roster`).
- plan: shootout-5 deleted; shootout-6 unblocked. Worktree and branch: removed. Journals: none.

### PLAN-shootout-6-waiting-view

A shootout player waiting for its turn now watches through the spectator cameras, auto-followed to its team's fighter, with no forced spawn screen, death prompt or "spawning"; M still opens the spawn screen. No fix round. Merged without pictures (the scene viewer cannot stage a shootout round; backlog item D7). Nits: `host_session.cpp` keeps a dead `ui/bodiless_kind.hpp` include and BUILD dep; the session grid test's expected-value helper restates the implementation; the plan's "the kill-cam grace runs as today" does not hold for a waiting death (no held re-spawn, so no client grace), noted in P-MOD-65.

MERGED fa31f86, 637 test targets + 2 smoke green.

- STATUS: touched "Game modes, match flow" (the waiting state and auto-follow).
- issues: touched: filed 26-11-08-02 local-play shootout (the plans' D8 follow-up), linked in `local_session.cpp`; bots in lines stay with 26-11-03-18.
- PLAYTEST: touched MOD (P-MOD-65).
- KEYS: unchanged: M and F7 already listed. MAP: touched ui (`waiting_follow`).
- plan: shootout-6 and shootout-1 deleted (shootout-1's decisions live on in STATUS and the issue). Worktree and branch: removed. Journals: none.

## Points of attention

- Plans were amended or added while their coders ran (shootout-1's `SkipFighter`, shootout-2's Addendum B). Each amendment cost a round or an addendum; the planner finishing a plan before it is marked ready, or telling the orchestrator, avoids that.
- `cd` into a worktree for `bazel clean --expunge` leaves the shell there; the next `cd /ai/unbound` in the same call can report the stale directory. Removing a worktree and pruning need the sandbox off.
- The scene viewer's fixed match view limits critic coverage of mode-specific HUD (O3).
