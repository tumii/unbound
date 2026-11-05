# Tutorial map: own shots made no sound

Area: audio, app
Where: `src/unbound/session/sound_feed.cpp` (`ShotCueFilter::admits` and the shot cue path)

Playtest observation, verbatim: "some sounds did not come out on tutorial map (self shooting no sound, but explosions had), issue did not come back later on other maps."

Not reproduced. The explosions played, so the device and mixer were up; the local shot cue path is the suspect: the shot cue filter, or the tutorial's local session feeding shot events differently from a match.

Done when the cause is found and own shots sound on the tutorial map, or a repro shows it was a one-off of that run.
