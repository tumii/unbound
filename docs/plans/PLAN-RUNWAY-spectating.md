# PLAN-RUNWAY-spectating: what is left after the spectating series

Status: runway (not implementable; the first follow-up has two plans, the second none)
Branch: `main`
Source: docs/backlog/improve-spectating.md (human-owned)

## Follow-ups

- **Spectators on the scoreboard** (developer, 2026-12-22): a spectators group beside the teams, minimized by default to its number, opened by a click. Plans, in this order: `PLAN-spectator-list-wire.md` (the list reaches every client and replay), then `PLAN-scoreboard-spectators.md` (the group on the Tab board).
  Decided (developer, 2026-12-22): joiners that never spawned are listed by name; the click works only with a free cursor, and the group stays open or closed as it was left.
- **The large scoreboard during the game** (developer, 2026-12-22): the match-end scoreboard also available in play with a key of its own; the spectators group shows there too, and the board can free the cursor so that its click works in play. After the point above.

What the server still sends to modified clients is ISSUE 26-12-22-30.
