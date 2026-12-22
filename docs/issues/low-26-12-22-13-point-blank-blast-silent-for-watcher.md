# A known enemy's point-blank blast can be silent for a dead player on the host

Area: session, audio, spectating
Where: `src/unbound/session/session_sounds.cpp` (`produceAuthoritativeSounds`, the led `k_explosion`; `SoundDiffer::emit`), `src/unbound/audio/sound_knowledge.cpp` (`soundAudible`)

On a host and in local play the look-ahead queues an explosion up to 3 ticks early with its round's id but without `source_id`. When the round was fired in the same tick (a disc's impact within about 4 m of the muzzle: a disc jump, a point-blank shot), the watcher's list does not hold the round yet, so the sound thread drops the event for good, and the authoritative event, which names the owner, is suppressed as already played. The shot is heard, the blast is not. It needs an enemy the team knows but who is outside every detection sphere at that moment. A joined client is not affected (`lead_detonations` sets `source_id`). Found by reading, not heard.
Done when the led explosion carries its owner as `source_id`, and a test takes a led blast of a known enemy through the filter (`watcher_sounds_smoke_test.cc` uses an empty scheduled set).
