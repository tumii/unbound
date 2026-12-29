# No sound plays until every voice clip is resampled

Area: audio
Where: `src/unbound/audio/sound_player.cpp` `runSoundThread` (the `SoundMixer` is built before the poll loop), `src/unbound/audio/sound_mixer.cpp` `SoundMixer::SoundMixer`

The sound thread resamples all clips of the six voice banks (390 with the default packs, 24000 Hz to 44100 Hz) before its first poll.
Until then the game plays nothing at all, shots and blasts included: about 5 s on the developer's machine, longer on a slower or loaded one.
Done when the first cue sounds as soon as the audio device is open, for example because a clip is resampled at its first use or on a worker while the mixer already runs.
