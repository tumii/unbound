# Scene viewer: fixed kill feed and flag announcements clutter match shots

Area: tools
Where: `tools/scene_viewer/scene_viewer.cpp` (the fixed kill-feed and announcement fixtures naming "guy" and "bot_medium")

Every HUD shot carries the same fixed kill feed and three flag announcements, also in a shootout, which has no flags. In match shots they sit under the banner and beside the strip, so a judging shot shows overlaps the scene itself does not cause (`generated/sv/scene-viewer-match-modes/b_r1/1080/0.png`). Done when match shots can leave them out or they are built from the scene's own agents and mode.
