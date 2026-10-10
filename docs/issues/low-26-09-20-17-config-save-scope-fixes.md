# Config save writes more than intended

Area: config/front-end
Where: app/main.cpp top-of-frame block; saveConfigDomain; app/main.cpp window-mode catch block; config panel Save; default domain; config save-as

Make config saves touch only what was edited and recover from bad defaults; done when each item below is resolved.

- [ ] (a) A window-mode change (F11 or settings edit, which applies live and auto-saves) saves the WHOLE graphics domain via `saveConfigDomain`, so unsaved graphics edits from an open settings menu are written too; only `window_mode` was meant to be saved. The developer decides; options include saving only `window_mode` or dropping it from `fieldAppliesLive` to restore "restart to apply".
- [ ] (b) `main.cpp`'s inner catch for the window-mode save has an explanatory inline comment; GUIDELINES wants none. Remove it.
- [ ] (c) A default domain with a parse error, or the startup window-mode fallback, makes every in-game Save prompt with no edit; the panel gives a persistent 409 there. A key missing from a shipped default file gives a 409 the user cannot clear from that bar. Offer a repair path or ignore the unchanged domain.
- [ ] (d) A per-domain save-as that resolves to default also saves the other domains. Save only the chosen domain.
