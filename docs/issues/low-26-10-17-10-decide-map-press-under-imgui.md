# Decide: spawn-map clicks pass through ImGui panels

Area: shell routing / spawn screen
Where: src/unbound/shell/routing.cpp (`routeEventStep` `k_button_down`: `MapPress`, `MapPanStart`)

On the spawn screen a left press on an ImGui panel drawn over the map (funnel, loadout) also places a spawn pick under it when `can_request_spawn` holds, because the map press, pan and release ignore `want_capture_mouse`; only the spectator click and the HUD press respect it. Not observed in play yet.

- [ ] Decide whether map presses yield to ImGui (then flip `MapPressIgnoresImGuiMouseCapture` in `routing_test`).
