# Map editor JS: shared CRC32, Z-fit caching, pollBake

Area: tools
Where: maps/tools/png.js, maps/tools/zip.js; maps/tools editor.js:updateSectionZFit, terrainMinMax; maps/tools editor.js:pollBake

Small code fixes in the browser map editor (`maps/tools`); done when each item below is resolved.

- [ ] (a) The browser editor's `png.js` and `zip.js` each implement their own CRC32. Share one.
- [ ] (b) `updateSectionZFit` rescans every sample of every layer once per brush-stroke frame because a stroke replaces the `layers` array (identity cache misses). A stroke always replaces the active layer's samples, so the fix is per-layer min/max caching in `terrainMinMax`, keyed by layer sample identity. Done when a brush stroke on a large map does not rescan untouched layers.
- [ ] (c) `pollBake` re-arms on every state other than `done`, so a server that reports a new state would poll forever. Fine while the server only knows idle/running/done; stop on unknown states.
