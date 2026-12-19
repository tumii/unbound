# A waiting loop releases the flyby grace voice by the wrong gain

Area: audio
Where: `src/unbound/audio/sound_mixer.cpp` `SoundMixer::setScene`, the release of the quietest grace voice

When a newcomer waits for a voice, the mixer releases the quietest grace voice of its kind, rated by the audible gain of its last source (`sound_mixer.hpp` `setScene`). A k_flyby voice is rated there by `spatialize(listener, position).gain`, while its audible gain is `flybyGain(closestApproachMm(...))`; the own-loop and k_beam_hum cases use their own gains. So a near-missing flyby can be released ahead of a quieter one.

Coder of the beam hum loop, pre-existing; medium confidence, not measured in play.

Done when the release rates every kind by the same gain the candidate selection uses.
