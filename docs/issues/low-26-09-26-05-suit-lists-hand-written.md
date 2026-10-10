# Hand-written suit lists should read suit::k_suits

Area: maps/world
Where: app/loadout_screen.cpp:120; app/session.cpp spawnBots; serve/config_server.cpp loadoutTablesJson; tests/stress/stress_harness.cpp; render/entity_renderer.hpp k_suit_mesh_count

These places hand-write suit lists or counts that could read `suit::k_suits`: `app/loadout_screen.cpp:120` (a local `k_suits` that shadows the table), `app/session.cpp` `spawnBots`, `serve/config_server.cpp` `loadoutTablesJson`, `tests/stress/stress_harness.cpp`, `render/entity_renderer.hpp` `k_suit_mesh_count = 3`. Derive them from the table.
