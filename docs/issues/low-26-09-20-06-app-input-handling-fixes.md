# Fix Alt+Enter chat, Escape repeat and mouse capture timing

Area: hud/ui
Where: chat input (ImGui EnterReturnsTrue); app/main.cpp; app map-screen Escape branch; app main loop mouse mode

One unit of work: fix Alt+Enter chat, Escape repeat and mouse capture timing. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **Alt+Enter with chat open submits chat line**: Alt+Enter with the chat field open still submits the chat line (ImGui `EnterReturnsTrue`) instead of toggling fullscreen. Ignore Enter with Alt held in the chat field.
- [ ] (b) **Holding Escape closes the loadout screen and then the map screen**: Holding Escape with the loadout screen open over an M-opened map screen closes the loadout screen and then, by key repeat, the map screen. The map-screen Escape branch does not filter `event.key.repeat`; filter it.
- [ ] (c) **Mouse-capture transitions after the mouse-delta read lag one frame**: Transitions applied after the mouse-delta read (death, spawn confirm, spectator camera swap, closing via the window X) take effect on mouse capture one frame later. Apply the capture state before the read or in the same frame.
