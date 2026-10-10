# Make every key configurable via the descriptor table

Area: config/front-end
Where: app/main.cpp raw scancodes; docs/KEYS.md

Movement/view/weapon/menu keys are rebindable `Binding` fields, but the scoreboard (Tab), suit pick (1/2/3), team pick (F1-F4/F5/F8), spawn confirm (Enter), fly camera (F5), debug overlay (F3) and the spectator camera keys are raw scancodes compared in `app/main.cpp`, invisible to the browser panel and in-game menu. Goal: all keys configurable through the one descriptor-table path; update `docs/KEYS.md` with any binding change. F5/F3 mean different things on the map screen and in play, so folding them into bindings must preserve the `app_mode` gating or they double-fire.
