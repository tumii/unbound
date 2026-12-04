# Voice-menu element: small leftovers of the grid layout

Area: hud/ui
Where: `render/hud_layout.cpp` (`fitHudLines` bottom limit, `voiceMenuElement`), `serve/config_page/config_page.html` (syntax examples), `app/shell_panels.hpp` (`drawVoiceMenu` Doxygen), `render/hud.cpp`/`app/shell_panels.cpp` (box style)

- [ ] (a) `fitHudLines` bounds the speed bars by the first *enabled* `voice_menu` element, while `voiceMenuElement` (what is drawn) takes the first `voice_menu` element enabled or not and draws nothing when that one is disabled. A hand-written set with a disabled first and an enabled second voice menu shortens the bars for a menu that never draws. Done when both pick the same element.
- [ ] (b) The config page's syntax examples (`config_page.html` around lines 345 and 350) still show the old `eventlog ... size=396,208` and `voice_menu ... offset=52,-136 size=240,120` lines. Done when they match the shipped defaults or are marked as examples that are not the defaults.
- [ ] (c) `drawVoiceMenu`'s `\detail` states font metrics nothing backs ("76 px cells ... hold 14 characters a line") and says wrapping breaks "at spaces only", while ImGui's `CalcWordWrapPosition` also breaks after some punctuation. Done when the Doxygen states only what the code guarantees.
- [ ] (d) The voice-menu box has a neutral grey border and an untinted background while the status box directly below has the team border and tint; the two now sit side by side. The colours of the grid (amber keys, cell backdrops) are fixed: the `voice_menu` element has no colour attribute. Done when the box follows the HUD's team styling and its colours are part of the element's configurable style, or the developer accepts the difference.
