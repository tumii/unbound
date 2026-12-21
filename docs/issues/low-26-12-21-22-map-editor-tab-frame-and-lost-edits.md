# The map editor tab keeps a stale height and loses edits when another player is chosen

Area: serve
Where: `src/unbound/serve/config_page/config_page.html` (`sizeFrames`, `selectPlayer`, the first-start wizard)

Three small faults around the panel's map editor page, read from the code:
- `sizeFrames` runs only when a page is shown and on a window resize. Text that arrives in `#status` while the editor is open (the nameplate menu's save reply, the wizard's tutorial launch) makes the panel taller than the window: a vertical scrollbar, and a horizontal one with it, because `#page-editor` is `100vw` wide. The info page's frame has the same stale height.
- Choosing another player in the nameplate menu calls `location.reload()`, which discards the unsaved map without a question.
- With `#editor` and no player yet, the editor frame holds the keyboard under the first-start wizard, and closing the wizard does not give it back.
Done when the frame follows the status line's height, choosing a player keeps or asks about an edited map, and the wizard takes and returns the focus.
