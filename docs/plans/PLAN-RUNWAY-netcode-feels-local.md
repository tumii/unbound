# PLAN-RUNWAY-netcode-feels-local: the rest of the feels-local netcode series

Status: runway (not implementable; no coder reads this as a task)
Source of truth for the decisions: `docs/reports/2026-12-11-netcode-feels-local.md` §3, and the plans below.
Owner: orchestrator (order, checkpoints, state) and planner (the plans).

The promise of the series: a shot fires exactly when and where it was pressed, at any ping; late external forces blend toward the truth; remote things may be seen later and are time-warped to catch up.
What has merged is in `docs/status/network.md` (adaptive resend, own-shot feedback, provisional hit marker, own reconcile, late-action back-dating, correction blending, server hardening, remote catch-up, knock-tolerant basis, remote rounds in the prediction).
Thirteen plans remain, all `Status: ready`. This file holds the order, the checkpoints and what each merge owes to the docs; it shrinks as they land.

## The picture

Four steps, each resting on the one before:

1. **See the timing** (timing-visibility a, b): the dedicated server logs per player how late inputs and actions arrive and how early inputs arrive (the uplink slack, defined once in `server/input_timing.hpp`). The client's input lead rounds the round trip once and sizes its jitter margin from the measured variance (2·rttvar, 2-6 ticks).
2. **Cheaper, safer transport** (wire-transport a-d, wire-snapshot a, b): reliable payloads share datagrams in bundles with a piggybacked ack; large payloads go out in chunks; every Hello episode carries a nonce that becomes the stream epoch; a quitting player sends a leave and vanishes at once; the snapshot part header becomes varints with one extension rule; scoreboard, roster and spawn markers go out in one-datagram row batches; match state and events use varints; explosions and rubber patches keep their key for life; full snapshots base their rounds on the newest acked full.
3. **Actions and events off the ordered queue** (actions-in-inputs a-c, wire-renumber): actions ride every `k_inputs` until acked (deduped by seq, each applied exactly once, seqs start at a floor the Welcome carries); controls batches shrink; game events leave every tick instead of every 50 ms; snapshots report the uplink slack (`uplink_slack_ticks`, header flags bit 2). Then `k_actions` leaves the wire and `MessageType` becomes dense.
4. **The lead comes back down** (lead-shedding): after a ping spike the client runs 1 % slow while the floor and the reported slack allow, shedding one tick of lead a second.

No plan of the series moves the kernel identity hash.

## Order

One plan builds at a time; the only free lane is wire-snapshot-a.

| # | Plan | Pair | Needs on main | Notes |
|---|---|---|---|---|
| 1 | `PLAN-timing-visibility-a` | normal | - | Done. Then checkpoint T1. |
| 2 | `PLAN-timing-visibility-b` | low | 1 | Then checkpoint T2. Done. |
| - | `PLAN-wire-snapshot-a` | low | - | Touches only `src/unbound/sync/`; may run beside any plan, at the latest before #8. | Done.
| 3 | `PLAN-wire-transport-a` | high | 1, 2 | Starts the no-build window (checkpoint W). Done; window W closed at V. |
| 4 | `PLAN-wire-transport-b` | high | 3 | Done. |
| 5 | `PLAN-wire-transport-c` | normal | 4 | Owns the part-header extension rule (bit 1 wire-snapshot-b, bit 2 actions-in-inputs-c). Done. |
| 6 | `PLAN-wire-transport-d` | normal | 5 | Changes recorded match-state and match-event bytes (checkpoint R). Done. |
| 7 | `PLAN-wire-snapshot-b` | normal | 5, 6, wire-snapshot-a | Done. |
| 8 | `PLAN-actions-in-inputs-a` | high | 1, 3-7 | Done. |
| 9 | `PLAN-actions-in-inputs-b` | normal | 2, 8 | 13 files over 5 packages, accepted: its step 1 is a mechanical commit that is green alone. Done. |
| 10 | `PLAN-actions-in-inputs-c` | normal | 1, 3-5, 7, 8 |  Done. |
| 11 | `PLAN-wire-renumber` | normal | 3-10 | The last net-layout change; then checkpoint V. Done; V cut as 2650C, window W closed. |
| 12 | `PLAN-lead-shedding` | normal | 1, 2, 10, 11 | Its step 1 (the `client/lead_shedding` leaf) may land earlier.  Done. |

## Checkpoints

- **T1, after timing-visibility-a:** run the stress grid before part b: 31 clients, 60 s, `--ping` 60/100/150 × `--jitter` 0/10/30, plus one run at `--loss 5`. Record the new "Input timing:" line (coasted, late_inputs/n, late_actions, refused_late, slack p5/p50).
- **T1 result** (31 clients, 60 s; coasted, late_inputs/n, late_actions, refused_late, slack p5/p50 ms):
  | ping \ jitter | 0 | 10 | 30 |
  |---|---|---|---|
  | 60 | 39, 382/183697, 17, 0, 30/50 | 9, 498/182856, 36, 0, 30/40 | 160, 768/182754, 32, 0, 20/40 |
  | 100 | 17, 841/183203, 34, 0, 30/50 | 17, 835/182469, 34, 0, 30/40 | 97, 1046/182192, 35, 0, 20/40 |
  | 150 | 0, 1043/182958, 31, 0, 30/40 | 52, 1242/181872, 33, 0, 20/50 | 180, 1585/181970, 53, 19, 10/40 |

  At 100/10 with `--loss 5`: 16, 926/173236, 40, 0, 30/40.
