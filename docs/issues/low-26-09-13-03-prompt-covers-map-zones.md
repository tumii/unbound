# Place join and team prompts clear of map zones and the map

Area: hud/ui
Where: join prompt placement; minimap prompt; team-pick toast on the map-select screen; join prompt on the map-select screen (app/main.cpp / ui)

One unit of work: place join and team prompts clear of map zones and the map. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **Centred "CHOOSE YOUR TEAM" prompt covers the east spawn circle at 1280x768**: At 1280x768 the centred "CHOOSE YOUR TEAM" prompt covers the east spawn circle of slice 1 (`slice_wars2/ms_768/100.png`). Same prompt-placement problem as the minimap item.
- [ ] (b) **Minimap steps-1/2 prompt centred on the window covers the map centre**: The centred steps-1/2 prompt is centred on the window while the map is offset left, so it covers the map's centre on dc (the crossing). Align it to the map rect.
- [ ] (c) **CHOOSE YOUR TEAM toast covers own-team zone on map preview**: The "CHOOSE YOUR TEAM" toast sits on the map preview and covers part of the own-team zone while two thirds of the frame are empty. Move it to empty space.
- [ ] (d) **Join prompt covers spawn zones on map-select screen**: The centred join prompt covers spawn zones on the map-select screen (at 720p almost all of the upper blue zone), the very zones the nag tells the player to find; the map preview is left of centre while the prompt is centred on the window. Done when the prompt no longer hides the zones (move it off the map or centre it on the preview).
