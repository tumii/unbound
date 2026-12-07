# ReplayBeamQueue's seen ids and unmatched fires grow until a reset

Severity: nit. Area: session, replay playback.

`ReplayBeamQueue` (`src/unbound/session/replay_beams.hpp`) keeps the id of every projectile any published world held, and every beam fire whose end event never arrived, until `reset()`. A replay played through without a seek, or a long live spool, keeps every projectile id of the match: a few thousand 64-bit ids, harmless today.

Fix direction: drop seen ids and fires whose tick lies more than the trail retention behind the last `takeDue` tick.
