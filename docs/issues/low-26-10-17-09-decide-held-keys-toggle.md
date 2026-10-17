# Decide: held toggle keys repeat

Area: shell routing / input
Where: src/unbound/shell/routing.cpp (`routeEventStep`: `k_loadout_screen`, fly, overlay, view keys, `k_tutorial_respawn`)

Key repeats are not filtered for N (loadout screen), F5 fly, F3 overlay, Z and the direct view keys, X (side view) and the tutorial's K. Holding one flips the loadout screen, fly, the overlay or the view at key-repeat rate; holding K in the tutorial issues a suicide request on every repeat, which may kill a body the director just respawned (not verified at runtime). The routing header documents this as today's behaviour; other toggles (menu, map, respawn, replay, time scale, F11, spectator keys) ignore repeats.

- [ ] Decide whether these keys should ignore repeats like the others (then flip `HandlersWithoutRepeatGateFireOnRepeats` and `TutorialRespawnKeyAsksForSuicide` in `routing_test`).
