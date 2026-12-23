# PLAN-RUNWAY-netcode-review: smooth under loss, half the bytes, a server that fits a Pi 5, the series

Status: runway (not implementable; no coder reads this as a task)
Branch: `feature/netcode-review`, worktree `.claude/worktrees/netcode-review`
Concept rows: none (netcode; no design row is touched)
Source: `docs/reports/2026-12-22-netcode-review.md` (untracked in the main checkout, read it at `/ai/unbound/docs/reports/2026-12-22-netcode-review.md`); its probes are in `/ai/unbound/probes/netcode-review-1/`. Finding ids (F1, B1, C1, L1 ...) are that report's.
Owner: planner + developer for the goal, decisions, facts and pieces; the orchestrator keeps the state sections current (marked "orchestrator").

The branch, its worktree and this file are the whole state of the series (docs/ORCHESTRATION.md, "Feature branches").

## Goal of the series

- A lost packet no longer holds back other players' shots and explosions.
- The downlink per client falls from about 42 to about 25 KB/s at 32 players, without losing information.
- The host's snapshot tick fits a Raspberry Pi 5 with 32 players.
- A server's player and spectator numbers are checked against what the transport can carry, and a full server answers.

What must not change: the simulation and its results, what a player sees on a clean link, prediction and reconciliation (an exact prediction stays bit-identical).

## Decisions that bind

Developer, 2026-12-23, on the report's section 10:

1. No server rewind. Judging stays in the present. Only data is collected on beams that hit on the client and miss on the server.
2. No interest management in this series. Measure again after B1 and B2.
3. The entry coder is the static binary range coder, not bit-packing.
4. The small-server target is a Raspberry Pi 5. A Pi 4 is not a target.
5. Spectators beside the players are an advanced server option `max_spectators`, default 8. A sanity check makes sure `max_players` and `max_spectators` together violate no limit.

Developer, 2026-12-23, on the machine: this series uses at most a quarter of it (4 of 16 threads, about 7 GB). No build, test or probe runs before `orc-12-20` has retired; planning may.

## Measured facts

From the report (BASE `d9eb06fec`, stress harness, `ubd_drop`, 60 ms ping, 5 ms jitter, no loss unless said):

- Down per client 42.5 KB/s at 32, 77 to 87 at 64. Host thread average per tick 0.72 / 1.91 ms, snapshot tick 1.9 / 6.2 ms.
- Encode snapshots 243 / 889 µs per tick; memo hits are 69 % of the encoding cycles at 64; 1.6 / 2.8 different base ticks per snapshot.
- Event batches held behind a gap: 8.6 % at 60 ms/1 % (57 ms mean), 36.5 % at 120 ms/3 % (100 ms mean).
- Messages sent per message needed: 1.07 at 60 ms/1 %, 1.29 to 1.31 at 120 ms/3 %.
- A public agent entry in recordings is 28.7 to 35.3 B; the range coder prototype 14.8 to 18.3 B.

## Branch rules

- Merges from `main`: allowed. `feature/physics-exact` reaches `main` before the first coder starts; `main` is merged in here then (snapshot version 89 comes with it).
- Kernel results: no piece may change what the simulation computes. The kernel hash moves only because the snapshot version byte is in the hashed header; a piece that moves it for any other reason is wrong.
- Snapshot format version: raised once on this branch, by the first piece that changes the snapshot layout, to `main`'s value plus one. Later pieces keep that number.
- The game version is cut once, at the branch end.
- `feature/visual-fidelity-opus-5-6` may later add a queued weapon switch to the agent state. A change to how `AgentLive` or its weapon state is encoded, or to `unbound/state/events.hpp`, is announced to that session.
- Smoke: deferred (`.smoke-deferred` on the branch) until "Branch end".
- Builds run under the worktree's `.bazelrc.local` (4 jobs, 2 test jobs). Every new worktree gets a copy of this worktree's file before its first build. Two Bazel servers never build at the same time.

## Pieces

| Id | Plan | Findings | Wire | Pair | Needs | State |
|---|---|---|---|---|---|---|
| NR-1 | `PLAN-net-encode-groups.md` | C1 | no, byte-identical | normal | - | planned |
| NR-2 | `PLAN-net-peer-cap.md` | L1, L3, ISSUE 26-07-06-00 (b) | join refusal only | normal | - | planned |
| NR-3 | `PLAN-net-unordered-events.md` | F1, `PLAN-hit-cue-lane` | no | high | - | planned |
| NR-4 | `PLAN-net-selective-acks.md` | F2 | yes | high | NR-3 | planned |
| NR-5 | `PLAN-net-viewer-rounds.md` | B1, L2, late-join rounds | yes | high | NR-1, NR-3 | planned |
| NR-6 | `PLAN-net-entry-coder.md` | B2, C2 | yes | high | NR-1, NR-5 | planned |
| NR-7 | `PLAN-net-compact-events.md` | B3 | yes | normal | NR-3, NR-5 | planned |
| NR-8 | `PLAN-net-compact-datagrams.md` | B4, L4, the `UdpChannel::receive` buffer (C4) | yes | high | NR-4 | planned |
| NR-9 | `PLAN-net-snapshot-phases.md` | C3 | no | normal | NR-1, NR-6 | planned |
| NR-10 | `PLAN-net-key-relay.md`, only if its probe passes the report's bar | F3 | yes | high | NR-7 | planned |
| NR-11 | `PLAN-net-beam-counter.md` | beam shots that hit on the client and miss on the server (decision 1) | - | normal | NR-5 | planned |
| NR-12 | `PLAN-netcode-review-cleanup.md` | leftovers, B5 if cheap | - | low | all | planned |

Not planned: `sendmmsg`/`recvmmsg` (C4), measured again after NR-8 and NR-9; interest management (decision 2); rewind (decision 1); the simulated agent as delta base (report, B2).

## Branch state (orchestrator)

- Forked from `main` at 4d5fa9f97; `main` not merged in since.
- Open issue files the branch filed: none.

## In flight (orchestrator)

None.

## Resume here (orchestrator)

Plans for NR-1 to NR-5 are being written. No coder starts before `orc-12-20` has retired and `main`, with `feature/physics-exact` in it, is merged in here.

## Leftovers for the cleanup plan (orchestrator)

None yet.

## Held playtest steps (orchestrator)

None yet.

## Branch end

The steps of docs/ORCHESTRATION.md "Feature branches", plus:
- the stress harness at 32 and 64 clients before and after, same settings as the report, on a quiet slot; the numbers go into the merge report;
- the report asks for a run on a real Pi 5: only the developer can do that;
- a new game version, since the wire and the snapshot version change;
- merge into `main` on the developer's word.

## Open decisions for the developer

None.
