# Spawn loop and kill-cam: refused respawn, zoom, grace

Area: config/front-end
Where: shell/death.hpp (`DeathState::automatic_respawn_in_flight`, `DeathState::pending_crater_zoom`), shell/shell.cpp; shell/session_datums.hpp

Fix the re-spawn / kill-cam loop in the shell (`shell/death.hpp`, `shell/shell.cpp`) and make it testable; done when each item below is resolved.

- [ ] (a) A held re-spawn that the server refuses (an eliminated round player) leaves the K/M prompt up with an empty timer, and K latches a release that never comes, because `automatic_respawn_in_flight` is cleared only by a later publish or body. Done when a refused re-spawn clears the prompt and the latch.
- [ ] (b) A crater with no kill-cam while on an M-opened spawn screen starts its zoom only on return to play, possibly long after the death (`pending_crater_zoom`). Done when the zoom is either played at death time or dropped when stale.
- [ ] (c) A kill by another player while on an M-opened map-edit re-pick discards that kill-cam (M wins). The developer decides whether the kill-cam should instead play or be deferred.
- [ ] (d) A suicide still waits out the 300 ms grace for a kill-cam replay when a replay is possible though none will come. Harmless; skip the wait when the death cause cannot produce a replay.
