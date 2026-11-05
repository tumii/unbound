# Replay playback and recording API/doc nits

Area: build/hygiene
Where: SpoolState, session_feed.hpp; session_feed, PlaybackView, lerpLen, lerpPoint, runReplayThread, LoopVoice::setRate; recording_session.hpp Settings/Status, ChainDecoder::feed, seen_replay_saves

Done when each item below is fixed.

- [ ] (a) `SpoolState` (plain data) lives in the algorithm header `session_feed.hpp`; split per the data/algorithm rule.
- [ ] (b) `session_feed` lives in `session:session_feed` and `PlaybackView` in `render/view_state.hpp` (later plans name other places); `LoopVoice::setRate` (and the existing `setCarveWork`) are unobservable except through the waveform and untested; `lerpLen`/`lerpPoint` don't say which way an exact .5 mm rounds; `runReplayThread`'s chat stamp `now` names no clock. Out of scope: melee-swing and mine-beep sounds in playback, projectile trails in reverse.
- [ ] (c) Missing `\brief`s on file-local helpers; new inline comments in `session.cpp`/`main.cpp`/`replay_format.hpp`; `Settings`/`Status` live in `recording_session.hpp` so app headers pull in the recorder stack (a data leaf would be cleaner); `ChainDecoder::feed` uses a local raw pointer; `seen_replay_saves` in `shell/frame_assembly.hpp` could miss a SAVED label across two sessions in one process.
