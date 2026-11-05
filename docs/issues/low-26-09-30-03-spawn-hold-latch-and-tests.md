# Spawn-hold latch in menus and kill-cam test gaps

Area: hud/ui
Where: spawn-hold release latch in src/unbound/app/main.cpp and the session thread mains; killcam_smoke_test; config menu test

One unit of work: spawn-hold latch in menus and kill-cam test gaps. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **Latched spawn release fires while settings or loadout screen is open**: The latched spawn-hold release fires even while the settings menu or the loadout screen is open; the latch clears only on leaving play, on a new kill-cam, or when the key is no longer held. Done when a release latched before a menu opened is held back (or cleared) while a menu has focus, with a test.
- [ ] (b) **FOV/spawn-key test gaps**: Return held and ready in the kill-cam (the case that changed from `k_spawn_now` to `k_skip_and_release`) is not pinned; no test shows the checkbox in the menu or the browser schema; `killcam_smoke_test`'s name still says SpawnNow.
