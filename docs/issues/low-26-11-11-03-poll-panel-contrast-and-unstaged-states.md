# Poll panel: open cells barely differ from the panel; several states unstaged

Area: hud/ui
Where: `app/shell_panels.cpp` `drawPollPanel` (open-cell colour); `tools/scene_viewer/scene_script.hpp` `--poll` presets; `shell/shell.cpp` the poll-panel hint (`menu_reachable`, key name)

- [ ] (a) The vote bar's open cells (RGB about 43,46,39) sit one small step from the panel background over default terrain (about 54,68,35); the open part reads only through the 1 px dividers, and with 20 or more eligible voters the cells drop below 4 px and the open part nearly vanishes. Seen in `generated/sv/vote-hud/vote_720/0.png`. Done when the open track is clearly distinct from the panel at any voter count.
- [ ] (b) `--poll vote|ready` cannot stage an own ballot ("you: yes"), "Unready" with its hint, the chat-command hint, a long question wrapped over several rows, a pending map switch ("MAP CHANGE"), or a large `eligible` count; none of those was judged on a picture. Done when the viewer can stage them and a critic batch has judged them.
- [ ] (c) With `bind_voice_menu` unbound (both slots empty) the hint reads " Y yes    N no" with no key name although the menu cannot open; it should fall back to the chat form ("/y yes   /n no").
