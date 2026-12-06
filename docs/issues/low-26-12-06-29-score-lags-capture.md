# The HUD score digit lags a flag capture by up to more than half a second

Area: hud
Where: `src/unbound/render/hud.cpp` `drawScoreElement`

In the advent 02 route captures the score flips 150 ms after katabatic's capture, not within 370 ms of dangerous crossing's, and not within 600 ms of raindance's (raw frames `cap_raindance_t1/frame_001250..001288` show 0:0 at clock 29:16). A capture clip cannot rely on the score to confirm the capture.
Done when the score changes on the frame the capture line appears, or the cause of the delay is named.
