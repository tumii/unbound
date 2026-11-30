# Camera track: speed command without a shot is undocumented

Severity: nit. Area: shell.

`stepShell` step 5 in `src/unbound/shell/shell.hpp` says the track's playback speed command is issued "at the shot's time", which reads as if a shot must exist. The code (`shell.cpp`) evaluates `trackSpeedPercent` at the displayed recording time whether or not `cameraTrackShot` returns a shot, so the speed also runs before the first camera key, on a `pov` key and with the follow agent absent; that behaviour is right, only the sentence is ambiguous, and no test covers a speed key where no shot exists. The Release paragraph also does not say outright that a key releases regardless of `view.replay_playback.active` (it does). The HUD speed dial's release is untested.

Fix: say "at `displayedRecordingNs(view.replay_playback, sub_tick_frac)`, whether or not a shot exists" and "regardless of active playback", and add the two tests.
