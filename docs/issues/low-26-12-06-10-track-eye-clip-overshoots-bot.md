# A clipped capture-track eye overshoots past the bot and pops back when the line clears

Area: capture
Where: `src/unbound/shell/camera_track.cpp` `cameraTrackShot` (`clipped_rig`), `ui::clippedTrackEye`

A `follow` eye is pulled in along the line to the key's look-at point, which for a follow key sits ahead of the bot. When the blocking wall stands beside or behind the bot, the clipped eye ends at or past the bot and looks away from it. Seen with `follow @63450 0 eye 2600,-4200,2400 at 0,2500,1200` on `dangerous_crossing_t2` (63400 to 64600 ms, 60 fps): frames 18 to 22 the bot fills the frame, 23 to 31 only its forearm shows, 33 to 57 (about 0.4 s) the bot is out of frame. When the line clears the eye snaps back over consecutive frames (57 to 61: no bot, gun tip, bot at half frame, medium close-up, normal distance), and `feature_dangerous_crossing_t2.track.ubd` shows a one-frame close-up at the cut into `follow @64400`. Every such frame is still better than an unclipped eye inside the wall.
Done when a clipped follow eye stops on the bot's side of the obstruction (clipped toward the bot rather than the look-at point) and the clip eases in and out instead of changing framing every frame.
