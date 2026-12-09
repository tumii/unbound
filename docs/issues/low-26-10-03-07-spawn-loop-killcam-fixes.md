# Spawn loop and kill-cam: refused respawn, zoom, grace

Area: config/front-end
Where: shell/death.hpp (`DeathState::automatic_respawn_in_flight`, `DeathState::pending_crater_zoom`), shell/shell.cpp; shell/session_datums.hpp

Fix the re-spawn / kill-cam loop in the shell (`shell/death.hpp`, `shell/shell.cpp`) and make it testable; done when each item below is resolved.

- [ ] (a) A held re-spawn that the server refuses (an eliminated round player) leaves the K/M prompt up with an empty timer, and K latches a release that never comes, because `automatic_respawn_in_flight` is cleared only by a later publish or body. A shootout player waiting for its turn (`ui::BodilessKind::k_waiting_turn`) is handled: no held re-spawn is published and the in-flight flag and the latch clear. Other round-based modes (ladder) are unverified; there a refusal would need a server refusal signal in the session view. Done when a refused re-spawn clears the prompt and the latch in every mode.
- [ ] (c) A kill by another player while on an M-opened map-edit re-pick discards that kill-cam (M wins). The developer decides whether the kill-cam should instead play or be deferred.
