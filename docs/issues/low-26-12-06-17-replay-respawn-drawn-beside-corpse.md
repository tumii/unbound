# Replay: a killed agent is drawn beside its corpse while respawning, and the dropped flag vanishes

Area: replay, render
Where: replay world interpolation (`src/unbound/replay/interpolate.hpp` `interpolateWorld`) of a client recording across a death and respawn

In the 211148 client recording (advent 02 gameplay clip B, capture 210165 to 211055 ms at 30 fps, `generated/advent/02/cap_gameplay_b/`): agent 0 is absent from the recorded world 210700 to 210740, reappears at 210750 and is drawn interpolating from the death spot to its spawn about 207 m away; frame 58 shows a second agent 0 with flag and weapon beside its own body; in frames 59 to 62 (210755 to 210785) the dropped flag is not drawn and then pops back. A `follow`, `orbit` or `look_at` key on an agent that leaves the world falls back to the replay's first person silently, so a track cannot stay on a kill without a hand-computed `pose` key.
Done when a respawn does not draw the agent travelling from its corpse, and the dropped flag stays drawn. A track key whose agent is gone keeps the first-person fallback (documented on `cameraTrackShot`).
