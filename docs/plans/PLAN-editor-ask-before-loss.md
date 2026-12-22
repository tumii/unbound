# PLAN-editor-ask-before-loss: the map editor asks before unsaved edits are lost

Status: ready
Pair: low
Backlog source: none; developer decision 2026-12-22 on ISSUE 26-12-22-19 ("yes ask")
Concept sources: none (an authoring tool; no guidance row covers the editor)
Owner of the plan: planner + developer.

## Goal

An author of a map cannot lose unsaved work without being asked. Today only choosing another player in the configure panel asks.

## Scope

- In: a question before unsaved edits are lost by opening another map (dropdown or file), New, reload, Back, closing the tab, following a link away, and quitting the panel. Exactly one question per action. Closes ISSUE 26-12-22-19.
- Out: autosave, recovery after a crash, a "modified" mark in the page, a different rule for what counts as an edit (`hasUnsavedEdits` stays as it is: moving the observer and choosing the active layer count).

## Current state

- `maps/tools/editor/editor.js`: `hasUnsavedEdits()` compares `state.model` with `state.cleanModel`; `Editor.app = { init, hasUnsavedEdits }`. `openFile(file)`, `openFromServer(name)` and `createNew()` replace the model without a question. `init()` wires `#openInput` and `#mapSelect` (`change`) and `#newButton` (`click`). The code link `// ISSUE 26-12-22-19` stands above `hasUnsavedEdits`.
- `src/unbound/serve/config_page/config_page.html`: `selectPlayer(config)` asks, posts, then calls `location.reload()` (the page's only reload). `quitPanel()` asks, posts "quit" and replaces the page's body, which removes the editor's iframe without any `beforeunload`.
- `src/unbound/serve/config_server.hpp` documents both dialogs' texts (comment only); `config_server_test.cc` searches the served page for the quit text.
- `maps/tools/editor_check/` drives the editor in Chromium, run by hand. Its `EditorPage.open` and `panel_checks.pick` open maps over edited ones, and `choose_player` collects dialog messages.
- Playwright without a `dialog` listener dismisses every dialog, except `beforeunload`, which it accepts (docstring of `Page.on("dialog")` in the installed 1.66.0). So the existing opens over an edited map would be refused after this change: the driver must answer.

## Design

All in the editor, with two calls from the panel. No new file, no new module edge, no config key.

1. **`editor.js`, one helper:** `mayDiscardEdits(question)` returns true at once when `!hasUnsavedEdits()`, otherwise `window.confirm(question)`.
2. **Dropdown** (`#mapSelect` change): the question is `The map has unsaved changes. Open another map and lose them?`. On no, the dropdown shows again what it showed before the change, so choosing the same map again asks again. Keep the last accepted value in `state.mapOption` (initially `""`), set on yes. The empty option opens nothing and asks nothing, as today; it still updates `state.mapOption`.
3. **Open button** (`#openInput` change): the same question, after the file was chosen and before it is read. In both cases set `dom.openInput.value = ""` after taking the `File`, so the same file can be chosen again.
4. **New:** `The map has unsaved changes. Start a new map and lose them?`, before the first size prompt. On no, no prompt appears.
5. **Leaving the page:** `init()` adds a `beforeunload` listener on `window`: with unsaved edits it calls `evt.preventDefault()` and sets `evt.returnValue = ""`; without, it does nothing. The browser shows its own text. The listener sits in the editor's own window, so it works from disk and inside the panel's iframe (a child frame's `beforeunload` takes part when the panel's page unloads).
6. **`Editor.app.discardEdits()`** makes the open map count as saved (`state.cleanModel = state.model`). `selectPlayer` calls it after the POST succeeded and right before `location.reload()`, so its own question is the only one. When the POST fails, the edits still count as unsaved.
7. **`quitPanel`:** with unsaved edits the question is the present text followed by ` The map editor has unsaved changes; they will be lost.` Without, the text is unchanged. Both functions read the editor through one page function `editorApp()`, which returns the frame's `Editor.app`, or null while the editor is not loaded; `selectPlayer`'s own lookup is replaced by it.

### Public API sketch

```js
/** \brief Whether the caller may drop the open map: true without unsaved edits, otherwise the
 *   user's answer to confirm(question). */
function mayDiscardEdits(question)

/** \brief Counts the open map as saved without saving it, for a page that has already asked and
 *   is about to unload: hasUnsavedEdits() is false until the next edit. Does nothing without a
 *   map. */
function discardEdits()   // exported as Editor.app.discardEdits
```

`openFromServer`'s comment loses "discarding unsaved edits without a prompt" and says that the caller has asked. `config_server.hpp`, page contract: after the `panel-quit` text add

```
//                                 While the loaded editor has unsaved edits the text goes on with
//                                 " The map editor has unsaved changes; they will be lost.".
```

and to the player-menu paragraph add that a yes asks nothing further, although the editor itself asks (`beforeunload`) before any other unload of the page with unsaved edits.

### Blast radius

`config_server.hpp` (comment only) is in `//src/unbound/serve:serve`: 16 dependents. `editor.js` and the page are embedded in the client. Changed files: `editor.js`, `config_page.html`, `config_server.hpp`, `maps/tools/README.md`, `editor_check/session.py`, `editor_check/panel_checks.py`, `editor_check/editing_checks.py`, the deleted issue file. About 40 coder turns.

### Derived data

None: no map, layout, hash or wire format changes.

## Acceptance criteria

1. With unsaved edits: the dropdown, the Open button, New, reload, Back, closing the tab and quitting the panel each ask exactly once; "no" keeps the map, its undo history and the view.
2. Without unsaved edits (no map, just opened, just made, just saved, every edit undone) none of them asks because of the editor; the panel's own quit question stays.
3. After "no" in the dropdown it shows the map it showed before, and choosing the refused map again asks again.
4. Choosing another player with unsaved edits asks once in total and then reloads.
5. Saving from disk (a download) raises no question.
6. `docs/issues/nit-26-12-22-19-*.md` and its link in `editor.js` are gone.

## Test contract

- `config_server_test.cc` (tester): the served page still holds the quit question's present text, and holds ` The map editor has unsaved changes; they will be lost.`; the served editor files' `editor.js` holds both question texts of Design 2 and 4. Nothing else of the page is pinned.
- `//maps/tools:editor_scripts_test` and `//src/unbound/serve:page_scripts_test` stay green (they compile the scripts).
- Browser behaviour is checked by `editor_check`, which the coder extends in this plan (it is a script run by hand, not part of the suite):
  - `session.py`: a context manager `answering(page, accept)` that yields the list of `(type, message)` of the dialogs it answered and removes its listener at the end. `EditorPage.open` and `panel_checks.pick` use it with `accept=True`; `choose_player` is built on it.
  - group `editing`, from disk, with one edit made by mouse: Open refused keeps the model and the status line; Open accepted loads; New refused shows one dialog of type `confirm` and no `prompt`; a reload started inside the page (`setTimeout(() => location.reload(), 0)`) raises one `beforeunload`, and refused, the model is still there. After a Save and after undoing the edit the same reload raises none. The Save itself raises none.
  - group `panel`: dropdown refused shows the old name again and choosing the same map asks a second time; quitting with an edit, refused, asks with the longer text and the panel still answers; choosing a player with an edit, accepted, raises exactly one dialog, the player question.
- Not to be tested: the browser's own `beforeunload` text; `state` internals.

The coder runs `python3 maps/tools/editor_check/check.py` when the command sandbox lets Chromium start; it does not there today (`socket() failed: Operation not permitted`, `probes/map-editor-dom-1/`), so the orchestrator runs it before the merge. Expected: 0 failed.

## Playtest steps

- P-MAP-143 Leaving an edited map in Firefox (`./run_map_editor`; Chromium is checked by script): open `ubdev_testbed`, draw a box, then press F5, the Back button and Ctrl+W, choosing to stay each time. Correct: the browser asks each time and the box is still there. Then Save and press F5: no question. Wrong: the page goes without asking, or asks after a save. Afterwards `git checkout maps/ubdev_testbed_source` and delete a new `maps/ubdev_testbed_source/editor.json`.

Supersedes none.

## Sequencing

1. `editor_check/session.py`: `answering`, used by `open`, `pick` and `choose_player` (no behaviour change yet).
2. `editor.js`: helper, the three question points, `beforeunload`, `discardEdits`, comments; delete the issue file and its link.
3. `config_page.html` and `config_server.hpp`: `editorApp()`, `selectPlayer`, `quitPanel`, the contract.
4. The new `editor_check` checks; `maps/tools/README.md`: one bullet under "Browser editor" ("The editor asks before unsaved edits are lost …").

No conflict with other ready plans on `main`. `PLAN-licence-notices` touches none of these files.

## Not established

No part of this was run while planning. The iframe's `beforeunload` and the single question on a player change are confirmed first by the checks above.

## Open questions

None.
