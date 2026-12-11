# Netcode feels-local work: handover

Source of truth for decisions: `docs/reports/2026-12-11-netcode-feels-local.md` §3 (S1-S8 all decided; S6 = yes at 1 %).
Rules in force: at most 2 subagents at once, workflows included (memory `max-two-subagents`); Bazel capped at half the machine (`.bazelrc.local`, copy into every worktree); PLAYTEST has 843 steps (target 150), so a merge folds new checks into existing steps or retires as many as it adds.

## Merged on main

- Adaptive resend, host side (plans a, b): RFC 6298 RTO, Karn, backoff, fast retransmit, snapshot-ack RTT, ack flush in `poll()`, rtt p50/p95 in `[serve]`. Stress tally: 1.00 envelopes/message at 60/100/150 ms, 1.14 at 5 % loss.
- PLAN-own-shot-feedback (own blasts led and sounded at the predicted tick, per-step fire cues, local blocked-hit cue, edges consumed once).
- PLAN-provisional-hit-marker (white predicted X with the thump, red X on confirm).
- PLAN-own-reconcile (predicted history seeds lean/partial replays, own actions pre-judged, `k_rejected` purge, `endOwnRound`). Follow-up issues filed: 26-12-11-09 (predicted hit cue can repeat), 26-12-11-10 (history-miss replay rewinds tick, pre-existing), 26-12-11-11 (seeded local agent drops predicted placement).

## In flight

1. **PLAN-late-action-backdating-a** (S2 kernel), branch `worktree-agent-a5ec9e7c9978d1e73`, worktree `.claude/worktrees/agent-a5ec9e7c9978d1e73`. Plan amended on main (commit eb29575, "Amendments after review round 1").
   - Done: F1 ground friction over the lag (dashes pass), F2 catch-up `last_damage`, F3 judged-end carry hold-out, F5 judged end needs a framed agent (commits 0fd6eb2, 6f3c819). Tester commits 05b9de0, 4cebca9 and allow line ba8d851.
   - Open: test `LateBackDatingTest.ALateGroundedLevelShockwaveRecoilLandsOnTheInTimePath` is red on purpose (grounded boom-blaster recoil overshoots: light 1.406 m vs bound 0.765 m at L=19; velocity gap at L=1 ≈ one tick of ground friction). A coder_high was sent to fix it (likely a friction-index off-by-one because the recoil lands via `applyShockwavePushes` after `step()`); check its report or the branch log. The plan's bound stands; do not relax the test.
   - Then: tester round 3 for the still-unwritten cases (judged-end blast on a frame agent with the live agent out of reach; launch clearance from the frame author past a wall; sticky riding judged-end blast at τ carry position; owner's own late blast at its feet; bounce and proximity), then reviewer_high round 2 (findings F6-F9 from round 1 are recorded: F6 part b perf, F7/F9 no action, F8 comments moved), then merge, docs (network status: late impulses back-dated in the kernel; PLAYTEST: fold the plan's P-NET-77 into an existing step), worktree removal (outside the sandbox; `git worktree unlock` first if an agent holds it).
2. **PLAN-net-adaptive-resend-c** (client early resend schedule), branch `worktree-agent-a42815e6a1f04cdf8`: reviewed through round 3, mergeable. Held until both backdating parts are merged (plan section "Merge order"). Merge main into it first, re-run gates, then merge; update network status (client resend schedule) and remove the worktree.

## Queue after that (plans committed on main, all Status: ready)

`PLAN-late-action-backdating-b` → merge adaptive-resend c → `PLAN-knock-tolerant-basis` (S1) → `PLAN-correction-blending-a`, `-b` → `PLAN-server-hardening-a`, `-b`, `-c` → `PLAN-remote-catch-up-a`, `-b` (confirm the held-sticky rule the reviewer added) → `PLAN-remote-rounds-prediction` (S7).
Playtest id clashes between these plans (P-NET-68 and others) are settled at landing.
Not drafted yet (stopped to save tokens; draft after the queue lands, one planner at a time): wire-transport, wire-snapshot, actions-in-inputs (S3 + S5 A per-tick event flush + S6 slack field), lead-shedding (S6, 1 %), timing-visibility.

## Notes for the developer

- `configs/tester.server.cfg` and `configs/tumi.server.cfg` (untracked) still carry the old public admin password; edit by hand.
- server-hardening-b reads "only while unadmitted or connection-lost" as including the map-wait re-Hello state.
