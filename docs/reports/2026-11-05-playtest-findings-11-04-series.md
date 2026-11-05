Next: D3, O1

# Playtest findings 11-04 series

Plans: PLAN-unique-round-ids, PLAN-settled-mine-linger (lane A, in that order); PLAN-go-live-respawn, PLAN-ego-round-winner, PLAN-rebuild-restarts-recording (lane B).

## Decisions (D)

- D1: All five plans run in the order above, two lanes at once; settled-mine-linger waits for unique-round-ids as its Sequencing asks.
- D2: No art critic in this series: none of the five plans changes render, HUD, menus, maps, models or effects.

## Open points (O)

## Plans

### PLAN-unique-round-ids
GameServer remembers each agent's round counter (fire events, living bodies) and seeds every resetAgent body past it, so a respawned agent's round ids never repeat; reviewer_low: mergeable with two nits (a `//` member comment in game_server.hpp, loose "was removed" wording in the plan's criterion). No fix round.
MERGED b0a9ffc, 601 unit + 2 smoke.
Checklist: touched STATUS (remote rounds bullet); unchanged issues (none opened or closed); touched PLAYTEST (P-NET-35); unchanged KEYS (no bindings); unchanged MAP (no header added or moved); plan deleted; worktree and branch removed; no journals.

## Points of attention
