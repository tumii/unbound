# Replay playback and recording API/doc nits

Area: build/hygiene
Where: session_feed, PlaybackView, LoopVoice::setRate, ChainDecoder::feed, seen_replay_saves

Done when each item below is fixed.

- [ ] (b) `session_feed` lives in `session:session_feed` and `PlaybackView` in `render/view_state.hpp` (later plans name other places); `LoopVoice::setRate` (and the existing `setCarveWork`) are unobservable except through the waveform and untested. Out of scope: melee-swing and mine-beep sounds in playback, projectile trails in reverse.
- [ ] (c) `ChainDecoder::feed` uses a local raw pointer; `seen_replay_saves` in `shell/frame_assembly.hpp` could miss a SAVED label across two sessions in one process. Decided: reset `seen_replay_saves` on a new recording session (or key it by a session id).
