# HUD series run log

Next: D5, O1

Plans: hud-layout (merged before this log), hud-seed-sync, event-distances, poll-wire, eventlog-lines, poll-session, vote-hud.

## Decisions (taken without the developer)

- D1 The series includes poll-wire and poll-session, because vote-hud starts only after poll-session and poll-session only after poll-wire.
- D2 Order and lanes: hud-seed-sync (pair low) and event-distances run in parallel (disjoint files); poll-wire follows event-distances (both edit `net/messages` and `rules/match.hpp`); eventlog-lines after hud-seed-sync and event-distances; poll-session after poll-wire; vote-hud last (after poll-session and eventlog-lines, both edit `hud.cpp`).
- D3 hud-seed-sync ran without an art critic: its only visible change is the no-file fallback (judged equal to the shipped file from one `--hud default` shot by the orchestrator) and the F3 widget position (unphotographable, P-HUD-39).
- D4 hud-seed-sync's round 1 changed one Doxygen sentence (`drawDebugVectors3d` fallback); diff read by the orchestrator, no tester rerun: the claim has no public seam, confirmed untestable by tester and reviewer.

## Open points for the developer

## Plans

### hud-layout
Merged before this log: 8 px border, equal boxes, hugging weapons backdrop, aspect-fitted minimap, event log in the top-right corner.
MERGED 795b50c, 682 unit + 2 smoke.

### hud-seed-sync
`defaultHudLines()` and `GameConfig{}` now equal `configs/default.hud.cfg` line for line, pinned by tests; the F3 force widget sits left of the right speed bar; status bars default to 200 px. One header-only fix round.
MERGED a854ae3, 682 unit + 2 smoke.
Checklist: STATUS touched (HUD bullet, scene-viewer pitfall removed); issues unchanged (none left over); PLAYTEST touched (P-HUD-39); KEYS unchanged (no binding); MAP unchanged (no new header or module); plan deleted; worktree and branch removed; journals none.
