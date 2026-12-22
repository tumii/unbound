# A click on a spectator HUD control in the death cam also releases the body

Area: shell
Where: `src/unbound/shell/routing.cpp` (`routeEventStep`, stage `k_spawn_release`)

In a posed death cam with a held body and no kill-cam showing, the cursor is visible and the player lists are drawn. A left click on a list row follows that player and also releases the body (`SpawnNow`), or latches the release while the body is not ready. The stage passes the literal `false` to `requestsSpawnRelease`, whose Doxygen in `killcam.hpp` says that a press over a spectator HUD action does not request the release. Seen in a test probe, not in play.
Smallest fix: pass `context.over_hud_action && !context.relative_mouse` (with a captured mouse the press position is no visible cursor), state the exception in `routing.hpp`'s paragraph on the stage, and add a routing test; the `DeathCamClick*` tests leave the flag false and stay valid. Done when a click on a HUD control in the death cam only does what the control does.
