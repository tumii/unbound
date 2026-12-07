# The fade-through-black join snaps the outgoing clip to black and spends the fade on the incoming one

Area: capture
Where: `tools/clip_edit/edit.py` (`XFADE_TRANSITION`, the `"black"` transition: ffmpeg `xfade=transition=fadeblack`)

In `generated/advent/final/02.mp4` (300 ms joins) every join drops to black in about 3 frames and comes back up over about 15: at the 10750 join the mean brightness goes 147, 111, 53, 9, 0.2 over 10583 to 10667 ms, then rises from about 10683 to 10917. The last moment of each section vanishes abruptly instead of dimming. The same curve is in all seven joins of the video and will be in every advent video assembled with `tools/capture/advent/assemble.py`.
Done when a `"black"` join dims the outgoing clip over about as many frames as the incoming one brightens, with the darkest frame near the middle of the fade.
