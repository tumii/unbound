Next: D3, O1

# Shootout series

Plans: `PLAN-shootout-1-rules`, then `PLAN-shootout-2-server` (Pair low; written by the developer while shootout-1 ran). `PLAN-shootout-3-client` is named as a follow-up in shootout-1 but not yet written; it runs when it reaches `Status: ready`.

## Decisions (D)

- D1. The developer amended shootout-1's `SkipFighter` sketch (an accepted skip also emits `RemoveBody{fighter}`) after its coder had started; the merged rules lack that edit. Shootout-2 relies on it (its step 3 and the "no stray warmup body" test), so the amendment rides in shootout-2's brief as a binding addendum (one rules change plus its test), not as a separate round on shootout-1.
- D2. `P-MOD-60` (shootout-1's playtest with the known gaps of a rules-only landing) is not written to `PLAYTEST.md` yet: shootout-2 closes those gaps right after, so its playtest replaces the gap list instead of a step that would be stale within hours.

## Open points (O)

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

## Points of attention
