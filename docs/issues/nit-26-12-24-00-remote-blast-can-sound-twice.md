# A remote blast can sound twice when its fire and explosion arrive together

Area: session, sound
Where: `src/unbound/session/client_session.cpp` (`lead_detonations`, the `k_game_events` case), `LedExplosions`

When a remote round's `k_fire` and `k_explosion` are both taken in before the same reconstructor step, the server's explosion plays its sound because nothing was led yet.
The step can then report a detonation of the same round, and `lead_detonations` plays a second blast sound without asking whether the server's already played.
Found by reading; not reproduced.
Done when a round's blast sounds once whatever the order of its events and steps, with a test that takes in both events before one step.
