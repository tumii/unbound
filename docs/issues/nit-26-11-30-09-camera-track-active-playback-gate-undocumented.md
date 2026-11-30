# Camera track: the active-playback gate is not in the header

Severity: nit. Area: shell.

`stepShell` applies a camera track shot only when `session.replay_mode`, `session.camera_track` and `view.replay_playback.active` all hold (`src/unbound/shell/shell.cpp`, after `assembleFrame`). `shell.hpp`'s step 5 and the `ShellSession::camera_track` Doxygen in `frame_inputs.hpp` say only "in a replay", so the third condition, which `ReplayCameraTrackTest.ATrackIsIgnoredOutsideAnActiveReplay` pins, is not part of the contract.

Fix: add "with active playback (`view.replay_playback.active`)" to both sentences.
