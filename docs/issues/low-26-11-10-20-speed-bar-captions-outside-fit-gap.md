# Speed-bar captions sit outside the 16 px fit gap

Area: hud/ui
Where: `render/hud_layout.cpp` `fitHudLines` (speed-bar height rule and the event-log height rule); `render/hud.cpp` speed-bar captions

`fitHudLines` keeps g = 16 px between the speed bars' rects and their neighbours, but the bars draw a "Speed" caption above and a "km/h" caption below their rect. With the shipped layout at 1280x720 the left bar's "km/h" glyphs end at y 457 and the voice-menu box (also the poll panel's rect, up all warmup) starts at 460, 2 px apart, so the caption sits nearer the box than its own bar (bar end 443, caption from 448); a full event log ends about 2 px above the right bar's "Speed" caption. Seen in `generated/sv/vgs-grid-view/closed_1280x720` and the menu shots of `tools/scene_viewer/scenes/vgs_menu.sh`.
Done when the fit counts the captions as part of the bars' rects (or the captions move inside them), so 16 px of clear space separate caption text from the weapons and status boxes, the voice menu and the event log, and a test pins it.
