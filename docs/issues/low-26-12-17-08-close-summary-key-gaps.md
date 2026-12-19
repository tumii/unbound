# close_summary track key: unstated limits and no shell test

Area: replay capture (shell)
Where: `src/unbound/shell/shell.cpp` (the camera-track block), `src/unbound/shell/camera_track.hpp` (`CameraTrackState::closed_summary_keys`)

- [ ] A track released by a speed, camera or follow input never fires a later `close_summary` key; the key's Doxygen does not say so.
- [ ] `closed_summary_keys` only grows: after a backward seek past a key in an interactive replay the reopened summary is not closed again.
- [ ] No test pins the shell wiring (one close per key, nothing without a key, nothing later in the same frame reopening the summary); only captures show it.
Done when the header states both limits (or seek resets the count) and a shell test covers the wiring.
