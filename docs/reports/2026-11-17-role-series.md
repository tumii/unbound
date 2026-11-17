# Spotting and roles series (2026-11-17)

Next: D1, O2

Lane: the spotting-and-roles plans, run one after another; runs alongside the visual-fidelity lane (docs/reports/2026-11-17-visual-fidelity-series-3.md).

## Decisions (taken without the developer)

## Open points (for the developer)

- O1: README lists the nine default callout names north-first while `k_default_callout_names` is south-first (index 0 South West), as the plan asked; tell the planner if index order should read in the README.

## Plans

### PLAN-map-callouts
Callouts are map data (manifest key, `.fpsmap`, orientation, export) with `calloutAt` falling back to nine compass cells; nothing in game reads them yet. Reviewer nit (loadMap Doxygen says "name count" for name length) left as is.
MERGED 5a5f833, 734 unit + 2 smoke.
Update: STATUS touched (maps bullet); issues unchanged (none filed or closed); PLAYTEST unchanged (no visible change); KEYS unchanged; MAP touched (world: map_callout, callout_area); plan deleted; worktree removed; journals none.

### PLAN-player-role-type
`PlayerRole` is a five-value leaf in `game/player_role.hpp` (CTF only); the summary decoder accepts its range and the role cell shows its abbreviation; `roleOf` still decides the role. Wire role bytes renumbered (offense 1->2, defense 2->3), accepted by the plan. Reviewer nits: transitive include filed as ISSUE 26-11-17-06; the string table `k_player_role_texts` is public beyond the plan's API sketch (left as is).
MERGED 325d9ea, 735 unit + 2 smoke.
Update: STATUS touched (match summary bullet); issues touched (26-11-17-06 filed, code link in messages.cpp); PLAYTEST unchanged (cell text only for roles roleOf never yields); KEYS unchanged; MAP touched (game: player_role); plan deleted; worktree removed; journals none.
