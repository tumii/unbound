# Settings tabs: false unsaved dots, clipped last tab, stale comments

Area: config/front-end
Where: app/config_menu.hpp `ConfigMenuState::saved`, `openConfigMenu`; app/config_menu.cpp `drawConfigMenu` tab bar; app/main.cpp window-mode save; shell/hot_reload.cpp

The menu's unsaved signal (tab dot, "Unsaved changes in:" quit line) must be true; done when each item below is resolved.

- [ ] (a) `saved` changes only on menu open and on the menu's own loads and saves. A live `window_mode` edit auto-saves the graphics domain (`main.cpp` window-mode block) and a HUD hot reload re-reads the HUD file, both without touching `saved`: the graphics or hud tab keeps a dot for a file that already matches. Related: ISSUE 26-09-20-17 (a).
- [ ] (b) `openConfigMenu` fills `saved` with schema defaults for a domain whose `active.cfg` name is missing or invalid, while `loadGameConfigFromDomains` falls back to `default.<domain>.cfg`: a permanent false dot on that domain.
- [ ] (c) A `player_uid` generated at load that cannot be persisted, and the startup window-mode fallback (`config.window_mode` rewritten without a save), each give a false dot on first open (player, graphics).
- [ ] (d) At 1280x720 the tab bar scrolls; with "development" selected, its label is clipped by the scroll arrows ("developme"). Every tab name readable at the default width (wider window, or shorter labels) would remove the scroll; the developer's taste call.
- [ ] (e) Stale sentences: `config_menu.hpp` file header says the edits "apply live except the fields fieldAppliesLive names" (inverted: it names the live ones); `config_menu.hpp` `resolveSaveAsName`'s neighbour still says "save as"; `config_menu.cpp` "a plain Save-as click"; `app/BUILD.bazel` "load/save-as controls"; the `main.cpp` comment "Most fields are launch constants regardless".
- [ ] (f) `UnsavedDomainsTest.AChangeThatSerializesTheSameIsNotUnsaved` never asserts that the round-tripped value differs from the original, so it may only repeat the equal-configs case.
