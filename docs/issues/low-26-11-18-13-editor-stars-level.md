# Map editor: the skybox stars checkbox drops a stars level

Area: map editor (`maps/tools/editor/editor.js`)
Where: the "skybox stars" checkbox in the skybox panel

Done when the editor shows and edits `skybox.stars` as a level from 0 to 1, and keeps an authored level.

- [ ] The checkbox shows `stars !== false`, so `"stars": 0` reads as checked; unchecking and rechecking replaces any level (e.g. 0.3) with the full default. Matters once manifests author levels (sky light per map).
