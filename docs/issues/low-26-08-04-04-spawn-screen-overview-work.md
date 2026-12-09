# Complete spawn-screen overview, markers and re-pick flow

Area: hud/ui
Where: spawn flow; spawn markers, minimap; drawBirdsEyeView, drawSpawnMarkers, OverviewTerrain; map screen; map-select overview of the drop map

One unit of work: complete spawn-screen overview, markers and re-pick flow. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **Picking a new spot during a spawn countdown is ignored**: Picking a new spot during an active countdown is not treated as a re-pick/reset: the confirm is committed and further confirms ignored. The countdown is short. Decided: a re-pick during the countdown resets the countdown.
- [ ] (b) **Spawn markers visible to everyone**: Team-only spawn-marker visibility is not implemented: all markers are visible to everyone. Belongs with the minimap work.
- [ ] (c) **Spawn-screen overview not built on the shared OverviewTerrain**: The spawn-screen overview should use zones plus markers layers on the shared `OverviewTerrain`, replacing `drawBirdsEyeView` and 2D `drawSpawnMarkers`, and allow setting the respawn location from it.
- [ ] (d) **Map screen draws no objective markers**: The map screen draws no objective markers, so neither hill reads as a base (pre-existing; first map whose mode is "the stand on the hill").
- [ ] (e) **Drop map overview: tower dots, hint box, peak kinks**: In the overview, ring towers are drawn as red dots and spheres as bone-coloured, the team hint box covers the NE quadrant (pre-existing layout), and the peak shows polygon kinks. Done when the overview marks towers and spheres distinctly, the hint box does not hide map content, and the peak is smooth.
