# Map editor tool shortcuts fire with Ctrl held, and a stale grabbed point redirects Delete

Area: tools
Where: `maps/tools/editor/editor.js` `onKeyDown`, `KEY_TOOL`, `placeFeature`, `deleteSelectionOrVertex`

- [ ] (a) `onKeyDown` looks up `KEY_TOOL` without checking modifiers, so Ctrl+C switches to the Cliff tool (also Ctrl+S Smooth, Ctrl+A Arc, Ctrl+B Box, Ctrl+W Wedge, Ctrl+V Select) and drops a draft in progress.
- [ ] (b) `state.selectedVertexIndex` survives placement, tool changes and undo: after grabbing a point of one cliff and drawing another, Delete removes a point of the new cliff; after an undo that shortens a cliff the index can point past its end and Delete pushes an empty undo step. The grabbed point is never highlighted.

Done when tool keys ignore Ctrl/Meta and the grabbed vertex resets on every selection change.
