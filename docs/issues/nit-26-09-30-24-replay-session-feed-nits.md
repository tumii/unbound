# Replay playback and recording API/doc nits

Area: build/hygiene
Where: session_feed, PlaybackView, LoopVoice::setRate

Done when each item below is fixed.

- [ ] (b) `session_feed` lives in `session:session_feed` and `PlaybackView` in `render/view_state.hpp` (later plans name other places); `LoopVoice::setRate` (and the existing `setCarveWork`) are unobservable except through the waveform and untested. Out of scope: melee-swing and mine-beep sounds in playback, projectile trails in reverse.
