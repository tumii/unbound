# HUD series run log

Next: D3, O1

Plans: hud-layout (merged before this log), hud-seed-sync, event-distances, poll-wire, eventlog-lines, poll-session, vote-hud.

## Decisions (taken without the developer)

- D1 The series includes poll-wire and poll-session, because vote-hud starts only after poll-session and poll-session only after poll-wire.
- D2 Order and lanes: hud-seed-sync (pair low) and event-distances run in parallel (disjoint files); poll-wire follows event-distances (both edit `net/messages` and `rules/match.hpp`); eventlog-lines after hud-seed-sync and event-distances; poll-session after poll-wire; vote-hud last (after poll-session and eventlog-lines, both edit `hud.cpp`).

## Open points for the developer

## Plans

### hud-layout
Merged before this log: 8 px border, equal boxes, hugging weapons backdrop, aspect-fitted minimap, event log in the top-right corner.
MERGED 795b50c, 682 unit + 2 smoke.
