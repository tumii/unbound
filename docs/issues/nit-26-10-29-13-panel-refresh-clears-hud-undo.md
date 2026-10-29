# Panel refresh on focus clears the HUD editor's undo history

Area: config/front-end
Where: `src/unbound/serve/config_page/config_page.html` (`loadConfigState`, called by `refreshFromDisk`)

With no unsaved domain edits, every tab focus or visibility change reloads the config state, and `loadConfigState` calls `hudResetUndoAndSelection()`. Switching away from the tab and back (for example after a save) clears the HUD editor's undo stack and selection. Done when a refresh keeps the HUD undo history and selection, or this is accepted.
