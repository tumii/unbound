# The map editor draws the selection mark in the cuts away from its object

Area: maps
Where: `maps/tools/editor/views.js` (`selectionAabb`)

`selectionAabb` places the selected object with terrain height 0, while the cuts draw the objects on the real terrain. On `ubdev_testbed` region 0 is drawn high up and its yellow mark is a flat bar below the terrain; by the code, ground-relative structures and zones are affected too. Since the height window can be panned and zoomed, the mark can also lie outside the cut. Done when the yellow outline surrounds the selected object's own shape in both cuts.
Close by, from the same review: the cuts carry no axis name and no line at the observer's position, though a middle click in a cut moves it; and invalid text in a JSON field is lost together with its error when a middle click rebuilds the panel.
