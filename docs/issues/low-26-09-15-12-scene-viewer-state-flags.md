# Scene viewer: scoreboard, connect, advanced menu, death states

Area: tools
Where: scene viewer; scene viewer ConnectProgress; --menu-focus handling in the loadout screen; tools/scene_viewer/scene_viewer.cpp ConfigMenuState

Add scene viewer flags so UI states can be photographed; done when each state below can be captured.

- [ ] (a) The SCORE column and the Tab board are unphotographed: the scene viewer has no scoreboard flag and no second client (so grey rows and a joined client's blast also have no picture). Add a scoreboard flag and a second-client option.
- [ ] (b) The scene viewer passes a default `ConnectProgress`, so the checklist state cannot be photographed; add a `--connect-seconds` flag.
- [ ] (c) `--menu-focus arm` neither highlights nor scrolls to the arm entry. Make it focus the arm slot like the other slot names.
- [ ] (d) The scene viewer cannot set the advanced tick (`ConfigMenuState` is default-built); add a `--menu-advanced` flag so the ticked menu can be photographed.
- [ ] (e) The K/M prompt, kill-cam label per cause, zoom-out, nag and blink, and the drag arrow have never been photographed because the scene viewer has no death, pick or nag state. Add those states to the scene viewer so they can be captured and judged.
