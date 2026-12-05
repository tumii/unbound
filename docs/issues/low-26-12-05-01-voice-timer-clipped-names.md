# Voice-timer rows clip long names through a glyph, and a long `what` can run over the side letter

Area: render/hud
Where: `src/unbound/render/hud.cpp` `drawVoiceTimersElement`

A name longer than its room is cut at a pixel, 6 px before `what`, so it ends on half a glyph that reads as a wrong letter ("Bartholom" plus half an "e", "Maximilian_Longr"), and with only that gap the name and the action text run together (scene viewer `long_name` and `long_both` shots at 1280x720 and 1920x1080, art critic should-fix). A `what` wider than the space between the text start and the seconds is right-aligned with no lower bound and draws over the "O"/"D" letter on the first row; the shipped `what` strings fit at 220 px and 13 px, so this is latent until a longer call is added.

Done when a clipped name ends on a whole glyph with a truncation mark (as the voice grid's "...") and a visible gap before `what`, and a `what` that does not fit never draws over the side letter.
