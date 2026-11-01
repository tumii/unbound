# M during a kill-cam is never a spawn-screen reopen

Area: shell, spawn funnel
Where: `src/unbound/shell/death.cpp`, `KillCamMapKey` branch of `updateDeath`'s event handling

The branch opens the spawn screen by M and sets `spawn_screen_by_map_key` but leaves `reopen_with_spot` false. A dead, held player with a remembered spot therefore gets different close behaviour depending on whether a kill-cam was showing: a loadout pick does not close the screen, and a spawn pick always closes it whatever `auto_close_spawn_screen` says. Medium confidence, from reading the code.

Done when M during a kill-cam gives the same `ui::reopenWithSpot` result as M after it, or the difference is accepted.
