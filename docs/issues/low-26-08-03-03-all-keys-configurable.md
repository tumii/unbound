# Make every key configurable via the descriptor table

Area: config/front-end
Where: shell/routing.cpp and shell/frame_assembly.cpp raw `k_key_*` codes; docs/KEYS.md

Movement/view/weapon/menu keys are rebindable `Binding` fields, but the scoreboard (Tab), loadout pick (1-9), team pick (F1-F4/F5/F8), Enter as the respawn key on the spawn screen, debug spectate (F5) and debug overlay (F3) are raw key codes (`k_key_*`) compared in `shell/routing.cpp` (Tab in `shell/frame_assembly.cpp`), invisible to the browser panel and in-game menu. Goal: all keys configurable through the one descriptor-table path; update `docs/KEYS.md` with any binding change. F5/F3 mean different things on the map screen and in play, so folding them into bindings must preserve the `app_mode` gating or they double-fire.
