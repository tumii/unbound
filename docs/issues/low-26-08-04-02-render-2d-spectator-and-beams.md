# 2D backend gaps: spectator camera and marker beams

Area: render-2d
Where: 2D backend camera, spectator queue line (`queue` HUD element); 2D marker beams

One unit of work: 2D backend gaps: spectator camera and marker beams. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **Spectator camera is 3D-only; spectator hotkey tool bar unbuilt**: On the 2D backend there is neither a fly nor a follow camera, so a spectator gets the side camera parked at the last live ego position. Also the spectating CSV's "hotkeys for players/places/flags + mini stats" bar is unbuilt (the duel spectator queue line shows only queue place + who is up next). Build 2D spectator cameras and the tool bar.
- [ ] (b) **2D backend draws no marker beams at all (turret or agent)**: The 2D backend draws no marker beams at all (turret or agent); wrist-laser criterion 7 holds in 3D only.
