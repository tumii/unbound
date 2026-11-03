# Local-play respawn path: spawn rules, bot pouches, rebuild timing

Area: server/modes
Where: rules/spawn_state.hpp:makeSpawnState, GameHost, selectSpawn; local-play respawn path (app/session.cpp); local play respawn

Local-play respawn path: spawn rules, bot pouches, rebuild timing. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Local play bypasses server-side spawn-zone selection: Single-player local respawn rebuilds its whole `GameServer` from `makeSpawnState` directly instead of going through `GameHost`, so it bypasses `selectSpawn` (the safety net for a pick made before the team was known) and the minimum-separation rule. Harmless while local play seats one human and zones only matter for team modes. Route local respawn through `GameHost`.
- [ ] (b) Ego respawn in local play rebuilds every bot with a full pouch: An ego respawn in local play still rebuilds every bot with a full pouch (bots are only handled on the server path). Preserve bot pouches in local play too.
- [ ] (c) Decide: local play rebuilds the whole local world at death, not at confirm: Local play now rebuilds the whole local world (bots included) at the death, not at the confirm. Developer call.
