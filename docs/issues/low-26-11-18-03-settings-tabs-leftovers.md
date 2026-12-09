# Settings tabs: false unsaved dots on first open, clipped last tab

Area: config/front-end
Where: app/config_menu.hpp `ConfigMenuState::saved`, `openConfigMenu`; app/config_menu.cpp `drawConfigMenu` tab bar; app/main.cpp startup window-mode fallback

The menu's unsaved signal (tab dot, "Unsaved changes in:" quit line) must be true; done when each item below is resolved.

- [ ] (c) A `player_uid` generated at load that cannot be persisted, and the startup window-mode fallback (`config.window_mode` rewritten without a save), each give a false dot on first open (player, graphics). Decided: refresh `saved` after the window-mode fallback; the uid keeps its dot.
- [ ] (d) At 1280x720 the tab bar scrolls; with "development" selected, its label is clipped by the scroll arrows ("developme"). Every tab name readable at the default width (wider window, or shorter labels) would remove the scroll; the developer's taste call. Decided: shorten the tab labels (e.g. "dev").