- **T2, after timing-visibility-b:** the same grid. At jitter 0 coasted must not rise and slack p50 should drop by 0-1 tick; at jitter 30 coasted and late inputs should fall. The model behind part b predicts 3.7 % → 0.7 % late at the P-NET-56 netem setting. If late inputs at jitter 30 stay above about 5 %, or slack p50 rises by more than 4 ticks, the margin's factor or cap goes back to the developer.
- **T2 result** (same grid and columns as T1):
  | ping \ jitter | 0 | 10 | 30 |
  |---|---|---|---|
  | 60 | 27, 431/183654, 20, 0, 20/40 | 10, 511/182854, 36, 0, 20/40 | 186, 766/182806, 38, 0, 20/40 |
  | 100 | 21, 815/183235, 34, 0, 20/40 | 10, 879/182424, 39, 0, 20/40 | 215, 1169/182153, 37, 0, 20/40 |
  | 150 | 3, 1147/182858, 32, 0, 30/40 | 21, 1276/181831, 32, 0, 20/40 | 232, 1478/181952, 43, 22, 20/50 |

  At 100/10 with `--loss 5`: 16, 825/173257, 38, 0, 20/40. Against T1: no escalation threshold crossed (late inputs ≤ 0.9 %, p50 not up); at jitter 0 slack p5/p50 fell by one tick as expected, but at jitter 30 coasted rose (160→186, 97→215, 180→232) and late inputs fell only at ping 150. One 60 s run per cell.
- **W, the no-build window:** from wire-transport-a's merge until checkpoint V, no playtest build is handed out from `main`. Builds from either side of a wire merge both call themselves 2650B, admit each other and then fail without a message.
- **R, recordings:** after wire-transport-d, recordings made before it still open but misread the match clock, scores and kill feed; after V they are refused. The advent capture scripts read recordings from the main checkout's `replays/` (`tools/capture/advent/02/README.md`): capture what needs older recordings before #6 merges, or re-record.
- **V, the version cut:** after wire-renumber the orchestrator appends one `k_game_versions` row (`docs/ORCHESTRATION.md` "Game version cut"). It also covers what is already on `main` without a row: snapshot format 86 and the shifted verdict reason bytes. No plan cuts a row.

## What each merge owes the docs

- Playtest checks fold into existing steps: P-NET-49 (timing-visibility-a, -b), P-NET-07 (wire-transport-b, -c, -d), P-NET-29 (wire-transport-a, -c, -d), P-NET-08 (wire-transport-d), P-NET-12 and P-NET-24 (wire-snapshot-a, -b), P-NET-56 (timing-visibility-b relies on its unchanged jitter sub-step; actions-in-inputs-a; actions-in-inputs-b replaces its "Loss bursts" sub-step and deletes P-NET-27; lead-shedding adds "Lead comes back down"), P-NET-35 (actions-in-inputs-c). Apply them in merge order.
- Issues closed: 26-11-04-15 (b) by wire-transport-b; 26-10-26-05 by wire-transport-c.
- Issues touched: 26-10-11-05 (kill-cam round-end slack) needs its premise updated after actions-in-inputs-c (per-tick events); 26-07-06-00 (b) keeps its upward half (raising the lead when the host reports late input) open after lead-shedding.
- `docs/status/network.md`: each merge replaces the sentences it makes false; the lead, slack and transport paragraphs change most.

## Notes for the orchestrator

- Doxygen sketches in the plans that say "as today" or "as before" mean "keep the existing wording"; the words themselves never go into code.
- The Welcome's documented bound drops from 6 flags to 5 in wire-transport-b (computed: 1186 of 1192 B at 6 flags today; the epoch and the action-seq floor add up to 14 B). Every map's flag layout has one or two flags, and an oversized Welcome still arrives in fragments. The figures are counted from the fixed-width encoders, not measured: the probe could not run.
- The prober cannot create its worktree when it runs inside a workflow: it got an empty directory, and its hook blocks `git worktree`. Probe `lead-shedding-1` ran in a `git archive` copy under `$TMPDIR` instead. Give a prober a populated worktree, or run it as a plain subagent.
- `MessageType::k_actions` stays as a recording-only type after wire-renumber: client recordings store the player's own actions as `k_actions` records, and removing the type would change the replay format.

## Out of the series

Filed as issues, not planned: 26-12-11-85 (snapshot part 0 unbounded on join), 26-12-11-86 (message codec byte loops), 26-12-11-69 (authenticated server datagrams).
Postponed by the developer (§3 S8): an unordered lane for hit cues (until the stress tally shows head-of-line hitches after the series), interest management, play above about 360 ms.
