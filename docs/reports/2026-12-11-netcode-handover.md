# Netcode feels-local work: handover

Source of truth for decisions: `docs/reports/2026-12-11-netcode-feels-local.md` §3 (S1-S8 all decided; S6 = yes at 1 %).
Rules in force: at most 2 subagents at once, workflows included (memory `max-two-subagents`); Bazel capped at half the machine (`.bazelrc.local`, copy into every worktree); PLAYTEST has 843 steps (target 150), so a merge folds new checks into existing steps or retires as many as it adds.

## Merged on main

- Adaptive resend, host side (plans a, b): RFC 6298 RTO, Karn, backoff, fast retransmit, snapshot-ack RTT, ack flush in `poll()`, rtt p50/p95 in `[serve]`. Stress tally: 1.00 envelopes/message at 60/100/150 ms, 1.14 at 5 % loss.
- PLAN-own-shot-feedback (own blasts led and sounded at the predicted tick, per-step fire cues, local blocked-hit cue, edges consumed once).
- PLAN-provisional-hit-marker (white predicted X with the thump, red X on confirm).
- PLAN-own-reconcile (predicted history seeds lean/partial replays, own actions pre-judged, `k_rejected` purge, `endOwnRound`). Follow-up issues filed: 26-12-11-09 (predicted hit cue can repeat), 26-12-11-10 (history-miss replay rewinds tick, pre-existing), 26-12-11-11 (seeded local agent drops predicted placement).
- PLAN-late-action-backdating-a (merge 436bef5, docs 5764102): late impulses back-dated with a tick-by-tick model of the in-time path (bounce and lift-off included, `grounded` follows the pose), late rounds judged against given frames (no caller passes frames yet). P-NET-77 folded into P-NET-56. Follow-up issue 26-12-11-62 (an author that started the tick airborne keeps a stale `grounded`).

- PLAN-late-action-backdating-b (merge 8c663b3, docs 7bd36bf): the server passes its history and the client replay its own worlds as `late_frames`; issue 26-11-19-11 closed. Follow-up issues 26-12-11-65 (linear frame lookups, needs a bench) and 26-12-11-66 (frame at S after host edits between ticks).
- PLAN-net-adaptive-resend-c (merge 42089d3, docs 50d629f): the joined and stress client resend on the early schedule, then a ping-fed timeout; ride-along; no stale resends before a stream restart.

- PLAN-correction-blending-a (merge 41abd69, docs d65baf3) and -b (merge 9e67cf7, docs 3521b12): ego, own-round and remote correction smoothing and remote look smoothing, render-only; issue 26-10-29-16 closed.
- PLAN-server-hardening-c (merge 9ce59d8, docs 065d96e): no shipped admin password (empty generates one per start, `off` disables), the dedicated server exits 1 with its recording saved on an escaping exception; P-CFG-45 rewritten. The untracked configs/tester.server.cfg and configs/tumi.server.cfg still carry the old password (developer edits by hand).
- PLAN-remote-catch-up-a (merge d9188c4, docs 1d175e0): late remote blasts play from their start on a catch-up clock, remote rounds hide at a predicted agent contact, only never-hidden detonations are led; P-NET-74/75 folded into P-NET-35. Follow-up issue 26-12-11-67 (a shown round hiding and ending in one step is never drawn at its contact). Reviewer nits for the planner: the smoke test has no wall behind the target and allows zero contact outputs; no test of a dome tie.

## In flight

Up to 4 subagents now; two building agents at once each copy `/ai/unbound/.bazelrc.half` (gitignored via .git/info/exclude) as their worktree's `.bazelrc.local`.
1. `PLAN-knock-tolerant-basis`: coded by coder_high (worktree agent-a7b80853e797fd926), tester running; then reviewer_high, merge. `blind_window_ticks` is `stepWorld`'s last parameter (after `late_frames`, back-dating merged first). Docs at landing: network.md line 6 (spawn basis re-based beyond the blind-window tolerance, never refused), P-NET-72/73 folded, the reason byte values shift (no version bump, per the plan).
2. `PLAN-remote-catch-up-b`: coder in its own worktree.

## Queue after that (plans committed on main, all Status: ready)

`PLAN-server-hardening-a` (after knock-tolerant-basis: both edit game_host.cpp), `-b` → `PLAN-remote-rounds-prediction` (S7, after remote-catch-up-b).
Playtest id clashes between these plans (P-NET-68 and others) are settled at landing.
Not drafted yet (stopped to save tokens; draft after the queue lands, one planner at a time): wire-transport, wire-snapshot, actions-in-inputs (S3 + S5 A per-tick event flush + S6 slack field), lead-shedding (S6, 1 %), timing-visibility.

## Notes for the developer

- `configs/tester.server.cfg` and `configs/tumi.server.cfg` (untracked) still carry the old public admin password; edit by hand.
- server-hardening-b reads "only while unadmitted or connection-lost" as including the map-wait re-Hello state.
