# Spectator camera: pose duplication, input

Area: hud/ui
Where: app:follow_camera_pose; free fly camera

One unit of work: spectator camera: pose duplication, input. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (c) **app:follow_camera_pose recomputes the renderer's follow camera by hand; nothing checks agreement**: `app:follow_camera_pose` recomputes the renderer's follow camera by hand; nothing checks the two agree. Add a test or share the code.
- [ ] (d) **Spectator camera input edge cases: click while RMB held, far plane, Shift+numpad, team keys**: A left click while RMB is held in free fly still picks, with meaningless click coordinates. The override camera's far plane is a fixed 3 km (`k_free_camera_far_mm`); a ~2 km map at a narrow 4:3 FOV brings the top view's far corner near the clip (untested). Team keys while awaiting a dead agent restart at the lowest id. `setFollowView` while awaiting is ignored (decide whether it should change the remembered view).
