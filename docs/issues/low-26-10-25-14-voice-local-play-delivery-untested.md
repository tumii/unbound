# Local-play voice delivery in the physics thread has no test seam

Area: app/session, voice commands
Where: `src/unbound/session/local_session.cpp` `runPhysicsThread`, the `voice_buffer` block (admit, publish chat line and sound, or the wait line)

The host and joined-client paths are covered through `GameHost` (`routeVoiceCall`, `takeLocalVoiceLines`), `GameServer` (`admitVoiceCall`, `voiceReaches`) and `app/voice_feed`, but local play admits and delivers inline in the thread main, so the "said -> chat line + sound" and "rate-limited -> private wait line" branches for the ego are reached by no test. A regression there shows only in play (P-VGS-01, P-VGS-06).

Done when the local-play branch goes through a pure helper (or the `GameHost` local path) that a test exercises for both outcomes.
