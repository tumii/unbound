# The first-person kill-cam should show the killer's actual aim

Area: hud/ui, replay / kill-cam
Where: `src/unbound/render/crosshair_gate.hpp` `aimHudGates3d` (the first-person follow shows the followed player's crosshair, a kill-cam included); the kill-cam's first-person follow

The first-person kill-cam keeps the crosshair, as every first-person follow does (pinned by `crosshair_gate_test`). The centre crosshair marks the replayed camera's view direction, which is not necessarily where the killer's weapon pointed at the shot, so the kill-cam does not show how the killer aimed.

Done when the first-person kill-cam shows the killer's actual aim (its crosshair or aim mark where the killer's weapon pointed), with a test.
