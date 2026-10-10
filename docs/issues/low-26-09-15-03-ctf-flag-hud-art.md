# CTF flag highlight, score bar and carried-flag art

Area: hud/ui
Where: hud flag highlight (j_team2_back_markers); render/hud.cpp; physics/flag_pose.hpp:heldFlagPose; CAPTURE marker label; flag render; scene viewer score box

One unit of work: cTF flag highlight, score bar and carried-flag art. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **CTF flag highlight box far wider than the flag**: The flag highlight box is about 3x wider than the flag (half-width 0.35 x pole height on a 0.25:1 object): corners sit in empty space, two markers interleave into eight brackets, and at 1080p the 10 px legs are specks on a 470 px box. Hug the flag and scale the leg length.
- [ ] (b) **CTF HUD layout and colour taste items**: (1) The score bar's side columns' second row sits higher than the centre clock, and the left third is empty with one flag off-stand. (2) Five saturated team-coloured borders appear at once while the speed bar stays borderless and looks orphaned (default taste, configurable). (3) Green feed lines over green terrain are the weakest of the three tones on `dangerous_crossing_t2`. (4) The carried flag's minimap pennant sits on top of the player's own marker.
- [ ] (c) **Carried flag covers too much of the first-person frame**: The carried flag patch covers about 11 % of the first-person frame at 720p and 1080p (about 16 % on the heavy suit), directly under the score bar's right column, and in the viewer layout sits in front of the distant home stand, blue on blue. Medium-suit framing reads 'visible' rather than 'barely visible'. Shrink or reposition the held pose; confirm in play.
- [ ] (d) **Flag marker and carried-flag art defects**: The world-space "CAPTURE" marker label draws over the score-box timer and announcement lines (and over the kill feed); a dropped and a home flag look identical with markers off; the flag snaps from the carried diagonal to upright at release; the scene viewer's scripted score box keeps "has the flag" after a throw.
