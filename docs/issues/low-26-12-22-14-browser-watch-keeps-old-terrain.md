# A browser watch keeps the old terrain after a map change

Area: serve
Where: `src/unbound/serve/config_page/config_page.html` (`pollOverview`, `watchTerrain`, `toggleWatch`)

The page asks for the terrain only while `watchTerrain` is null, and only `toggleWatch` resets it. A watch left open across a map change draws the new map's dots on the old map's terrain and at its scale until the box is unticked and ticked again. With a spectator delay, a watch opened within the delay after a map change gets the old map's terrain (rightly, its frames are the old map's) and then keeps it when the new map's frames come. The overview answer carries the map's size, but two maps of one size cannot be told apart by it.
Done when the page asks again after a map change, for example by a map generation or name in the overview answer, with a page test.
