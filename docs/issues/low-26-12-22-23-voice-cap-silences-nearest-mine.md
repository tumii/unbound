# The fourth blast of one owner silences the oldest, even the nearest

Area: audio
Where: `src/unbound/audio/sound_mixer.cpp` (the steal in `admitOneShot`'s caller)

By reading, not heard. At most three one-shots of one kind and source play at once; a fourth takes the place of the oldest, whatever its loudness, and a victim that has not begun is never heard. Led blasts are queued up to 3 ticks ahead and name their owner, so when four or more mines of one enemy go off together, the one at the player's feet can be the silent one.
Done when the quietest of the source's voices gives way, or the cap leaves out blasts, with a mixer test.
