# PLAN-hit-cue-lane: an unordered lane for hit confirms and damage cues

Status: draft (postponed by the developer until measured; see "Gate")
Pair: not decided
Backlog source: none; split out of the feels-local netcode series (`docs/reports/2026-12-11-netcode-feels-local.md`, §3 S8 and §4 S8).
Owner of the plan: planner + developer.

## Goal

Hit confirms (`k_hit_confirm`, the "pling" and the crosshair marker's upgrade) and damage cues reach the shooter without waiting behind a lost reliable message ahead of them. Under loss today they ride the ordered reliable stream, so one lost datagram holds every later cue for at least one resend.

## Gate

The developer postponed this until a stress tally shows head-of-line hitches. Before a planner refines it:
- run the stress grid at `--loss 1`, `--loss 3` and `--loss 5` (31 clients, 60 s, ping 100, jitter 10) on current `main`;
- measure the delay of a hit confirm against its fire tick, and how often a confirm waits behind a resend;
- plan only if confirms visibly bunch (several cues released in one frame after a gap) at 1-5 % loss.

## Starting points

- The two-tone cue: the thump comes from the client's prediction, the pling and the marker upgrade from `k_hit_confirm` (provisional hit marker, `docs/status/network.md`).
- Actions already left the ordered queue (they ride every `k_inputs` until acked, deduped by sequence number); game events leave every tick. A hit-cue lane can follow the same idea: idempotent, keyed by round id, resent until acked or stale.
- ISSUE 26-12-11-09 (the predicted hit cue repeats after a replay) touches the same cue; a lane keyed by round id should also stop the repeat.
- A version cut is needed if the lane changes the wire (`docs/ORCHESTRATION.md`, "Game version cut").

## Open points

- What counts as a damage cue besides the hit confirm (the received-damage direction indicator, kill feed?).
- Stale rule: drop a cue older than some bound rather than playing it late.
