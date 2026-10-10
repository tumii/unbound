# Spectator camera: FreeFly stop, FlyTo jolt, pose duplication, input

Area: hud/ui
Where: FreeFly::stop(); FlyTo; app:follow_camera_pose; free fly camera

One unit of work: spectator camera: FreeFly stop, FlyTo jolt, pose duplication, input. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **FreeFly::stop() keeps the old target and latch; boost ramp is 4x too fast after toggling**: `FreeFly::stop()` keeps the old target and latch, so F5 toggled off/on (or F6 back to free fly) with a key still held and a boost just released ramps 0->15 m/s in 0.125 s instead of 0.5 s. Fix: `stop()` clears the target too, plus a test.
- [ ] (b) **FlyTo speed can drop by v_t within one step when a moving target stops abruptly**: FlyTo speed can drop by v_t within one step when a moving target stops abruptly (landing, respawn teleport, replay seek, retarget): a visible jolt.
- [ ] (c) **app:follow_camera_pose recomputes the renderer's follow camera by hand; nothing checks agreement**: `app:follow_camera_pose` recomputes the renderer's follow camera by hand; nothing checks the two agree. Add a test or share the code.
- [ ] (d) **Spectator camera input edge cases: click while RMB held, far plane, Shift+numpad, team keys**: A left click while RMB is held in free fly still picks, with meaningless click coordinates. The override camera's far plane is a fixed 3 km (`k_free_camera_far_mm`); a ~2 km map at a narrow 4:3 FOV brings the top view's far corner near the clip (untested). Team keys while awaiting a dead agent restart at the lowest id. `setFollowView` while awaiting is ignored (decide whether it should change the remembered view).
