# An edit made while a chosen map is still loading is lost without a question

Area: maps
Where: `maps/tools/editor/editor.js` (`openFile`, `openFromServer`)

The question about unsaved edits is asked when the map is chosen, but the open map is replaced only after the file is read or fetched. An edit made in between is lost, also when the map was clean at the choice. A slow server widens the gap. After a failed load the dropdown names a map that is not open.
Done when an edit during the load is kept or asked about, and a failed load gives the dropdown its old name back, each with a check in `maps/tools/editor_check`.
