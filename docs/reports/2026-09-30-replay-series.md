# Run log 2026-09-30: the replay series (seven plans, then numpad loadouts)

Next: D3, O1

Unattended (developer's word, 2026-09-29: one sub-agent at a time, decide to best knowledge, record decisions for follow-up plans). Plans committed to main as `f91e912`. Sequential in the plans' own dependency order: PLAN-replay-recording (R1, High pair), PLAN-replay-playback (R2, High pair), PLAN-spectator-cameras (R3), PLAN-spectator-hud (R4), PLAN-replay-browser (R5), PLAN-live-spooling (R6, High pair), PLAN-kill-cam (R7, High pair); then PLAN-numpad-loadouts-and-flag-unearth (no dependency on the series). Starts after the suit-and-weapons series (`docs/reports/2026-09-29-suit-and-weapons-series.md`) closes with PLAN-wrist-laser.

## Decisions (D)

- D1. replay-recording fix round 1 (orchestrator): beside the four header gaps reviewer_high confirmed, three behaviour fixes ride along: a map change restates all six convergent types to the record feed so a rolled file never starts with the previous map's scoreboard (reviewer D1; the plan fed only session info); the client never records the unspawned sentinel as its viewer (no viewer record = free camera, for R2); local play `/record` answers only "local play does not record".
- D2. replay-playback fix round 1 (orchestrator): the replay thread's view-only state is really rebuilt from scratch on every publish (roster, stats, spawn markers, session reset before applying `convergentAt`), as its Doxygen promised, instead of narrowing the doc; a backward jump to the file start must not keep a later scoreboard.

## Open points for the developer (O)

## Plans

### PLAN-replay-recording (R1)
Servers, listen hosts and (by config) joined clients now record replay files: world keyframes with byte-delta chains, the spectator message stream and a restated keyframe group, with `/record`, F9, the F10 ring and a REC/SAVED label; `replay_info` summarizes a file. One fix round closed four header gaps and three behaviour edges (D1); reviewer_high mergeable. The label is unphotographed (scene viewer cannot show it; PLAYTEST 843).

MERGED `dee45bc`, `tools/run_tests.sh` 262/262 + smoke 1/1, `unused_deps.py --check` clean (496 targets), dependency graph at main's 11 render edges.

- STATUS: touched: new "Replays" subsection before Netcode.
- ISSUES: touched: new "Replay-recording leftovers".
- PLAYTEST: touched: §FC, steps 835-843.
- KEYS: touched: F9/F10 rows, `/record` line, tutorial F1–F10 inert.
- MAP: touched: new `replay` package section (the diff adds `src/unbound/replay/*.hpp`, `app/replay_label.hpp`).
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: `.handover/PLAN-replay-recording.md` folded into the leftovers; deleted with the worktree.

### PLAN-replay-playback (R2)
`./play --replay FILE` plays a recording in 3D with interpolated motion, ±400 % speed with reverse and tape-like sound, jumps, and the spectator cameras starting on the recorded viewer. One fix round (Doxygen placement, loadout screen via the config menu, view state rebuilt every publish (D2)); reviewer_high mergeable after it; the round's code diff (4 lines of logic) checked by the orchestrator instead of a second review. Nothing photographed (the scene viewer cannot load a replay).

MERGED `30e8841`, `tools/run_tests.sh` 267/267 + smoke 1/1, `unused_deps.py --check` clean (503 targets), dependency graph at main's 11 render edges.

- STATUS: touched: "Replays" subsection, playback paragraph.
- ISSUES: touched: new "Replay-playback leftovers" (incl. API drift for R4-R6).
- PLAYTEST: touched: §FD, steps 844-850.
- KEYS: touched: four `bind_replay_*` rows and the playback use of the Keypad keys.
- MAP: touched: replay `:playback`; app `session_feed.hpp`, `replay_thread.hpp`, `playback_view.hpp`.
- Plan file: deleted.
- Worktree and branch: removed.
- Journals: none.

## Points of attention
