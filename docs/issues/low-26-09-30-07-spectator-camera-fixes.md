# Spectator camera: input edge cases

Area: hud/ui
Where: free fly camera

One unit of work: spectator camera input edge cases. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (d) **Spectator camera input edge cases: far plane, Shift+numpad, team keys**: The override camera's far plane is a fixed 3 km (`k_free_camera_far_mm`); a ~2 km map at a narrow 4:3 FOV brings the top view's far corner near the clip (untested). Team keys while awaiting a dead agent restart at the lowest id. `setFollowView` while awaiting is ignored (decide whether it should change the remembered view). Decided: `setFollowView` while awaiting updates the remembered view; team keys cycle from the awaited agent.
