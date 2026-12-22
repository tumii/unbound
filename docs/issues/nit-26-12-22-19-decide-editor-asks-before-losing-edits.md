# Decide: the map editor asks before unsaved edits are lost

Area: maps
Where: `maps/tools/editor/editor.js` (`hasUnsavedEdits`)

Only choosing another player in the configure panel asks before unsaved map edits are lost. Opening another map, New, a reload, Back and closing the tab lose them without a word. Recommendation: ask there too, on `Editor.app.hasUnsavedEdits()`.
Done when the developer has decided, and the editor asks if the answer is yes.
