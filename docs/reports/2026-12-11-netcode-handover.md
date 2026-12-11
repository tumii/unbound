# Netcode feels-local work: handover

Source of truth for decisions: `docs/reports/2026-12-11-netcode-feels-local.md` §3 (S1-S8 all decided; S6 = yes at 1 %).
Rules in force: at most 2 subagents at once, workflows included (memory `max-two-subagents`); Bazel capped at half the machine (`.bazelrc.local`, copy into every worktree); PLAYTEST has 843 steps (target 150), so a merge folds new checks into existing steps or retires as many as it adds.

## Merged on main

- Adaptive resend, host side (plans a, b): RFC 6298 RTO, Karn, backoff, fast retransmit, snapshot-ack RTT, ack flush in `poll()`, rtt p50/p95 in `[serve]`. Stress tally: 1.00 envelopes/message at 60/100/150 ms, 1.14 at 5 % loss.
- PLAN-own-shot-feedback (own blasts led and sounded at the predicted tick, per-step fire cues, local blocked-hit cue, edges consumed once).
- PLAN-provisional-hit-marker (white predicted X with the thump, red X on confirm).
- PLAN-own-reconcile (predicted history seeds lean/partial replays, own actions pre-judged, `k_rejected` purge, `endOwnRound`). Follow-up issues filed: 26-12-11-09 (predicted hit cue can repeat), 26-12-11-10 (history-miss replay rewinds tick, pre-existing), 26-12-11-11 (seeded local agent drops predicted placement).
- PLAN-late-action-backdating-a (merge 436bef5, docs 5764102): late impulses back-dated with a tick-by-tick model of the in-time path (bounce and lift-off included, `grounded` follows the pose), late rounds judged against given frames (no caller passes frames yet). P-NET-77 folded into P-NET-56. Follow-up issue 26-12-11-62 (an author that started the tick airborne keeps a stale `grounded`).

## In flight

1. **PLAN-late-action-backdating-b** (frames from the server history and the client replay): coder_high in its own worktree, started after part a merged. The plan's "after correction-blending-b" ordering is waived: their only overlap is one issue comment line in `game_client.cpp`. Then tester, reviewer_high, merge, docs (network status: the server passes frames; close issue 26-11-19-11).
2. **PLAN-net-adaptive-resend-c** (client early resend schedule), branch `worktree-agent-a42815e6a1f04cdf8`: reviewed through round 3, mergeable. Held until backdating-b is merged (plan section "Merge order"). Merge main into it first, re-run gates, then merge; update network status (client resend schedule) and remove the worktree.

## Queue after that (plans committed on main, all Status: ready)

merge adaptive-resend c → `PLAN-knock-tolerant-basis` (S1) → `PLAN-correction-blending-a`, `-b` → `PLAN-server-hardening-a`, `-b`, `-c` → `PLAN-remote-catch-up-a`, `-b` (confirm the held-sticky rule the reviewer added) → `PLAN-remote-rounds-prediction` (S7).
Playtest id clashes between these plans (P-NET-68 and others) are settled at landing.
Not drafted yet (stopped to save tokens; draft after the queue lands, one planner at a time): wire-transport, wire-snapshot, actions-in-inputs (S3 + S5 A per-tick event flush + S6 slack field), lead-shedding (S6, 1 %), timing-visibility.

## Notes for the developer

- `configs/tester.server.cfg` and `configs/tumi.server.cfg` (untracked) still carry the old public admin password; edit by hand.
- server-hardening-b reads "only while unadmitted or connection-lost" as including the map-wait re-Hello state.
