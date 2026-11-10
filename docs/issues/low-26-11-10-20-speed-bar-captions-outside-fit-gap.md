# Speed-bar captions sit outside the 16 px fit gap

Area: hud/ui
Where: `render/hud_layout.cpp` `fitHudLines` (speed-bar height rule and the event-log height rule); `render/hud.cpp` speed-bar captions

`fitHudLines` keeps g = 16 px between the speed bars' rects and their neighbours, but the bars draw a "Speed" caption above and a "km/h" caption below their rect. With the shipped layout at 1280x720 the right bar's "km/h" ends at y 500 and the heavy's weapons backdrop starts at 504 (3-4 px apart, same at 1080), and the "Speed" caption starts at y 219 while a full event log may end at 216. Seen in the scene-viewer shot `tutorial_heavy_1280x720` of `tools/scene_viewer/scenes/hud_b_layout.sh`.
Done when the fit counts the captions as part of the bars' rects (or the captions move inside them), so 16 px of clear space separate caption text from the weapons and status boxes and from the event log, and a test pins it.
