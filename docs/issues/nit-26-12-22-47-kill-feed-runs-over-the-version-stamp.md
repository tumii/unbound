# At 1280x720 long kill lines run over the version stamp

Area: hud
Where: `configs/default.hud.cfg`

In the default HUD at 1280x720 a kill line with names near the 32 byte limit starts left of the build stamp's end, so both texts overlap (scene viewer, `tools/scene_viewer/scenes/match_d_scoreboard_spectators.sh`). At 1920x1080 they do not touch.
Done when the two do not overlap at 1280x720 with the longest names.
